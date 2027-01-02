#!/usr/bin/env python3
"""Checks that no option of the developer match that writes a file destroys another file: it runs the program with each
of them on files that it makes itself, and compares their bytes before and after.

Usage: python3 tests/dev_match/keeps_files.py FOLDER PROGRAM --dev-match --headless

Exit code: 0 when every file was kept, 1 when one was not, 77 without the ROM. It empties FOLDER first.
"""
import os
import shutil
import subprocess
import sys

OPTIONS = ('--match-log', '--men-log', '--draw-log', '--res-log', '--record-pads')  # every option that writes a file
TEXT = b'match 1 was the best one\nframe 1 of the film: a resource\n'
g_failed = 0


def expect(ok, what):
    global g_failed
    print('%s: %s' % ('ok' if ok else 'FAIL', what))
    g_failed += not ok


def read(path):
    with open(path, 'rb') as f:
        return f.read()


def write(path, data):
    with open(path, 'wb') as f:
        f.write(data)


def run(*arguments):
    """The output of a match of two frames, which its frame cap ends."""
    done = subprocess.run(sys.argv[2:] + ['--frame-cap', '2', *arguments], stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, errors='replace')
    if done.returncode == 77:
        print('keeps_files: skipped (exit code 77)')
        sys.exit(77)
    expect(done.returncode == 1, 'exit code %d after %s' % (done.returncode, ' '.join(arguments)))
    return done.stdout


def main():
    shutil.rmtree(sys.argv[1], ignore_errors=True)
    os.makedirs(sys.argv[1])
    os.chdir(sys.argv[1])
    played = 'frame 2: the match is not over at its frame cap'

    for option in OPTIONS:
        log = option[2:]
        # Two frames are a few reads of the controllers, 24 bytes each, behind the pad file's 8.
        expect(played in run(option, log) and len(read(log)) > (40 if option == '--record-pads' else 100),
               option + ' writes a new file')
        first = read(log)
        write(log, first + b'more\n')
        expect(played in run(option, log) and read(log) == first, option + ' replaces its older log')

    write('file', TEXT)
    os.link('file', 'hard link')
    os.symlink('file', 'link')
    for option, other in zip(OPTIONS, OPTIONS[1:] + OPTIONS[:1]):
        for name in ('file', 'hard link', 'link'):
            expect('stays as it is' in run(option, name) and read('file') == TEXT, '%s keeps "%s"' % (option, name))
        before = read(other[2:])
        expect('stays as it is' in run(option, other[2:]) and read(other[2:]) == before,
               '%s keeps the log of %s' % (option, other))
        if os.geteuid() != 0:  # root may read and write everything
            for mode in (0o200, 0o400):
                os.chmod('file', mode)
                output = run(option, 'file')
                os.chmod('file', 0o600)
                expect('Permission denied' in output and read('file') == TEXT, '%s keeps a file with the rights %o'
                       % (option, mode))
        expect('FAIL: .: ' in run(option, '.'), option + ' does not take a folder')
        expect(played in run(option, '/dev/null'), option + ' takes /dev/null')

    write('both', b'')
    os.symlink('both', 'the same')
    expect('is being written to already' in run(OPTIONS[0], 'both', OPTIONS[1], 'the same'),
           'two options do not write to one file')
    sys.exit(1 if g_failed else 0)


if __name__ == '__main__':
    main()
