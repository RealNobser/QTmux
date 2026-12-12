#!/usr/bin/env python3
"""Package check: does a finished application package speak TLS 1.3 with the
OpenSSL it carries?

    check_package.py --app <package tree> --probe <tls-probe> --openssl <dir>
                     --expect-version <x.y.z> [--build-tree]

  --app      the unpacked package:
               macOS    the .app bundle (from the mounted disk image)
               Windows  the installed or staged folder holding the .exe
               Linux    the extracted AppImage (squashfs-root)
  --probe    tls-probe built against the SAME Qt as the package
             (tools/tls-probe; on macOS a universal build for a universal app)
  --openssl  an unpacked OpenSSL package (platform/openssl) whose `openssl`
             program makes the test certificate — not the copy in the app
  --expect-version  the OpenSSL version the package must carry (the pin of
             openssl-bundle.cmake); any other OpenSSL 3 fails the check
  --build-tree  the app is a build tree, not a package (ctest): Qt and its
             plugin may come from the Qt installation. On Linux the copy holds
             the libraries in openssl/, and the positive run gets them through
             LD_LIBRARY_PATH (a build tree has no runpath to usr/lib): it
             measures that Qt speaks TLS 1.3 with these libraries, not where an
             AppImage puts them.

What it does, all on a COPY of the package in a fresh temp folder:
  1. Files: libssl/libcrypto 3 and Qt's OpenSSL plugin are where the app's Qt
     looks for them.
  2. A local server is started (in this process, Python's ssl) that accepts
     TLS 1.3 ONLY, with a certificate the package's openssl makes for this
     run (127.0.0.1, valid one day, never stored in a repo).
  3. Positive: the probe, dropped next to the app's executable, must report
     backend "openssl", TLS 1.3, HTTP 200, the package's own Qt, and both
     OpenSSL 3 libraries loaded from inside the package copy (one copy each).
     That also covers the search path: a library from the machine (macOS:
     the dyld fallback path with /usr/local/lib) fails the check.
  4. Negative control: the same with the two libraries removed from the copy,
     without any expectation passed to the probe. It must show that the
     copy's libraries were what made step 3 pass: the probe ran (it printed
     its backend), and the backend is not "openssl" or its libssl comes from
     outside the copy (a Linux system's own OpenSSL 3). On macOS it must
     moreover fail the way the update server fails an app without OpenSSL:
     Secure Transport, handshake error -9836, probe exit 3 — the proof that
     the local server really refuses TLS 1.2.

Needs a Python whose ssl module has TLS 1.3 (OpenSSL 1.1.1 or newer; macOS'
/usr/bin/python3 with LibreSSL 2.8 has not).

Exit codes: 0 every step as expected, 1 a step failed (FAIL lines say which),
2 usage or a missing input, 3 the test server could not be started.
"""

from __future__ import annotations

import argparse
import http.server
import os
import platform
import shutil
import ssl
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

SYSTEM = platform.system()  # Darwin, Windows, Linux

if SYSTEM == "Darwin":
    LIBS = ["libssl.3.dylib", "libcrypto.3.dylib"]
    PLUGIN = "libqopensslbackend.dylib"
elif SYSTEM == "Windows":
    LIBS = ["libssl-3-x64.dll", "libcrypto-3-x64.dll"]
    PLUGIN = "qopensslbackend.dll"
else:
    LIBS = ["libssl.so.3", "libcrypto.so.3"]
    PLUGIN = "libqopensslbackend.so"

FAILS: list[str] = []


def fail(msg: str) -> None:
    FAILS.append(msg)
    print(f"FAIL: {msg}", flush=True)


def ok(msg: str) -> None:
    print(f"OK: {msg}", flush=True)


def usage(msg: str) -> None:
    print(f"USAGE: {msg}", file=sys.stderr, flush=True)
    sys.exit(2)


def layout(app: Path, build_tree: bool = False) -> tuple[Path, Path, Path]:
    """(folder of the executable, folder of the OpenSSL libraries, root
    under which every loaded Qt and OpenSSL file must lie)."""
    if SYSTEM == "Linux" and build_tree:
        return app, app / "openssl", app
    if SYSTEM == "Darwin":
        if app.suffix != ".app" or not (app / "Contents" / "MacOS").is_dir():
            usage(f"{app} is no .app bundle")
        return app / "Contents" / "MacOS", app / "Contents" / "Frameworks", app
    if SYSTEM == "Windows":
        if not any(app.glob("*.exe")):
            usage(f"{app} holds no .exe")
        return app, app, app
    bindir = app / "usr" / "bin"
    if not bindir.is_dir():
        usage(f"{app} is no extracted AppImage (usr/bin missing)")
    return bindir, app / "usr" / "lib", app


def find_plugin(root: Path) -> list[Path]:
    return [p for p in root.rglob(PLUGIN) if p.parent.name == "tls"]


def openssl_env() -> dict[str, str]:
    env = dict(os.environ)
    # The server's openssl finds its own libraries beside it (macOS
    # @executable_path, Linux $ORIGIN, Windows the exe folder).
    env.pop("OPENSSL_CONF", None)
    return env


def make_cert(openssl: Path, work: Path) -> tuple[Path, Path]:
    cnf = work / "req.cnf"
    # A minimal request config: the packaged openssl has no default one.
    cnf.write_text(
        "[req]\ndistinguished_name=dn\nx509_extensions=ext\nprompt=no\n"
        "[dn]\nCN=127.0.0.1\n"
        "[ext]\nsubjectAltName=IP:127.0.0.1\nbasicConstraints=critical,CA:TRUE\n"
        "keyUsage=critical,digitalSignature,keyCertSign\nextendedKeyUsage=serverAuth\n",
        encoding="ascii")
    key, cert = work / "key.pem", work / "cert.pem"
    r = subprocess.run(
        [str(openssl), "req", "-x509", "-config", str(cnf), "-newkey", "ec",
         "-pkeyopt", "ec_paramgen_curve:P-256", "-nodes", "-days", "1",
         "-keyout", str(key), "-out", str(cert)],
        capture_output=True, text=True, env=openssl_env(), timeout=60)
    if r.returncode != 0:
        print(r.stdout + r.stderr)
        print("SERVER: could not make the test certificate", flush=True)
        sys.exit(3)
    return key, cert


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    BODY = b"tls-package-check\n"

    def do_GET(self) -> None:  # noqa: N802 (http.server naming)
        self.send_response(200)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Content-Length", str(len(self.BODY)))
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(self.BODY)

    def log_message(self, fmt: str, *args) -> None:
        print("SERVER: " + (fmt % args), flush=True)


def start_server(key: Path, cert: Path) -> tuple[http.server.ThreadingHTTPServer, int]:
    """TLS 1.3 and nothing else, in this process. openssl s_server -www is no
    good here: it answers without a length and then keeps the TCP connection
    open, and Qt waits for that end forever (measured)."""
    if not getattr(ssl, "HAS_TLSv1_3", False):
        print(f"SERVER: this Python's ssl ({ssl.OPENSSL_VERSION}) has no TLS 1.3; "
              "run the check with a Python linked against OpenSSL 1.1.1 or newer", flush=True)
        sys.exit(3)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version = ssl.TLSVersion.TLSv1_3
    ctx.maximum_version = ssl.TLSVersion.TLSv1_3
    ctx.load_cert_chain(certfile=str(cert), keyfile=str(key))
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), _Handler)
    srv.daemon_threads = True
    srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv, srv.server_address[1]


def copy_package(app: Path, dest: Path, build_tree: bool) -> Path:
    target = dest / app.name
    if build_tree and SYSTEM in ("Windows", "Linux"):
        # A build tree is the whole build folder: copy only what the check
        # needs, the two libraries (the probe is dropped in later).
        _, src_lib, _ = layout(app, True)
        target.mkdir(parents=True, exist_ok=True)
        if SYSTEM == "Windows":
            # layout() of a Windows folder requires an .exe, so the
            # placeholder comes BEFORE the copy asks for the layout.
            (target / "placeholder.exe").write_bytes(b"")
        _, dst_lib, _ = layout(target, True)
        dst_lib.mkdir(parents=True, exist_ok=True)
        for lib in LIBS:
            if (src_lib / lib).is_file():
                shutil.copy2(src_lib / lib, dst_lib / lib)
        if SYSTEM == "Windows":
            # The probe in the copy finds Qt's TLS plugins only beside itself
            # (applicationDirPath/tls): the Qt DLLs of a Windows build tree are
            # windeployqt's copies, so Qt's prefix points at no plugins folder.
            # The whole tls folder, so the negative control has Schannel too.
            for plugin in find_plugin(app):
                dst = target / plugin.parent.relative_to(app)
                if not dst.exists():
                    shutil.copytree(plugin.parent, dst)
        return target
    if SYSTEM == "Darwin":
        # ditto keeps links, modes and extended attributes of a bundle.
        subprocess.run(["ditto", str(app), str(target)], check=True)
    else:
        shutil.copytree(app, target, symlinks=True)
    return target


def run_probe(probe: Path, url: str, cafile: Path, libdir: Path | None,
              ld_path: Path | None = None) -> tuple[int, dict[str, str], str]:
    """libdir: expect openssl, TLS 1.3 and the libraries from libdir; None:
    no expectations, the probe only measures. ld_path: LD_LIBRARY_PATH (Linux
    build tree only)."""
    args = [str(probe), "--url", url, "--cafile", str(cafile), "--no-proxy",
            "--timeout-ms", "20000"]
    if libdir is not None:
        args += ["--expect-backend", "openssl", "--expect-tls13", "--expect-lib-dir", str(libdir)]
    env = dict(os.environ)
    # Nothing from the caller's environment may steer the library search:
    # the check is about what the package finds on its own.
    for k in ("DYLD_LIBRARY_PATH", "DYLD_FALLBACK_LIBRARY_PATH", "DYLD_INSERT_LIBRARIES",
              "LD_LIBRARY_PATH", "LD_PRELOAD", "QT_PLUGIN_PATH", "QT_TLS_BACKEND",
              "OPENSSL_CONF", "OPENSSL_MODULES", "SSL_CERT_FILE", "SSL_CERT_DIR"):
        env.pop(k, None)
    env["QT_QPA_PLATFORM"] = "offscreen"
    if ld_path is not None:
        env["LD_LIBRARY_PATH"] = str(ld_path)
    r = subprocess.run(args, capture_output=True, text=True, env=env, timeout=120)
    out = r.stdout + r.stderr
    values = {}
    for line in r.stdout.splitlines():
        if "=" in line and not line.startswith("TLS-PROBE"):
            k, _, v = line.partition("=")
            values[k.strip()] = v.strip()
    return r.returncode, values, out


def inside(paths: str, root: Path) -> bool:
    if not paths or paths == "none":
        return False
    r = os.path.normcase(str(root.resolve()))
    for p in paths.split(";"):
        q = os.path.normcase(str(Path(p).resolve()))
        if not (q == r or q.startswith(r + os.sep)):
            return False
    return True


def main() -> int:
    ap = argparse.ArgumentParser(allow_abbrev=False, description=(__doc__ or "").split("\n")[0])
    ap.add_argument("--app", required=True, type=Path)
    ap.add_argument("--probe", required=True, type=Path)
    ap.add_argument("--openssl", required=True, type=Path)
    ap.add_argument("--expect-version", required=True,
                    help="the OpenSSL version the package must carry, e.g. 3.5.10")
    ap.add_argument("--build-tree", action="store_true",
                    help="the app is a build tree, not a package: Qt and its plugins may "
                         "come from the Qt installation; the OpenSSL libraries must still "
                         "come from the app (on Linux through LD_LIBRARY_PATH)")
    a = ap.parse_args()

    app, probe = a.app.resolve(), a.probe.resolve()
    openssl = a.openssl.resolve() / ("openssl.exe" if SYSTEM == "Windows" else "openssl")
    if not app.exists():
        usage(f"{app} does not exist")
    if not probe.is_file():
        usage(f"probe {probe} does not exist")
    if not openssl.is_file():
        usage(f"{openssl} does not exist (--openssl names an unpacked OpenSSL package)")
    layout(app, a.build_tree)  # validates the kind of package before anything is copied

    with tempfile.TemporaryDirectory(prefix="tls-package-check-") as tmp:
        work = Path(tmp)
        key, cert = make_cert(openssl, work)
        server, port = start_server(key, cert)
        url = f"https://127.0.0.1:{port}/"
        try:
            # 1. files in the original package
            _, libdir, _ = layout(app, a.build_tree)
            for lib in LIBS:
                if (libdir / lib).is_file():
                    ok(f"{lib} in {libdir.relative_to(app.parent)}")
                else:
                    fail(f"{lib} missing in {libdir}")
            plugins = [] if (a.build_tree and SYSTEM == "Linux") else find_plugin(app)
            if plugins:
                ok(f"Qt plugin {plugins[0].relative_to(app.parent)}")
            elif a.build_tree and SYSTEM != "Windows":
                ok("build tree: the Qt plugin comes from the Qt installation")
            elif a.build_tree:
                # Windows: the build tree's Qt is windeployqt's copy, which finds
                # plugins only beside the exe (CI 48883352337).
                fail(f"Qt plugin tls/{PLUGIN} missing in the build tree "
                     "(windeployqt without --force-openssl?)")
            else:
                fail(f"Qt plugin tls/{PLUGIN} missing in the package")

            # 3. positive run on a copy
            pos = copy_package(app, work / "pos", a.build_tree)
            p_exe, p_lib, p_root = layout(pos, a.build_tree)
            dropped = p_exe / probe.name
            shutil.copy2(probe, dropped)
            ld = p_lib if (a.build_tree and SYSTEM == "Linux") else None
            rc, v, out = run_probe(dropped, url, cert, p_lib, ld)
            print("---- positive run ----\n" + out.rstrip() + f"\nPROBE-RC positive={rc}", flush=True)
            if rc != 0:
                fail(f"positive run: probe exit {rc} (expected 0)")
            if a.build_tree:
                print(f"NOTE: build tree, Qt from {v.get('loaded_qtcore')}", flush=True)
            else:
                if not inside(v.get("loaded_qtcore", ""), p_root):
                    fail(f"positive run: Qt loaded from outside the package: {v.get('loaded_qtcore')}")
                if not inside(v.get("loaded_tls_plugins", ""), p_root):
                    fail(f"positive run: TLS plugins from outside the package: "
                         f"{v.get('loaded_tls_plugins')}")
            for k in ("loaded_openssl3_libssl", "loaded_openssl3_libcrypto"):
                if not inside(v.get(k, ""), p_lib):
                    fail(f"positive run: {k} not from the package: {v.get(k)}")
            if not v.get("lib_run", "").startswith(f"OpenSSL {a.expect_version} "):
                fail(f"positive run: library version {v.get('lib_run')!r}, "
                     f"expected OpenSSL {a.expect_version}")
            if not FAILS:
                ok(f"positive run: {v.get('active')}, {v.get('protocol')}, {v.get('lib_run')}, "
                   f"libraries from the package")

            # 4. negative control: the same without the two libraries
            neg = copy_package(app, work / "neg", a.build_tree)
            n_exe, n_lib, n_root = layout(neg, a.build_tree)
            for lib in LIBS:
                (n_lib / lib).unlink(missing_ok=True)
            dropped = n_exe / probe.name
            shutil.copy2(probe, dropped)
            rc, v, out = run_probe(dropped, url, cert, None)
            print("---- negative control (libraries removed) ----\n" + out.rstrip()
                  + f"\nPROBE-RC negative={rc}", flush=True)
            n_active = v.get("active", "")
            n_ssl = v.get("loaded_openssl3_libssl", "none")
            if not n_active or rc not in (0, 1, 3, 4):
                fail(f"negative control: the probe did not run as a measurement "
                     f"(exit {rc}, backend {n_active!r})")
            elif n_active == "openssl" and (n_ssl in ("", "none") or inside(n_ssl, n_root)):
                fail(f"negative control: without its libraries the copy still loaded "
                     f"OpenSSL from itself ({n_ssl}), so the positive run proves nothing")
            elif SYSTEM == "Darwin" and not (n_active == "securetransport" and rc == 3
                                             and "-9836" in v.get("error", "")):
                fail(f"negative control: expected Secure Transport failing with -9836 "
                     f"(exit 3); got backend {n_active!r}, exit {rc}, error {v.get('error')!r}")
            elif n_active == "openssl":
                ok(f"negative control: without the copy's libraries Qt took another OpenSSL "
                   f"({n_ssl}), exit {rc}")
            else:
                ok(f"negative control: without the copy's libraries Qt took {n_active} "
                   f"(exit {rc}, protocol {v.get('protocol')}, error {v.get('error')})")
        finally:
            server.shutdown()
            server.server_close()

    if FAILS:
        print(f"PACKAGE-CHECK FAIL: {len(FAILS)} finding(s)", flush=True)
        return 1
    print("PACKAGE-CHECK OK", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
