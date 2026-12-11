#!/usr/bin/env python3
"""Runs a program for a test that checks that it fails the way it should, such as CMakeLists.txt's
viewer_check_detects_change: the test passes when the program ends with the exit code given and its output has a line
that the pattern given matches. The program's output passes through, so CTest still sees it (and fails the test on a
sanitizer's report in it).

Usage: python3 tools/expect_exit.py CODE PATTERN PROGRAM [ARGUMENT ...]

Exit code: 0 when the program ended with CODE and printed a line that PATTERN (a Python regular expression) matches,
77 when the program ended with 77 (skipped: CTest reports the test as skipped too), else 1.
"""
import re
import subprocess
import sys

EXIT_SKIP = 77


def main():
    if len(sys.argv) < 4:
        sys.exit('usage: expect_exit.py CODE PATTERN PROGRAM [ARGUMENT ...]')
    expected = int(sys.argv[1])
    pattern = re.compile(sys.argv[2])
    run = subprocess.run(sys.argv[3:], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace')
    sys.stdout.write(run.stdout)
    if run.returncode == EXIT_SKIP:
        print('expect_exit: skipped (exit code 77)')
        sys.exit(EXIT_SKIP)
    found = any(pattern.search(line) for line in run.stdout.splitlines())
    if run.returncode == expected and found:
        print('expect_exit: PASS, exit code %d and a line that matches %r' % (expected, pattern.pattern))
        sys.exit(0)
    print('expect_exit: FAIL, exit code %d (expected %d); %s line matches %r'
          % (run.returncode, expected, 'a' if found else 'no', pattern.pattern))
    sys.exit(1)


if __name__ == '__main__':
    main()
