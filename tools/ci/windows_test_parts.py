#!/usr/bin/env python3
"""Which part of the Windows test run does a test belong to? (QTMUX-223)

The full Windows step once hung without a log, three times by now. It runs in parts, each a named step, so that the
names and times of the steps show from outside which group it was, and the reports of the earlier ones are saved.

The part follows from the name of the test alone, never from the other tests: The programs in SLOW are spread by
their duration, everything else by a checksum of its name. A new test lands in exactly one part without anybody
listing it, and every machine works out the same part. A new slow test belongs in SLOW, so that the parts stay even.

  part <parts> <test> ...            the part of each test
  plan <parts> <build>               every part with its tests, from the test list of this build
  pick <part> <parts> <test> ...     those of the tests that belong to the part (tools/ci-windows-tests.ps1)
  check <parts> <build> <exclude> <summary> ...
                                     did every test start in exactly one part? <summary>: the _summary.txt files
  selftest <ci.yml>                  the rules here, and that the workflow runs every part once

Exit: 0 fine, 1 a finding, 2 cannot tell (wrong arguments, no test list, no reports).
"""
import glob
import json
import re
import subprocess
import sys
import zlib
from collections import Counter

# Seconds in run 51936156422 (2026-12-26), every program from 3 s up. Only the proportions matter.
SLOW = {
    "test_sidebarmain": 82,
    "test_overviewmain_second": 70,
    "test_closeask": 82,
    "test_startlock": 14,           # estimated from macOS
    "test_loginunreadable": 13,     # 13 s on macOS, nearly all of it waiting by design
    "test_historykept": 33,
    "test_viewsmain": 54,           # run 52039393189
    "test_viewstravel": 80,         # estimated: 44 s on macOS, others take up to twice as long here
    "test_settingsupgrade": 45,     # estimated: 25 s on macOS
    "test_settingsfixes": 55,       # estimated: 28 s on macOS
    "test_silentloss": 70,          # estimated: 75 s on macOS, debug build
    "test_startlock_wide": 10,      # estimated from macOS
    # In four parts since run 52039393189; its three parts took 59, 59 and 84 s in the run before and were spread
    # over the four by their times on macOS.
    "test_roleui": 63,
    "test_roleui_second": 50,
    "test_roleui_third": 42,
    "test_roleui_fourth": 48,
    "test_ptyclose_rounds": 45,     # 40 s by design
    "test_overviewmain": 37,
    "test_overviewmain_recipe_wide": 33,
    "test_overviewmain_recipe": 32,
    "test_sidebarqml": 23,
    "test_projectsettingsdialog": 18,
    "test_projectsettingsdialog_wide": 18,
    "test_statusbarqml_wide": 16,
    "test_mcphttp": 15,
    "test_overviewmain_inactive": 15,
    "test_statusbarqml": 15,
    "test_mcproleaudit": 14,
    "test_updatedialogkeys": 13,
    "test_updatepictures": 13,
    "test_roleoverview": 12,
    "test_rolesetupqml": 10,
    "test_agentpresence": 9,
    "test_session": 8,
    "test_updatequit": 8,
    "test_vtscreen": 8,
    "test_rolesettingspage": 7,
    "test_sidebarqml_wide": 7,
    "test_terminalitem": 7,
    "test_mcpenforce": 6,
    "test_mcptaskbook": 6,
    "test_restorehistory": 6,
    "test_rolesetup": 6,
    "test_savedviewstore": 6,
    "test_headerbarqml": 5,
    "test_headerbarqml_wide": 5,
    "test_overviewmain_dialogs_wide": 5,
    "test_overviewmain_smallscreen": 5,
    "test_roledialogsqml": 5,
    "test_sidebarmodel": 5,
    "test_smallwindow": 5,
    "test_taskbook": 5,
    "test_vault": 5,
    "test_inputpriority": 4,
    "test_screenlinks": 4,
    "test_sessiongroups": 4,
}
START = re.compile(r"^\S+ START (\S+)\s*$", re.M)


class CannotTell(Exception):
    pass


def slow_parts(parts):
    """The longest first, each into the part with the least work so far."""
    load, where = [0] * parts, {}
    for name in sorted(SLOW, key=lambda n: (-SLOW[n], n)):
        i = load.index(min(load))
        load[i] += SLOW[name]
        where[name] = i + 1
    return where


def part_of(name, parts):
    return slow_parts(parts).get(name) or zlib.crc32(name.encode("utf-8")) % parts + 1


def number(text, most=99):
    if not re.fullmatch(r"[0-9]{1,2}", text) or not 1 <= int(text) <= most:
        raise CannotTell(f"not a number from 1 to {most}: {text}")
    return int(text)


def tests_of(build):
    try:
        done = subprocess.run(["ctest", "--test-dir", build, "--show-only=json-v1"], capture_output=True, timeout=60)
        names = [t["name"] for t in json.loads(done.stdout.decode("utf-8"))["tests"]] if done.returncode == 0 else []
    except (OSError, ValueError, KeyError, subprocess.TimeoutExpired) as e:
        raise CannotTell(f"no test list: {e}")
    if not names:
        raise CannotTell(f"no test list from {build}")
    return names


def findings(expected, started, parts):
    """started: part number -> names in the order they started."""
    out = [f"part {i} left no report" for i in range(1, parts + 1) if i not in started]
    out += [f"unexpected report of part {i}" for i in sorted(started) if not 1 <= i <= parts]
    where = {}
    for i in sorted(started):
        for name in started[i]:
            where.setdefault(name, []).append(i)
    out += [f"{n} did not start in any part" for n in expected if n not in where]
    out += [f"{n} started more than once, in the parts {where[n]}" for n in where if len(where[n]) > 1]
    out += [f"{n} is not in the test list" for n in where if n not in expected]
    return out


def workflow_findings(text):
    calls = [(int(a), int(b)) for a, b in re.findall(r"^[^#\n]*ci-windows-tests\.ps1[^\n]* -Part (\d+) -Parts (\d+)\b", text, re.M)]
    totals = {b for _, b in calls}
    if len(totals) != 1:
        return [f"the workflow must run parts of one total, found {sorted(totals)}"]
    total = totals.pop()
    count = Counter(a for a, _ in calls)
    return [f"the workflow runs part {i} of {total} {count[i]} times" for i in sorted(set(range(1, total + 1)) | set(count))
            if count[i] != 1 or i > total]


def check(args):
    parts, build, exclude, files = number(args[0]), args[1], re.compile(args[2]), [f for a in args[3:] for f in glob.glob(a)]
    if not files:
        raise CannotTell(f"no reports: {args[3:]}")
    started = {}
    for f in files:
        folder = re.search(r"tests-teil-(\d+)[\\/]_summary\.txt$", f)
        if not folder:
            raise CannotTell(f"not the report of a part: {f}")
        with open(f, encoding="utf-8", errors="replace") as h:
            started[int(folder[1])] = START.findall(h.read())
    expected = [n for n in tests_of(build) if not exclude.search(n)]
    bad = findings(expected, started, parts)
    for line in bad:
        print(f"::error::test parts: {line}")
    for i in sorted(started):
        print(f"part {i}: {len(started[i])} tests")
    print(f"test parts: {sum(map(len, started.values()))} started, {len(expected)} expected, {len(bad)} findings")
    return 1 if bad else 0


def selftest(args):
    names = list(SLOW) + [f"test_new_{i}" for i in range(500)]
    bad = []

    def expect(what, ok):
        print(f"{'ok  ' if ok else 'FAIL'} {what}")
        if not ok:
            bad.append(what)

    for parts in (1, 2, 6, 7):
        started = {i: [n for n in names if part_of(n, parts) == i] for i in range(1, parts + 1)}
        expect(f"{parts} parts: every test in exactly one", not findings(names, started, parts))
    good = {i: [n for n in names if part_of(n, 6) == i] for i in range(1, 7)}
    load = [sum(SLOW.get(n, 0) for n in good[i]) for i in good]
    expect(f"the slow programs are spread evenly: {load} s", max(load) - min(load) <= max(SLOW.values()) / 4)
    top = sorted(SLOW, key=lambda n: (-SLOW[n], n))[:6]
    expect("the six slowest are in six parts", len({part_of(n, 6) for n in top}) == 6)
    # Fixed values: a checksum that differs from process to process would still agree with itself in here.
    fixed = {"test_agent": 3, "test_i18n": 2, "test_pty": 4}
    expect("the part of a name never changes", {n: part_of(n, 6) for n in fixed} == fixed)
    # The counter-samples: what the check is there for must turn it red.
    victim = good[2][0]
    lost = {**good, 2: good[2][1:]}
    expect("a missing test is found", findings(names, lost, 6) == [f"{victim} did not start in any part"])
    twice = {**good, 5: good[5] + [victim]}
    expect("a test in two parts is found", findings(names, twice, 6) == [f"{victim} started more than once, in the parts [2, 5]"])
    again = {**good, 2: good[2] + [victim]}
    expect("a test twice in one part is found", len(findings(names, again, 6)) == 1)
    no_part = {i: n for i, n in good.items() if i != 3}
    expect("a part without a report is found", len(findings(names, no_part, 6)) == 1 + len(good[3]))
    expect("a test outside the list is found", len(findings(names, {**good, 1: good[1] + ["test_x"]}, 6)) == 1)
    flow = "".join(f"  & ./tools/ci-windows-tests.ps1 -BuildDir build -Part {i} -Parts 3 -LogDir x\n" for i in (1, 2, 3))
    expect("a workflow with every part once", not workflow_findings(flow))
    expect("a workflow without a part is found", len(workflow_findings(flow.replace("-Part 2", "-Part 1"))) == 2)
    expect("a commented call does not count", len(workflow_findings(flow.replace("  & ", "  # & ", 1))) == 1)
    expect("two totals are found", len(workflow_findings(flow.replace("-Parts 3", "-Parts 4", 1))) == 1)
    expect("a workflow without parts is found", len(workflow_findings("jobs:")) == 1)
    with open(args[0], encoding="utf-8") as h:
        real = workflow_findings(h.read())
    expect(f"{args[0]} runs every part once {real or ''}", not real)
    return 1 if bad else 0


def main(argv):
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    try:
        what, args = (argv[0], argv[1:]) if argv else ("", [])
        if what == "part" and len(args) >= 2:
            for n in args[1:]:
                print(part_of(n, number(args[0])), n)
        elif what == "plan" and len(args) == 2:
            names, parts = tests_of(args[1]), number(args[0])
            for i in range(1, parts + 1):
                mine = [n for n in names if part_of(n, parts) == i]
                print(f"part {i}: {len(mine)} tests, about {sum(SLOW.get(n, 0) for n in mine)} s in slow ones\n  " + " ".join(mine))
        elif what == "pick" and len(args) >= 3:
            parts = number(args[1])
            part = number(args[0], parts)
            for n in args[2:]:
                if part_of(n, parts) == part:
                    print(n)
        elif what == "check" and len(args) >= 4:
            return check(args)
        elif what == "selftest" and len(args) == 1:
            return selftest(args)
        else:
            raise CannotTell(__doc__)
    except (CannotTell, OSError, re.error) as e:
        print(f"windows_test_parts: {e}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
