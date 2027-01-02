#!/usr/bin/env python3
"""Runs a program of the asan preset that must read past a block of the game's heap, and checks that AddressSanitizer
says so: the control of dev_boot_window_asan (tests/dev_boot/tests.cmake).

Usage: python3 tests/dev_boot/asan_read.py PROGRAM [ARGUMENT ...]

What the program printed is shown only when the check fails, because CTest fails a test that prints a sanitizer's
report. Exit code: 0 the read was reported, 1 not, 77 skipped (the program ended with 77: no ROM, or no screen).
"""
import os
import re
import resource
import subprocess
import sys

EXIT_SKIP = 77
SANITIZER_EXIT = 1  # AddressSanitizer's exit code after a report
# What the report must say: a read, past the end of a block, and a block that the game's heap gave out.
REPORT = (
    ("a read past a heap block is reported", r"ERROR: AddressSanitizer: heap-buffer-overflow"),
    ("it is a read, not a write", r"^READ of size \d+"),
    ("it lies after the block's end", r" is located \d+ bytes after \d+-byte region"),
    ("the block is one of the game's heap", r"^ +#\d+ .* in port_heap_alloc "),
)


def no_dump():
    """Runs in the new process, before the program: a limit of 1 byte leaves no memory dump of the planned stop, also
    where the system hands dumps to a program of its own, as WSL does."""
    if resource.getrlimit(resource.RLIMIT_CORE)[1] != 0:
        resource.setrlimit(resource.RLIMIT_CORE, (1, 1))


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    environment = dict(os.environ)
    environment.pop("DEBUGINFOD_URLS", None)  # a report's system libraries are not looked up on the Internet
    done = subprocess.run(sys.argv[1:], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace",
                          env=environment, preexec_fn=no_dump)
    if done.returncode == EXIT_SKIP:
        print("skipped (exit code 77)")
        sys.exit(EXIT_SKIP)
    missing = [what for what, pattern in REPORT if re.search(pattern, done.stdout, re.M) is None]
    if done.returncode != SANITIZER_EXIT:
        missing.append("the program ends with exit code %d, not %d" % (SANITIZER_EXIT, done.returncode))
    for what in missing:
        print("FAIL: " + what)
    if missing:
        print("the program printed:\n" + done.stdout)
        sys.exit(1)
    print("ok: the read past a block of the game's heap is reported")


if __name__ == "__main__":
    main()
