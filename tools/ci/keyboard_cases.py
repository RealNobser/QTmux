#!/usr/bin/env python3
"""CI: did the keyboard cases of the bars RUN here, or were they skipped? (QTMUX-204)

They need an active window. Without one they skip, and ctest prints nothing about a passed program, so a green
step says nothing about them. This reads the complete output of the tests (on macOS and Linux
Testing/Temporary/LastTest.log, on Windows the files of tools/ci-windows-tests.ps1) and prints one line per case.

Exit: 0 every case passed at least once · 1 a case only skipped or failed · 2 a case is missing, or no input.
--allow-skipped: a case that only skipped is a warning (Windows, where the window may stay inactive).
"""
import glob
import re
import sys

CASES = {
    "tst_statusbarqml": ["theBarByKeyboard", "theMenuByKeyboard", "aStopGivesWayBehindAnotherWindow",
                         "aKeyCountsOnlyWhereItWentDown", "theMenuMovesOnWhenARowGoes",
                         "aKeyIsForgottenBehindAnotherWindow", "theMenuMovesOnFromAHoveredRow"],
    "tst_headerbarqml": ["theBarByKeyboard", "theMenuByKeyboard", "aLockedStopHandsOn", "aStopGivesWayBehindAnotherWindow",
                         "aKeyIsForgottenBehindADialog"],
    "TestOverviewMain": ["theBarsByKeyboard", "heldKeysAndTheBars", "aStopGivesWayBehindADialog"],
}
LINE = re.compile(r"^(?:\d+: )?(PASS|SKIP|FAIL!|BPASS|BFAIL)\s*: (\w+)::(\w+)\((.*?)\)", re.M)


def main(args):
    allow = "--allow-skipped" in args
    unknown = [a for a in args if a.startswith("--") and a != "--allow-skipped"]
    files = [f for a in args if not a.startswith("--") for f in sorted(glob.glob(a))]
    if unknown or not files:
        print(f"keyboard cases: no input ({' '.join(args)})")
        return 2
    seen = {}
    for f in files:
        with open(f, encoding="utf-8", errors="replace") as h:
            for what, cls, fn, row in LINE.findall(h.read()):
                seen.setdefault((cls, fn), []).append((what, row))
    result = 0
    for cls, fns in CASES.items():
        for fn in fns:
            rows = seen.get((cls, fn), [])
            got = [what for what, _ in rows]
            passed, skipped = got.count("PASS"), got.count("SKIP")
            other = len(got) - passed - skipped
            print(f"keyboard case {cls}::{fn}: passed {passed}, skipped {skipped}, failed {other}")
            for what, row in rows:
                if what == "SKIP":
                    print(f"  skipped: {fn}({row})")
            if not got:
                print(f"::error::{cls}::{fn} did not run at all")
                result = 2
            elif other or not passed:
                soft = allow and not other
                print(f"::{'warning' if soft else 'error'}::{cls}::{fn} never passed here")
                if not soft:
                    result = max(result, 1)
    return result


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
