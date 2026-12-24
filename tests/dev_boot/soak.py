#!/usr/bin/env python3
"""A soak run of the developer boot: the game from its boot for a number of frames with random buttons on all four
controllers (--random-pads SEED), and a check that nothing went wrong on the way.

Usage: python3 tests/dev_boot/soak.py KIND FOLDER PROGRAM --dev-boot FRAMES --random-pads SEED [OPTION ...]

KIND:
  soak        the run must end with exit code 0 and an error log that says it ended and holds no crash, hang, stand-in,
              port_fatal, sanitizer or failure line.
  soak-control  the control: PROGRAM's options plant a fault at frame 100 (--fault crash or --fault fatal), and the
              check must find it in the error log.
FOLDER gets the error log, KIND_errors.log. PROGRAM and its options are the boot's command line; this script adds
--error-log. It prints the overlay loads that the random buttons led to, so that a run says how far it went.
Exit code: 0 passed, 1 failed, 77 skipped (no ROM).
"""
import os
import re
import subprocess
import sys

EXIT_SKIP = 77
LOAD = re.compile(r"^dev-boot: frame (\d+): overlay (\d) loaded \(seed [0-9A-F]+, loop bits 0x([0-9A-F]+)\)$", re.M)
BAD_LINE = re.compile(r"crashed|hangs|stand-in|port_fatal|sanitizer|dev-boot failed")


def check(returncode, log):
    """The failures of the run, as lines."""
    failures = [f"the error log says: {line}" for line in log.splitlines() if BAD_LINE.search(line)]
    if "the run ends (passed)" not in log:
        failures.append("the error log does not say that the run ended and passed")
    if returncode != 0:
        failures.append(f"the boot ended with exit code {returncode}")
    return failures


def main():
    if len(sys.argv) < 5 or sys.argv[1] not in ("soak", "soak-control"):
        sys.exit(__doc__)
    kind, folder, program = sys.argv[1], sys.argv[2], sys.argv[3:]
    os.makedirs(folder, exist_ok=True)
    log_path = os.path.join(folder, f"{kind}_errors.log")
    done = subprocess.run([*program, "--error-log", log_path], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          text=True, errors="replace")
    sys.stdout.write(done.stdout)
    if done.returncode == EXIT_SKIP:
        sys.exit(EXIT_SKIP)
    log = open(log_path, encoding="utf-8", errors="replace").read() if os.path.exists(log_path) else ""
    loads = [f"overlay {n} at frame {frame}" for frame, n, bits in LOAD.findall(done.stdout)]
    print(f"the overlay loads: {', '.join(loads) or 'none'}")
    failures = check(done.returncode, log)
    if kind == "soak-control":
        ok = any(failure.startswith("the error log says:") for failure in failures)
        print(f"{'ok' if ok else 'FAIL'}: with a planted fault the check finds it "
              f"({'; '.join(failures) or 'it found nothing'})")
        sys.exit(0 if ok else 1)
    for failure in failures:
        print(f"FAIL: {failure}")
    if not failures:
        print("ok: the soak run ended with no fault in its error log")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
