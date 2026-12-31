#!/usr/bin/env python3
"""PCBUSB im fertigen macOS-Paket: vollständig, unverändert, mit Texten und passendem Link (QTMUX-260).

  check_pcbusb.py --app <QTmux.app> --info <Bauordner>/qtmux-pcbusb.txt
  check_pcbusb.py --selftest

qtmux-pcbusb.txt schreibt plugins/macpcan/CMakeLists.txt beim Konfigurieren (dir=, version=, url=).
Verlangt wird am Bündel:
* genau eine Bibliothek, Contents/Frameworks/libPCBUSB.<version>.dylib;
* sie gleicht dem Original in `dir` bis auf die Codesignatur (siehe `differences`);
* install_name und current_version nennen die Version, auf die `url` zeigt;
* das Programm enthält genau diese Adresse und keine andere Release-Adresse von PCBUSB;
* EULA, Copyright und README liegen als Resources/PCBUSB-*.txt bei, nicht leer, byte-gleich mit
  den Dateien neben dem Original.

Ausgang: „PCBUSB OK“ (0), „PCBUSB FAIL“ (1, Befund am Paket), „PCBUSB ERROR“ (3, nichts gemessen).
"""
from __future__ import annotations

import argparse
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

TEXTS = {"LICENSE": "PCBUSB-LICENSE.txt", "COPYRIGHT": "PCBUSB-COPYRIGHT.txt", "README": "PCBUSB-README.txt"}
URL_BASE = "https://github.com/mac-can/PCBUSB-Library/releases/tag/v"

FAT_MAGIC = 0xCAFEBABE
MACHO_64 = 0xFEEDFACF
LC_ID_DYLIB = 0xD
LC_SEGMENT_64 = 0x19
LC_CODE_SIGNATURE = 0x1D


class ToolError(Exception):
    """Es ließ sich nicht messen; das ist nie ein gutes Paket."""


def slices(data: bytes, name: str) -> dict:
    """Die Scheiben einer Mach-O-Datei je Prozessor (cputype, cpusubtype)."""
    if len(data) < 8:
        raise ToolError(f"{name}: keine Mach-O-Datei")
    if struct.unpack_from(">I", data)[0] != FAT_MAGIC:
        return {struct.unpack_from("<II", data, 4): data}
    out = {}
    for i in range(struct.unpack_from(">I", data, 4)[0]):
        cpu, sub, offset, size, _ = struct.unpack_from(">IIIII", data, 8 + 20 * i)
        if (cpu, sub) in out or offset + size > len(data):
            raise ToolError(f"{name}: unlesbares Verzeichnis der Scheiben")
        out[(cpu, sub)] = data[offset:offset + size]
    return out


class Slice:
    """Eine Scheibe ohne ihre Signatur: was davor steht, und was dahinter noch kommt.

    codesign ersetzt nur die Daten der Signatur am Ende von __LINKEDIT und trägt ihre Größe an
    drei Stellen ein: datasize in LC_CODE_SIGNATURE, vmsize und filesize von __LINKEDIT. Diese drei
    Felder zählen darum nicht mit, alles andere schon, auch Symboltabelle und Ladebefehle.
    """

    def __init__(self, data: bytes, name: str):
        if len(data) < 32 or struct.unpack_from("<I", data)[0] != MACHO_64:
            raise ToolError(f"{name}: keine 64-Bit-Mach-O-Scheibe")
        body = bytearray(data)
        count = struct.unpack_from("<I", data, 16)[0]
        at = 32
        self.version = self.install_name = None
        signature = None
        for _ in range(count):
            cmd, size = struct.unpack_from("<II", data, at)
            if size < 8 or at + size > len(data):
                raise ToolError(f"{name}: unlesbare Ladebefehle")
            if cmd == LC_SEGMENT_64 and data[at + 8:at + 24].rstrip(b"\0") == b"__LINKEDIT":
                body[at + 32:at + 40] = bytes(8)   # vmsize
                body[at + 48:at + 56] = bytes(8)   # filesize
            elif cmd == LC_CODE_SIGNATURE:
                signature = struct.unpack_from("<II", data, at + 8)
                body[at + 12:at + 16] = bytes(4)   # datasize
            elif cmd == LC_ID_DYLIB:
                start, _, current = struct.unpack_from("<III", data, at + 8)
                self.install_name = data[at + start:at + size].split(b"\0")[0].decode("utf-8", "replace")
                self.version = f"{current >> 16}.{current >> 8 & 255}.{current & 255}"
            at += size
        if signature is None:
            raise ToolError(f"{name}: ohne Codesignatur")
        self.code = bytes(body[:signature[0]])
        self.rest = data[sum(signature):]


def read_slices(path: Path) -> dict:
    try:
        return {k: Slice(v, str(path)) for k, v in slices(path.read_bytes(), str(path)).items()}
    except (OSError, struct.error) as e:
        raise ToolError(f"{path}: {e}") from e


def differences(original: dict, shipped: dict) -> list:
    """Worin sich die Bibliothek vom Original unterscheidet, ohne die Signatur."""
    if original.keys() != shipped.keys():
        return ["die Prozessoren der Bibliothek sind andere als im Original"]
    out = []
    for key, a in original.items():
        b = shipped[key]
        if a.code != b.code:
            at = next((i for i, (x, y) in enumerate(zip(a.code, b.code)) if x != y), min(len(a.code), len(b.code)))
            out.append(f"Prozessor {key[0]:#x}: Inhalt weicht vom Original ab, zuerst bei Byte {at} "
                       f"({len(b.code)} statt {len(a.code)} Bytes vor der Signatur)")
        if any(b.rest):
            out.append(f"Prozessor {key[0]:#x}: Daten hinter der Signatur")
    return out


def urls_in(program: bytes) -> set:
    """Jede Release-Adresse von PCBUSB im Programm, als UTF-8 oder UTF-16 (QString)."""
    out = set()
    for enc in ("utf-8", "utf-16-le"):
        unit = b"[!-~]" if enc == "utf-8" else b"(?:[!-~]\\x00)"
        for m in re.finditer(re.escape(URL_BASE.encode(enc)) + unit + b"*", program):
            out.add(m.group().decode(enc))
    return out


def read_info(path: Path) -> dict:
    try:
        info = dict(l.split("=", 1) for l in path.read_text("utf-8").splitlines() if "=" in l)
    except OSError as e:
        raise ToolError(f"{path}: {e.strerror} (Bau ohne PCBUSB?)") from e
    for key in ("dir", "version", "url"):
        if not info.get(key):
            raise ToolError(f"{path}: ohne {key}=")
    return info


def check(app: Path, info: dict) -> list:
    contents, source, version = app / "Contents", Path(info["dir"]), info["version"]
    name = f"libPCBUSB.{version}.dylib"
    original = read_slices(source / "lib" / name)
    try:
        program = (contents / "MacOS" / "qtmux").read_bytes()
    except OSError as e:
        raise ToolError(f"Programm nicht lesbar: {e}") from e

    found = []
    if info["url"] != URL_BASE + version:
        found.append(f"der Link {info['url']} gehört nicht zur Version {version}")
    urls = urls_in(program)
    if urls != {info["url"]}:
        found.append(f"Adressen im Programm: {sorted(urls) or 'keine'}, erwartet genau {info['url']}")

    libs = sorted(p.relative_to(contents).as_posix() for p in contents.rglob("libPCBUSB*"))
    if libs != [f"Frameworks/{name}"]:
        found.append(f"Bibliotheken im Paket: {libs or 'keine'}, erwartet genau Frameworks/{name}")
    lib = contents / "Frameworks" / name
    if lib.is_file():
        shipped = read_slices(lib)
        found += differences(original, shipped)
        full = ".".join((version.split(".") + ["0", "0"])[:3])
        for s in shipped.values():
            if s.version != full or s.install_name != f"@rpath/{name}":
                found.append(f"die Bibliothek nennt sich {s.install_name}, Version {s.version}; der Link zeigt auf {version}")

    for src, dst in TEXTS.items():
        try:
            want = (source / src).read_bytes()
        except OSError as e:
            raise ToolError(f"{source / src}: {e.strerror}") from e
        if not want.strip():
            raise ToolError(f"{source / src} ist leer")
        path = contents / "Resources" / dst
        if not path.is_file():
            found.append(f"Resources/{dst} fehlt")
            continue
        have = path.read_bytes()
        if not have.strip():
            found.append(f"Resources/{dst} ist leer")
        elif have != want:
            found.append(f"Resources/{dst} weicht von {src} neben der Bibliothek ab")
    return found


# --- Selbsttest: ein Wegwerf-Bündel mit einer mit clang gebauten Bibliothek, je Fall ein Fehler ------------

def run(*cmd) -> None:
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, timeout=120)
    if r.returncode:
        raise ToolError(f"{cmd[0]}: {r.stderr.strip()}")


def selftest() -> int:
    version = "9.8"
    name = f"libPCBUSB.{version}.dylib"
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        src = root / "src"
        (src / "lib").mkdir(parents=True)
        for t in TEXTS:
            (src / t).write_text(f"{t}\n")
        code = root / "lib.c"
        code.write_text("static int hidden(int a) { return a * 7 + 3; }\n"
                        "__attribute__((noinline)) int other(int a) { return hidden(a) ^ 0x5a; }\n"
                        "int CAN_Test(int a) { return other(a) + 1; }\n")
        lib = src / "lib" / name
        run("clang", "-arch", "x86_64", "-arch", "arm64", "-dynamiclib", "-g0", "-install_name", f"@rpath/{name}",
            "-current_version", version, "-o", lib, code)
        run("codesign", "-f", "-s", "-", "--identifier", "original", lib)
        info = {"dir": str(src), "version": version, "url": URL_BASE + version}

        def sign(p):
            run("codesign", "-f", "-s", "-", "--identifier", "a.much.longer.identifier.than.before", p)

        def flip(p):
            thin = p.read_bytes()
            at = [m.start() for m in re.finditer(re.escape(b"__text\0\0"), thin)][0]
            size, offset = struct.unpack_from("<QI", thin, at + 40)
            start = struct.unpack_from(">I", thin, 16)[0] + offset   # erste Scheibe der fetten Datei
            b = bytearray(thin)
            b[start + size // 2] ^= 1
            p.write_bytes(b)
            sign(p)

        def strip(p):
            run("strip", "-x", p)
            sign(p)

        def other_url(app):
            p = app / "Contents/MacOS/qtmux"
            p.write_bytes(p.read_bytes().replace((version + "\0").encode("utf-16-le"), "9.7\0".encode("utf-16-le")))

        def other_version(app):
            other_url(app)   # Programm und Info-Datei nennen dieselbe Adresse, aber nicht die der Version
            return {**info, "url": URL_BASE + "9.7"}

        def append(p):
            b = bytearray(p.read_bytes()) + b"mehr"
            entry = 8 + 20 * (struct.unpack_from(">I", b, 4)[0] - 1)   # letzte Scheibe reicht bis ans Dateiende
            offset = struct.unpack_from(">I", b, entry + 8)[0]
            struct.pack_into(">I", b, entry + 12, len(b) - offset)
            p.write_bytes(b)

        L, R = f"Contents/Frameworks/{name}", "Contents/Resources/"
        cases = [
            ("unverändert, neu signiert", lambda a: None, None),
            ("README fehlt", lambda a: (a / R / TEXTS["README"]).unlink(), "PCBUSB-README.txt fehlt"),
            ("EULA leer", lambda a: (a / R / TEXTS["LICENSE"]).write_text(""), "PCBUSB-LICENSE.txt ist leer"),
            ("Copyright geändert", lambda a: (a / R / TEXTS["COPYRIGHT"]).write_text("anders\n"),
             "PCBUSB-COPYRIGHT.txt weicht"),
            ("Link im Programm auf andere Version", other_url, "Adressen im Programm"),
            ("Info-Datei und Programm mit Link auf andere Version", other_version, "gehört nicht zur Version"),
            ("Bibliothek nennt andere Version",
             lambda a: (run("install_name_tool", "-id", "@rpath/libPCBUSB.9.7.dylib", a / L), sign(a / L)), "nennt sich"),
            ("Programmcode geändert", lambda a: flip(a / L), "Inhalt weicht vom Original ab"),
            ("Symbole entfernt", lambda a: strip(a / L), "Inhalt weicht vom Original ab"),
            ("Daten hinter der Signatur", lambda a: append(a / L), "Daten hinter der Signatur"),
            ("Bibliothek fehlt", lambda a: (a / L).unlink(), "Bibliotheken im Paket"),
            ("zweite Bibliothek", lambda a: shutil.copy(a / L, a / "Contents/Frameworks/libPCBUSB.9.7.dylib"),
             "Bibliotheken im Paket"),
        ]
        wrong = 0
        for i, (title, damage, want) in enumerate(cases):
            app = root / f"case{i}" / "QTmux.app"
            for d in ("Frameworks", "Resources", "MacOS"):
                (app / "Contents" / d).mkdir(parents=True)
            shutil.copy(lib, app / L)
            sign(app / L)
            if (app / L).read_bytes() == lib.read_bytes():
                raise ToolError("Selbsttest: das neue Signieren hat nichts geändert")
            for t, dst in TEXTS.items():
                shutil.copy(src / t, app / R / dst)
            (app / "Contents/MacOS/qtmux").write_bytes(b"x\0" + (info["url"] + "\0").encode("utf-16-le"))
            before = [p.read_bytes() for p in sorted(app.rglob("*")) if p.is_file()]
            changed = damage(app)
            if want and before == [p.read_bytes() for p in sorted(app.rglob("*")) if p.is_file()]:
                raise ToolError(f"Selbsttest: „{title}“ hat nichts geändert")
            found = check(app, changed if isinstance(changed, dict) else info)
            good = not found if want is None else any(want in f for f in found)
            wrong += not good
            print(f"  {'ok   ' if good else 'WRONG'} {title}: {found or 'kein Befund'}")
        if wrong:
            print(f"PCBUSB SELFTEST WRONG: {wrong} von {len(cases)}")
            return 1
        print(f"PCBUSB SELFTEST OK: {len(cases)}/{len(cases)} cases")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(allow_abbrev=False)
    ap.add_argument("--app", type=Path)
    ap.add_argument("--info", type=Path)
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if not a.selftest and not (a.app and a.info):
        ap.error("--app und --info angeben, oder --selftest")
    try:
        if a.selftest:
            return selftest()
        info = read_info(a.info)
        found = check(a.app, info)
    except (ToolError, subprocess.SubprocessError, OSError) as e:
        print(f"PCBUSB ERROR: {e}")
        return 3
    for f in found:
        print(f"  {f}")
    if found:
        print(f"PCBUSB FAIL: {len(found)} Befund(e) in {a.app.name}")
        return 1
    print(f"PCBUSB OK: Version {info['version']}, unverändert bis auf die Signatur, drei Texte, {info['url']}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
