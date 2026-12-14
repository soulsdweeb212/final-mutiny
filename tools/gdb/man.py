"""gdb shows the game's man records, the four wrestlers of a match, as one readable line each.

    man 1: wrestler 2 (computer, in the match), state 0x01 step 0, animation 0x2E70 frame 12 (18 left),
    health 200/255, body 50 50 50 50 50, in the ring at (85.0, 124.0, -60.5), angle 0x800 (180 deg),
    opponent 0 at distance 120.2, partner 2

(one line in gdb). VS Code's launch entries for the match load this file (.vscode/launch.json). In gdb in a terminal,
type `source tools/gdb/man.py` in this repository's folder. Then:

    man               all four
    man 1             man 1
    man task->unk2C   the man that an expression leads to: a pointer, a record, or one of the game's 32-bit handles
    print D_80159990[1]   the line, then every field of the record as the game file at hand declares it

The records are D_80159990, four of 0x358 bytes. The decompilation's files each declare the fields that they use, under
names that are only offsets, so this file reads the bytes by their offsets. It shows a field only if its meaning is
established. Each has its source here: a file of the decompilation's src/ovl4, or what its comments say:

    +0x08, +0x0C  number of the opponent, of the partner         func_800E5890.c: Task +0x04 and +0x08, then the records
    +0x14, +0x18  state, step in it                              func_800E5890.c: D_80144CF0[state](task)
    +0x82         place: 1 in the ring, 2 on the apron           func_801300F0.c (the bits)
    +0x9E         his number, 0 to 3                             func_80114DBC.c
    +0xA0         wrestler's id, -1 for an empty place           func_80115000.c (D_800A4038, the ids of the match)
    +0xA2, +0xA4, +0xA6  animation: frames left, frame, id       func_8012F848.c
    +0xAA, +0xAC  health, its upper limit                        func_8011CD60.c, func_80114DBC.c
    +0xE9         0x08 computer, 0x10 in the match, 0x04 referee, 0x02 manager or run-in, 0x20 the other team
                                                                 func_80115000.c
    +0x10C        angle he faces, 0x1000 a full turn             func_8011D848.c, func_800EBA84.c
    +0x120        position of his body's first part              func_800E5890.c: his place in the distance below
    +0x2B8        distance to the opponent                       func_800E5890.c
    +0x2C4        five body values, 50 at the start              func_80114DBC.c

In a singles match each man's partner is his own number.
What each state number means is not established, so states are numbers.
Adapted in part from Turnbuckle Dive's tools/gdb/wrestler.py (MIT, Copyright (c) 2026 soulsdweeb212).
"""
import struct

import gdb

MAN_BYTES = 0x358
MEN = 4
HANDLE_BASE = 0x51000000  # PORT_SLOT_BASE in src/slots.h


def table():
    """The address of man 0's record."""
    return int(gdb.parse_and_eval("(unsigned long)&'D_80159990'"))


def read(address):
    return bytes(gdb.selected_inferior().read_memory(address, MAN_BYTES))


def describe(record):
    """The line for the 0x358 bytes of a record."""
    def s16(offset):
        return struct.unpack_from('<h', record, offset)[0]

    def s32(offset):
        return struct.unpack_from('<i', record, offset)[0]

    def floats(offset, count):
        return struct.unpack_from('<%df' % count, record, offset)

    number = s16(0x9E)
    if s16(0xA0) == -1:
        return 'man %d: empty' % number
    flags = record[0xE9]
    role = ['computer' if flags & 8 else 'player']
    for bit, text in ((0x10, 'in the match'), (4, 'referee'), (2, 'manager or run-in'), (0x20, 'the other team')):
        if flags & bit:
            role.append(text)
    place = struct.unpack_from('<H', record, 0x82)[0]
    if place & 1:
        where = 'in the ring'
    elif place & 2:
        where = 'on the apron'
    else:
        where = 'place 0x%X' % place
    angle = s32(0x10C)
    return ('man %d: wrestler %d (%s), state 0x%02X step %d, animation 0x%04X frame %d (%d left), health %d/%d, '
            'body %s, %s at (%.1f, %.1f, %.1f), angle 0x%03X (%d deg), opponent %d at distance %.1f, partner %d'
            % ((number, s16(0xA0), ', '.join(role), s32(0x14), s32(0x18), s16(0xA6) & 0xFFFF, s16(0xA4), s16(0xA2),
                s16(0xAA), s16(0xAC), ' '.join('%.0f' % value for value in floats(0x2C4, 5)), where)
               + floats(0x120, 3)
               + (angle & 0xFFF, (angle & 0xFFF) * 360 // 0x1000, s32(0x08), floats(0x2B8, 1)[0], s32(0x0C))))


def address_of(value):
    """Where the man is that a value of gdb's names."""
    kind = value.type.strip_typedefs()
    if kind.code in (gdb.TYPE_CODE_PTR, gdb.TYPE_CODE_ARRAY):
        address = int(value.cast(gdb.lookup_type('unsigned long')) if kind.code == gdb.TYPE_CODE_PTR
                      else value.address)
    elif kind.code == gdb.TYPE_CODE_STRUCT:
        address = int(value.address)
    else:
        number = int(value)
        if 0 <= number < MEN:
            return table() + number * MAN_BYTES
        if not HANDLE_BASE < number < HANDLE_BASE + 0x100000:
            raise gdb.GdbError('%s is neither a man (0 to 3) nor a handle' % value)
        # src/slots.c: the address behind each handle, 0 for one that was never given out.
        address = int(gdb.parse_and_eval("(unsigned long)'slots.c'::g_addresses[%d]" % (number - HANDLE_BASE)))
    if address < table() or address >= table() + MEN * MAN_BYTES or (address - table()) % MAN_BYTES != 0:
        raise gdb.GdbError('0x%x is not the start of one of the four men (D_80159990)' % address)
    return address


class ManCommand(gdb.Command):
    """Print the men of the match, one line each: man [NUMBER | EXPRESSION]
Without an argument all four. An expression may be a pointer, a record or one of the game's handles."""

    def __init__(self):
        super().__init__('man', gdb.COMMAND_DATA, gdb.COMPLETE_EXPRESSION)

    def invoke(self, argument, from_tty):
        if argument.strip():
            print(describe(read(address_of(gdb.parse_and_eval(argument)))))
            return
        for number in range(MEN):
            print(describe(read(table() + number * MAN_BYTES)))


class ManPrinter:
    """A record in gdb's print and in VS Code's variables: the line, and the fields below it."""

    def __init__(self, value):
        self.value = value

    def to_string(self):
        return describe(read(int(self.value.address)))

    def children(self):
        for field in self.value.type.strip_typedefs().fields():
            if field.name:
                yield field.name, self.value[field]


def look_up(value):
    """The printer for a value, if it is a man's record. Every game file has a type of its own for it (Man, W, Ent ...),
    and other records may have the same name, so the size and the place decide."""
    kind = value.type.strip_typedefs()
    if kind.code != gdb.TYPE_CODE_STRUCT or kind.sizeof != MAN_BYTES or value.address is None:
        return None
    try:
        offset = int(value.address) - table()
    except gdb.error:
        return None
    if 0 <= offset < MEN * MAN_BYTES and offset % MAN_BYTES == 0:
        return ManPrinter(value)
    return None


look_up.__name__ = 'final-mutiny-man'
gdb.pretty_printers[:] = [p for p in gdb.pretty_printers if getattr(p, '__name__', '') != look_up.__name__]
gdb.pretty_printers.insert(0, look_up)
ManCommand()
