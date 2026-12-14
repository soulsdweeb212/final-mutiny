#!/usr/bin/env python3
"""The test of what gdb shows of the game: tools/gdb/man.py's line for a man's record, and a macro of the game by name,
which a Debug build's -g3 puts into the debug information.

    gdb_check.py GDB PROGRAM PRINTER PORT_H COMPILER [FAULT]

PROGRAM is debug_match_test (tests/debug_kit/match.c), which fills the records in. gdb runs it without anybody at the
keyboard, stops in the game's func_8011D3C0 and prints. The macro is RES_COUNT, of the decompilation's include/port.h
(PORT_H); its value is read from there. COMPILER is CMake's name for the program's compiler: Clang leaves the types
that a game file gives to the variables of other files out of the debug information, so gdb knows D_80159990 only as
bytes there, and the test asks for the men by number and by handle alone.
The faults: "health" has the program write another health, "no-macro" asks for a macro that does not exist. The test
must then fail.
Exit code: 0 all right, 1 not, 77 when gdb may not run a program here (CTest then reports the test as skipped).
"""
import os
import re
import subprocess
import sys

MEN = [
    'man 0: wrestler 33 (player, in the match), state 0x7E step 0, animation 0x2E70 frame 12 (18 left), '
    'health 200/255, body 0 0 0 0 0, in the ring at (85.0, 124.0, -60.5), angle 0x800 (180 deg), '
    'opponent 1 at distance 120.2, partner 2',
    'man 1: wrestler 34 (computer, in the match, the other team), state 0x7F step 1, animation 0x2E71 frame 12 '
    '(18 left), health 199/255, body 0 0 0 0 0, on the apron at (85.0, 124.0, -60.5), angle 0x400 (90 deg), '
    'opponent 0 at distance 120.2, partner 2',
    'man 2: wrestler 35 (player, in the match), state 0x80 step 2, animation 0x2E72 frame 12 (18 left), '
    'health 198/255, body 0 0 0 0 0, place 0x4 at (85.0, 124.0, -60.5), angle 0x000 (0 deg), '
    'opponent 0 at distance 120.2, partner 2',
    'man 3: empty',
]


def main():
    if len(sys.argv) < 6:
        sys.exit('usage: gdb_check.py GDB PROGRAM PRINTER PORT_H COMPILER [FAULT]')
    gdb, program, printer, port_h = sys.argv[1:5]
    fault = sys.argv[6] if len(sys.argv) > 6 else ''
    with open(port_h, encoding='utf-8') as f:
        res_count = int(re.search(r'#define RES_COUNT\s+(0x[0-9A-Fa-f]+)u', f.read()).group(1), 16)
    macro = 'RES_COUNTER' if fault == 'no-macro' else 'RES_COUNT'
    # Each command, and what it must print. The second group starts from an error on purpose: it must not end gdb.
    asks = [
        ('man', '\n'.join(MEN)),
        ('man a', MEN[1]),
        ('man 0x51000001', MEN[2]),
        ('print %s' % macro, '= %d\n' % res_count),
        ('info macro %s' % macro, '#define RES_COUNT'),
    ]
    if 'Clang' not in sys.argv[5]:
        asks += [
            ('man &D_80159990[2]', MEN[2]),
            ('man D_80159990[0]', MEN[0]),
            ('print D_80159990[a]', MEN[1]),
        ]
    command = [gdb, '-nx', '-batch', '-iex', 'set debuginfod enabled off', '-ex', 'set width 0',
               '-ex', 'source %s' % printer, '-ex', 'break func_8011D3C0', '-ex', 'run']
    for i, (ask, _) in enumerate(asks):
        command += ['-ex', 'echo \\n<%d>\\n' % i, '-ex', ask]
    command += ['-ex', 'echo \\n<end>\\n', '-ex', 'man 7', '-ex', 'kill', '--args', program, 'men']
    if fault == 'health':
        command.append('health')
    # LeakSanitizer cannot work under a debugger; AddressSanitizer itself can.
    environment = dict(os.environ, LC_ALL='C', ASAN_OPTIONS='detect_leaks=0')
    run = subprocess.run(command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                         text=True, errors='replace', timeout=120, env=environment)
    if 'Could not trace the inferior process' in run.stdout or 'ptrace: Operation not permitted' in run.stdout:
        print('skipped: gdb may not run a program here')
        sys.exit(77)
    failed = False
    for i, (ask, wanted) in enumerate(asks):
        answer = re.search(r'\n<%d>\n(.*?)\n<' % i, run.stdout, re.S)
        if answer is None or wanted not in answer.group(1) + '\n':
            print('FAIL: (gdb) %s\nprinted\n%s\nexpected\n%s\n'
                  % (ask, answer.group(1) if answer else 'nothing', wanted))
            failed = True
    if '7 is neither a man (0 to 3) nor a handle' not in run.stdout:
        print('FAIL: (gdb) man 7 says that there is no such man')
        failed = True
    if failed:
        print('gdb printed:\n' + run.stdout)
        sys.exit(1)
    print('ok: gdb prints the men and %s (%d)' % (macro, res_count))


if __name__ == '__main__':
    main()
