#!/usr/bin/env python3
"""Compares two match logs, which final-mutiny-match --dev-match --match-log FILE writes (src/dev/match_log.c says what
is in them), and names the first frame where they differ.

    python3 tools/match_log.py A B              all matches of A with those of B
    python3 tools/match_log.py A B --match N M  only match N of A with match M of B; A and B may be the same file
    ... --columns NAME,NAME,...                 only these columns

It prints "the same" and ends with exit code 0, or prints the frame and every column that differs there and ends with 1.
Exit code 2: a file is no match log; 77: a file is missing, so CTest reports a skipped test.

It needs only Python 3.
"""
import argparse
import itertools
import os
import sys

EXIT_SKIP = 77


def stop(message):
    print('match_log: ' + message, file=sys.stderr)
    sys.exit(2)


def matches(path):
    """Yields one match after the other: its name, its columns and a generator of its frames' lines, which must be used
    up before the next match is asked for."""
    with open(path, encoding='ascii', errors='replace') as f:
        lines = iter(f)
        head = next(lines, None)
        while head is not None:
            if not head.startswith('match '):
                stop('%s: not a match log' % path)
            following = []

            def frames():
                for line in lines:
                    if line.startswith('match '):
                        following.append(line)
                        return
                    yield line.rstrip('\n')

            name = head.split(None, 2)[2].strip()
            columns = next(lines, '').split()
            yield name, columns, frames()
            head = following[0] if following else None


def pick(path, number):
    """The match with this number, from 1, and the generator that reads it, which must stay alive."""
    all_matches = matches(path)
    for i, match in enumerate(all_matches, 1):
        if i == number:
            return match, all_matches
        for _ in match[2]:
            pass
    stop('%s: there is no match %d in it' % (path, number))


def compare(what, a, b, wanted):
    """Returns how many frames the two matches share, or None after it has printed where they differ. wanted: the names
    of the columns to compare, or None for all."""
    for name in wanted or ():
        if name not in a[1]:
            stop('there is no column "%s"; there are %s' % (name, ' '.join(a[1])))
    kept = [i for i, name in enumerate(a[1]) if wanted is None or name in wanted]
    count = 0
    for x, y in itertools.zip_longest(a[2], b[2]):
        if x is None or y is None:
            print('%s: the %s log ends after frame %d, the other goes on' % (what, 'first' if x is None else 'second',
                                                                            count))
            return None
        if x != y:
            p, q = x.split(' '), y.split(' ')
            if len(p) != len(a[1]) or len(q) != len(a[1]):
                stop('%s: the line of frame %s is not whole' % (what, p[0]))
            if any(p[i] != q[i] for i in kept):
                print('%s: the logs differ at frame %s' % (what, p[0]))
                for i in kept:
                    if p[i] != q[i]:
                        print('    %-13s %-12s %s' % (a[1][i], p[i], q[i]))
                return None
        count += 1
    return count


def main():
    parser = argparse.ArgumentParser(description='Compares two match logs of final-mutiny-match --dev-match.')
    parser.add_argument('a', metavar='A')
    parser.add_argument('b', metavar='B')
    parser.add_argument('--match', nargs=2, type=int, metavar=('N', 'M'), help='match N of A with match M of B')
    parser.add_argument('--columns', metavar='NAME,...', help='compare only these columns')
    options = parser.parse_args()
    for path in (options.a, options.b):
        if not os.path.exists(path):
            print('match_log: skipped, there is no %s' % path)
            sys.exit(EXIT_SKIP)

    if options.match:
        a, reads_a = pick(options.a, options.match[0])
        b, reads_b = pick(options.b, options.match[1])
        pairs = [(a, b)]
    else:
        pairs = itertools.zip_longest(matches(options.a), matches(options.b))
    total = 0
    number = 0
    for number, (a, b) in enumerate(pairs, 1):
        if a is None or b is None:
            print('the %s log has only %d matches, the other has more' % ('first' if a is None else 'second',
                                                                          number - 1))
            sys.exit(1)
        what = 'match %d (%s)' % (options.match[0] if options.match else number, a[0])
        count = compare(what, a, b, options.columns.split(',') if options.columns else None)
        if count is None:
            sys.exit(1)
        total += count
    if total == 0:
        stop('there is no frame in the logs')
    print('the same: %d matches, %d frames' % (number, total))


if __name__ == '__main__':
    main()
