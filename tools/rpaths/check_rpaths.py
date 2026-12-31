#!/usr/bin/env python3
"""Kein Suchpfad (LC_RPATH) im fertigen macOS-Paket beginnt nicht mit @executable_path oder @loader_path (QTMUX-260).

  check_rpaths.py <QTmux.app>
  check_rpaths.py --selftest

Jede Mach-O-Datei des Bündels wird gelesen. Erlaubt sind nur Pfade ab @executable_path oder
@loader_path. Ein Pfad des Bau-Rechners lüde dort, wo es ihn gibt, eine fremde
Bibliothek, und macdeployqt findet über ihn Bibliotheken außerhalb des Bündels.

Ausgang: „RPATH OK“ (0), „RPATH FAIL“ (1, Befund am Paket), „RPATH ERROR“ (3, nichts gemessen; auch
wenn otool zu einer Datei keine Ladebefehle liefert).
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

MAGICS = {bytes.fromhex(m) for m in ("cafebabe", "cafebabf", "feedface", "feedfacf", "cefaedfe", "cffaedfe")}


class ToolError(Exception):
    """Es ließ sich nicht messen; das ist nie ein gutes Paket."""


def run(*cmd) -> str:
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, timeout=120)
    if r.returncode:
        raise ToolError(f"{cmd[0]} (Exit {r.returncode}): {r.stderr.strip()}")
    return r.stdout


def mach_o_files(app: Path) -> list:
    out = []
    for p in sorted(app.rglob("*")):
        if p.is_symlink() or not p.is_file():
            continue
        with p.open("rb") as f:
            if f.read(4) in MAGICS:
                out.append(p)
    return out


def rpaths(path: Path, otool: str) -> list:
    text = run(otool, "-arch", "all", "-l", path)
    # Jede Mach-O-Datei hat Segmente. Ohne sie hat otool nichts gelesen, und „kein rpath“ hieße nichts.
    if "cmd LC_SEGMENT" not in text:
        raise ToolError(f"otool liefert zu {path} keine Ladebefehle")
    found = re.findall(r"^\s+cmd LC_RPATH\n\s+cmdsize \d+\n\s+path (.*) \(offset \d+\)$", text, re.M)
    if len(found) != text.count("cmd LC_RPATH"):
        raise ToolError(f"unlesbarer LC_RPATH in {path}")
    return sorted(set(found))


def allowed(rpath: str) -> bool:
    return re.fullmatch(r"@(loader|executable)_path(/.*)?", rpath) is not None


def check(app: Path, otool: str = "otool") -> tuple:
    app = Path(os.path.realpath(app))
    files = mach_o_files(app)
    if app / "Contents/MacOS/qtmux" not in files:
        raise ToolError(f"{app}: Contents/MacOS/qtmux ist keine Mach-O-Datei")
    found, count = [], 0
    for f in files:
        for r in rpaths(f, otool):
            count += 1
            if not allowed(r):
                found.append(f"{f.relative_to(app)}: rpath {r} beginnt nicht mit @executable_path oder @loader_path")
    return found, len(files), count


def selftest() -> int:
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        code = root / "m.c"
        code.write_text("int main(void) { return 0; }\n")
        silent = root / "otool-stumm"
        silent.write_text("#!/bin/sh\nexit 0\n")
        silent.chmod(0o755)
        cases = [   # Name, rpath des Plugins, otool, erwartet: None = gut, sonst Text des Befunds oder Fehlers
            ("nur erlaubte Pfade", "@loader_path/../Frameworks", "otool", None),
            ("fester Pfad", "/opt/fremd/lib", "otool", "rpath /opt/fremd/lib beginnt"),
            ("über @rpath", "@rpath/lib", "otool", "rpath @rpath/lib beginnt"),
            ("nur ähnlicher Anfang", "@loader_pathx/lib", "otool", "@loader_pathx/lib beginnt"),
            ("otool liefert nichts", "@loader_path", str(silent), "keine Ladebefehle"),
        ]
        wrong = 0
        for i, (title, rpath, otool, want) in enumerate(cases):
            app = root / f"case{i}" / "QTmux.app"
            for d in ("MacOS", "PlugIns"):
                (app / "Contents" / d).mkdir(parents=True)
            run("clang", "-Wl,-rpath,@executable_path/../Frameworks", "-o", app / "Contents/MacOS/qtmux", code)
            run("clang", "-dynamiclib", f"-Wl,-rpath,{rpath}", "-o", app / "Contents/PlugIns/p.dylib", code)
            try:
                said = "; ".join(check(app, otool)[0])
            except ToolError as e:
                said = f"ERROR {e}"
            good = not said if want is None else want in said and said.startswith("ERROR") == (otool != "otool")
            wrong += not good
            print(f"  {'ok   ' if good else 'WRONG'} {title}: {said or 'kein Befund'}")
        if wrong:
            print(f"RPATH SELFTEST WRONG: {wrong} von {len(cases)}")
            return 1
        print(f"RPATH SELFTEST OK: {len(cases)}/{len(cases)} cases")
    return 0


def main() -> int:
    if len(sys.argv) != 2 or (sys.argv[1].startswith("-") and sys.argv[1] != "--selftest"):
        print("RPATH ERROR: Aufruf: check_rpaths.py <App.app> | --selftest")
        return 3
    try:
        if sys.argv[1] == "--selftest":
            return selftest()
        found, files, count = check(Path(sys.argv[1]))
    except (ToolError, OSError, subprocess.SubprocessError) as e:
        print(f"RPATH ERROR: {e}")
        return 3
    for f in found:
        print(f"  {f}")
    if found:
        print(f"RPATH FAIL: {len(found)} Befund(e)")
        return 1
    print(f"RPATH OK: {files} Mach-O-Dateien, {count} Suchpfade, alle ab @executable_path oder @loader_path")
    return 0


if __name__ == "__main__":
    sys.exit(main())
