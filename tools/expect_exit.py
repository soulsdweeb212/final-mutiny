#!/usr/bin/env python3
"""Runs a program for a test that checks that it fails the way it should, such as CMakeLists.txt's
viewer_check_detects_change: the test passes when the program ends with the exit code given and its output has a line
that the pattern given matches. The program's output passes through, so CTest still sees it (and fails the test on a
sanitizer's report in it). If the program crashes instead, it leaves no memory dump behind.

Usage: python3 tools/expect_exit.py CODE PATTERN PROGRAM [ARGUMENT ...]

Exit code: 0 when the program ended with CODE and printed a line that PATTERN (a Python regular expression) matches,
77 when the program ended with 77 (skipped: CTest reports the test as skipped too), else 1.
"""
import os
import re
import subprocess
import sys

try:
    import resource
except ImportError:  # Windows has none, and no memory dumps of this kind
    resource = None

EXIT_SKIP = 77


def no_dump():
    """Runs in the new process, before the program. The limit of 1 byte also stops a system that hands dumps to a
    program of its own, as WSL does; a limit of 0 would not. Where the limit is 0 for good, as after `ulimit -c 0`, it
    cannot be raised and stays."""
    if resource.getrlimit(resource.RLIMIT_CORE)[1] != 0:
        resource.setrlimit(resource.RLIMIT_CORE, (1, 1))


def main():
    if len(sys.argv) < 4:
        sys.exit('usage: expect_exit.py CODE PATTERN PROGRAM [ARGUMENT ...]')
    expected = int(sys.argv[1])
    pattern = re.compile(sys.argv[2])
    # AddressSanitizer would set the limit of no_dump to 0.
    environment = dict(os.environ)
    environment['ASAN_OPTIONS'] = ':'.join(filter(None, (os.environ.get('ASAN_OPTIONS'), 'disable_coredump=0')))
    run = subprocess.run(sys.argv[3:], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace',
                         env=environment, preexec_fn=no_dump if resource is not None else None)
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
