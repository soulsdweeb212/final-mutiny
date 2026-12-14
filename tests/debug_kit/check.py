#!/usr/bin/env python3
"""Runs one of the programs that plant a fault, and checks the report that they end with.

    check.py crash PROGRAM SOURCE MODE [--sanitized] [--no-report]
    check.py read PROGRAM SOURCE INDEX

crash: PROGRAM is crash_report_test, SOURCE its tests/debug_kit/crash.c. MODE is the fault. The program must end as it
would without the crash report, and the report must say what happened, in which frame, after how many retraces and
loads, and which functions were running. The command that the report gives for their files and lines is run, and must
lead to the marked line of SOURCE. With --sanitized the program is one of the asan preset: there the sanitizer's own
report must be whole and name that line, and where the game was must follow it, once.
--no-report switches the crash report off in the program, and this check must then fail: its negative control.

read: PROGRAM is debug_match_test, SOURCE the decompilation's src/ovl4/func_801161E8.c, which reads a man's state by
his number. For INDEX 4, one more than there are, AddressSanitizer must name the file and the line; for 3 nothing may be
reported.

What the program printed is only shown when the check fails, because CTest fails a test that prints a sanitizer's
report. Exit code: 0 all right, 1 not.
"""
import argparse
import os
import re
import resource
import shutil
import signal
import subprocess
import sys

WHERE = r'^Where: frame 12, retrace 5; resources loaded: 2, the last one 0x0011$'
# The fault: the signal that ends the program (None: exit code 0, and 1 for the hang, which the watchdog ends), the
# first line of the report, the function.
PLAIN = {
    'clean': (None, None, None),
    'read': (signal.SIGSEGV, r'^Final Mutiny crashed: SIGSEGV, .*, at address 0x10$', 'crash_read'),
    'wild': (signal.SIGSEGV, r'^Final Mutiny crashed: SIGSEGV, .*, at an address that cannot exist', 'crash_read'),
    'call': (signal.SIGSEGV, r'^Final Mutiny crashed: SIGSEGV, .*, at address 0x0$', 'crash_call'),
    'divide': (signal.SIGFPE, r'^Final Mutiny crashed: SIGFPE, .*, at address 0x', 'crash_divide'),
    'stack': (signal.SIGSEGV, r'^Final Mutiny crashed: SIGSEGV, .*, at address 0x', 'crash_stack'),
    'fatal': (signal.SIGABRT, r'^Final Mutiny stopped: the test asks for it$', 'crash_fatal'),
    'hang': (None, r'^Final Mutiny stopped: the game hangs: no new frame for 1 seconds$', 'crash_hang'),
}
SANITIZED = {
    'read': r'ERROR: AddressSanitizer: SEGV on unknown address',
    'wild': r'ERROR: AddressSanitizer: SEGV on unknown address',
    'call': r'ERROR: AddressSanitizer: SEGV on unknown address',
    'divide': r'runtime error: division by zero',
    'stack': r'ERROR: AddressSanitizer: stack-overflow',
    'overread': r'ERROR: AddressSanitizer: global-buffer-overflow',
    'shift': r'runtime error: shift exponent 40 is too large',
}


def no_dump():
    """Runs in the new process, before the program: a crash on purpose must not leave a memory dump behind. The limit of
    1 byte also stops a system that hands dumps to a program of its own, as WSL does; a limit of 0 would not. Where the
    limit is 0 for good, as after `ulimit -c 0`, it cannot be raised and stays."""
    if resource.getrlimit(resource.RLIMIT_CORE)[1] != 0:
        resource.setrlimit(resource.RLIMIT_CORE, (1, 1))


class Check:
    def __init__(self, command, show=True):
        self.show = show
        # Without DEBUGINFOD_URLS: Clang's AddressSanitizer would ask the Internet for the system libraries' lines.
        environment = {name: value for name, value in os.environ.items() if name != 'DEBUGINFOD_URLS'}
        # AddressSanitizer would set the limit of no_dump to 0.
        environment['ASAN_OPTIONS'] = ':'.join(filter(None, (os.environ.get('ASAN_OPTIONS'), 'disable_coredump=0')))
        run = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace',
                             timeout=60, env=environment, preexec_fn=no_dump)
        self.code = run.returncode
        self.text = run.stdout
        self.lines = run.stdout.splitlines()
        self.failed = False

    def expect(self, ok, what):
        if not ok:
            print('FAIL: ' + what)
            self.failed = True

    def find(self, pattern, what, start=0):
        """The number of the first line from start on that pattern matches."""
        for i in range(start, len(self.lines)):
            if re.search(pattern, self.lines[i]):
                return i
        self.expect(False, what)
        return start

    def end(self, what):
        if self.failed:
            if self.show:
                print('exit code %d, and the program printed:\n%s' % (self.code, self.text))
            return 1
        print('ok: ' + what)
        return 0


def marked_line(source, mode):
    """The number of the line of crash.c that the mode's fault is in."""
    with open(source, encoding='utf-8') as f:
        for number, line in enumerate(f, 1):
            mark = re.search(r'/\* here: (.*) \*/', line)
            if mark and mode in mark.group(1).split(', '):
                return number
    sys.exit('check.py: no line of %s is marked for %s' % (source, mode))


def crash(args):
    command = [args.program, args.mode] + (['no-report'] if args.no_report else [])
    check = Check(command, show=not args.no_report)
    if args.mode == 'clean':
        check.expect(check.code == 0 and check.text == '', 'a run without a fault ends with code 0 and prints nothing')
        return check.end('a run without a fault prints nothing')
    # AddressSanitizer does not see who called address 0, only who called him.
    line = marked_line(args.source, 'call-from' if args.mode == 'call' and args.sanitized else args.mode)
    if args.sanitized and args.mode in SANITIZED:
        check.expect(check.code == 1, 'the program ends with exit code 1, as the sanitizers do')
        first = check.find(SANITIZED[args.mode], "the sanitizer's report is there")
        last = check.find(r'crash\.c:%d\b' % line, 'the report names crash.c:%d' % line, first)
        if 'AddressSanitizer' in SANITIZED[args.mode]:
            last = check.find(r'^==\d+==ABORTING$', "the sanitizer's report is whole", first)
        check.find(WHERE, 'where the game was follows the report', last + 1)
        check.expect(len(re.findall('^Where:', check.text, re.M)) == 1, 'where the game was is said once')
        check.expect('Final Mutiny crashed' not in check.text, "the port leaves the fault to the sanitizer")
        return check.end('%s: the sanitizer names crash.c:%d, and the port says where the game was' % (args.mode, line))

    number, message, function = PLAIN[args.mode]
    if args.mode == 'hang':
        check.expect(check.code == 1, 'the watchdog ends the program with exit code 1')
    else:
        check.expect(check.code == -number, 'signal %d ends the program' % number)
    first = check.find(message, 'the report says what happened')
    where = check.find(WHERE, 'the report says where the game was', first)
    check.expect(len(re.findall('^Where:', check.text, re.M)) == 1, 'where the game was is said once')
    # A hang's report has one list for each thread: the game's is the one with the function.
    start = where + 1
    if args.mode == 'hang':
        check.expect(len(re.findall('^Thread ', check.text, re.M)) >= 2, 'the report lists the threads')
    tool = shutil.which('addr2line')
    if tool is None:
        return check.end('%s: the report is right; no addr2line to check its addresses' % args.mode)
    found = []
    for i in range(start, len(check.lines)):
        command = check.lines[i].partition('Their files and lines: ')[2].split()
        if command[:1] == ['addr2line']:
            lines = subprocess.run([tool] + command[1:], stdout=subprocess.PIPE, text=True, check=True).stdout
            found.append(lines)
    wanted = r'^%s at .*crash\.c:%d\b' % (function, line)
    check.expect(any(re.search(wanted, lines, re.M) for lines in found),
                 "the report's addresses lead to %s at crash.c:%d, but to\n%s" % (function, line, '\n'.join(found)))
    if args.mode not in ('call', 'stack'):  # the one list stops at the caller, the other is too long
        check.expect(any(re.search(r'^game at .*crash\.c:', lines, re.M) for lines in found),
                     'the list goes on to the function that called it')
    return check.end('%s: the report says what and where, and its addresses lead to crash.c:%d' % (args.mode, line))


def read(args):
    index = int(args.mode)
    check = Check([args.program, 'read', str(index)])
    if index < 4:
        check.expect(check.code == 0 and check.text == '', "reading man %d's record reports nothing" % index)
        return check.end("reading man %d's record reports nothing" % index)
    with open(args.source, encoding='utf-8') as f:
        numbers = [n for n, text in enumerate(f, 1) if 'D_80159990[arg0].f14 ==' in text]
    check.expect(len(numbers) == 1, 'one line of %s reads the record' % args.source)
    check.expect(check.code == 1, 'the program ends with exit code 1, as AddressSanitizer does')
    first = check.find(r'ERROR: AddressSanitizer: global-buffer-overflow', 'the report is there')
    frame = check.find(r'^\s+#0 .* func_801161E8 .*func_801161E8\.c:%d\b' % numbers[0],
                       'its first function is func_801161E8, with the line %d' % numbers[0], first)
    check.find(r"after global variable 'D_80159990'", 'the report names the variable', frame)
    check.find(r'^Where: ', 'where the game was follows the report', frame)
    return check.end('the read past the last man is reported at func_801161E8.c:%d' % numbers[0])


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('kind', choices=('crash', 'read'))
    parser.add_argument('program')
    parser.add_argument('source')
    parser.add_argument('mode')
    parser.add_argument('--sanitized', action='store_true')
    parser.add_argument('--no-report', action='store_true')
    args = parser.parse_args()
    sys.exit(crash(args) if args.kind == 'crash' else read(args))


if __name__ == '__main__':
    main()
