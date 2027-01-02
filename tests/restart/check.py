#!/usr/bin/env python3
"""Checks that a Reset starts the program again with the same command line (src/restart.h), with tests/restart/main.c.

Usage: python3 tests/restart/check.py PROGRAM [CONTROL]   (PROGRAM: test_restart)

The program Resets itself twice. Checked: three starts, which count the Resets; the same arguments each time, with a
space and with letters outside ASCII; the last start's exit code from the program that was started first; on Linux the
same process all along; and FM_RESET_COUNT not handed on to a program that the last start starts.
CONTROL: no-restart (the Reset starts nothing) or unquoted (Windows: Turnbuckle Dive's _execv); the check must fail.
Exit code: 0 passed, 1 failed.
"""
import os
import re
import subprocess
import sys

ARGUMENTS = ["--plain", "two words", "\u00e9-\u00fc", 'a "quoted" one', "ends with \\"]
LAST_EXIT_CODE = 7
MARKER = "FM_RESTART_TEST_MARKER"
START = re.compile(r"^start: count (\d+), process (\d+)$", re.M)


def check(what, ok):
    print("%s: %s" % ("ok" if ok else "FAIL", what))
    return ok


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    arguments = sys.argv[2:] + ARGUMENTS
    environment = dict(os.environ, **{MARKER: "1"})
    environment.pop("FM_RESET_COUNT", None)
    done = subprocess.run([os.path.abspath(sys.argv[1]), *arguments], env=environment, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, timeout=60)
    out = done.stdout.decode("utf-8", errors="replace").replace("\r\n", "\n")
    # The environment is the tester's own, so it stays out of the test's output.
    starts, _, environment_printed = out.partition("environment:\n")
    sys.stdout.buffer.write(starts.encode("utf-8"))
    sys.stdout.flush()

    counts = [int(count) for count, _ in START.findall(starts)]
    processes = {process for _, process in START.findall(starts)}
    parts = START.split(starts)[3::3]
    got = [re.findall(r"^argument: (.*)$", part, re.M) for part in parts]
    results = [
        check("two Resets make three starts, which count them (%s)" % counts, counts == [0, 1, 2]),
        check("every start has the arguments of the first", len(got) > 1 and all(each == arguments for each in got)),
        check("the exit code is the last start's (%d)" % done.returncode, done.returncode == LAST_EXIT_CODE),
        check("the count is not handed on to other programs",
              MARKER in environment_printed and "FM_RESET_COUNT=" not in environment_printed),
    ]
    if sys.platform.startswith("linux"):
        results.append(check("every start is the same process", len(counts) > 1 and len(processes) == 1))
    sys.exit(0 if all(results) else 1)


if __name__ == "__main__":
    main()
