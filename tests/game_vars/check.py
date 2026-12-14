"""Checks every variable of the game after the match program has filled it from the ROM.

    python3 tests/game_vars/check.py --program game_vars_check --map PORT/game_vars.tsv [--or-rom FILE] [--fault NAME]

It runs the program (tests/game_vars/main.c), which fills the variables and writes their bytes, and works out on its own
what each byte must be: from the ROM, which it reads itself, from the decompilation's map of the variables, and from the
program's symbols, which the tool nm lists. It shares no code with the filler (src/game_vars_fill.c) and none with the
tool that writes the filler's tables (tools/game_vars.py), and it takes no place of a variable or a function from them.
It compares

- the place, the size and the alignment of every variable of the map (the size twice: the symbol's and the sizeof that
  the program writes);
- every value with the ROM's bytes read big-endian, and every byte between the fields with 0;
- every address with the name of the variable that the PC's address lies in: the place it has in that variable must be
  the place of the same thing on the N64, worked out backwards from the PC's layout. Names carry their N64 address, so
  this check does not rest on the map's own address column either (two names are known to differ, EXCEPTIONS);
- every function in a table with the symbol at the PC's address, whose name carries the N64 address too;
- every handle with the address it stands for;
- every variable that starts as zeros with zeros.

--fault makes the check fail on purpose: "unturned", "moved" and "function" have the program spoil the first value,
address or function that fits, and "small" reads a map in which one variable is 8 bytes larger than the program has it.

The ROM is the first of $FM_ROM, baserom.z64 in the current folder and the file given with --or-rom, in any byte order.
Exit codes: 0 everything is equal; 1 something differs; 2 the check could not run; 77 no ROM, for CTest.
"""
from __future__ import annotations

import argparse
import bisect
import hashlib
import os
import re
import struct
import subprocess
import sys
from pathlib import Path

ROM_SHA1 = "91cee3d096f4a76644d8b35b9aead6448909abd1"
# Names whose number is not their address: the tables that the N64's code reaches from an address below them.
EXCEPTIONS = {"D_80143CE6": 0x80144670, "D_80143D32": 0x801446BC}
# What the N64's boot code sets before the program starts: osTvType, 1 for NTSC.
START_VALUES = {"D_80000300": struct.pack("<I", 1)}
# The display-list commands whose second word is an address (the N64's gbi.h, F3DEX2).
ADDRESS_COMMANDS = {0x01, 0xDA, 0xDC, 0xDE, 0xFD, 0xFE, 0xFF}
N64_WIDTH = {"1": 1, "2": 2, "4": 4, "8": 8, "p": 4, "f": 4, "h": 4, "n": 4, "g": 8}
NAMED_ADDRESS = re.compile(r"(?:D|rom|func)_([0-9A-F]{8})\Z")


def read_rom(fallback: str | None) -> bytes | None:
    for path in (os.environ.get("FM_ROM"), "baserom.z64", fallback):
        if path and Path(path).is_file():
            break
    else:
        return None
    data = bytearray(Path(path).read_bytes())
    if data[:4] == b"\x37\x80\x40\x12":     # 16-bit halves swapped
        data[0::2], data[1::2] = data[1::2], data[0::2]
    elif data[:4] == b"\x40\x12\x37\x80":   # 32-bit words little-endian
        data[0::4], data[1::4], data[2::4], data[3::4] = data[3::4], data[2::4], data[1::4], data[0::4]
    if hashlib.sha1(data).hexdigest() != ROM_SHA1:
        sys.exit(f"check: {path} is not the supported ROM")
    return bytes(data)


class Object:
    def __init__(self, cells: list[str]):
        self.name, self.kind, self.layout = cells[0], cells[6], cells[7]
        self.n64, self.n64_bytes, self.pc_bytes, self.align = (int(cells[i], 16) for i in (1, 3, 4, 5))
        self.section = cells[2]
        self.fields: list[tuple[int, int, str]] = []    # every field of every row: N64 place, PC place, code
        self.same = True                                # the same layout on both machines
        if self.layout not in ("-", "?") and self.kind != "func":
            n64 = pc = 0
            for part in self.layout.split(";"):
                count, n64_row, pc_row, fields = part.split(":")
                places = [field.split(".") for field in fields.split(",") if field]
                for _ in range(int(count, 16)):
                    self.fields += [(n64 + int(a, 16), pc + int(b, 16), code) for a, b, code in places]
                    n64 += int(n64_row, 16)
                    pc += int(pc_row, 16)
                self.same = self.same and n64_row == pc_row
        self.pc_places = [field[1] for field in self.fields]

    def n64_place(self, pc: int) -> int | None:
        """The N64 offset of the thing at offset pc of the PC variable."""
        if self.same:
            return pc
        i = bisect.bisect_right(self.pc_places, pc) - 1
        if i < 0:
            return None
        n64, start, code = self.fields[i]
        if pc - start >= (N64_WIDTH[code] if code in "1248" else 1):
            return None
        return n64 + (pc - start)


def read_map(path: str) -> tuple[dict[str, tuple[int, int | None]], list[Object]]:
    sections: dict[str, tuple[int, int | None]] = {}
    objects = []
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        words = line.split()
        if line.startswith("#"):
            if words[1:2] == ["section"]:
                sections[words[2]] = (int(words[3], 16), None if words[6] == "-" else int(words[6], 16))
        elif line:
            objects.append(Object(line.split("\t")))
    return sections, objects


def read_symbols(program: str) -> dict[str, tuple[int, int]]:
    """The program's symbols: name -> (address in the file, size; 0 where the linker made the name)."""
    text = subprocess.run(["nm", "-S", "--defined-only", program], check=True, capture_output=True, text=True).stdout
    symbols = {}
    for line in text.splitlines():
        words = line.split()
        if len(words) >= 3:
            symbols[words[-1]] = (int(words[0], 16), int(words[1], 16) if len(words) == 4 else 0)
    return symbols


class Dump:
    """What the program wrote: where game_var_map is, the handles, and each variable's address and bytes."""
    def __init__(self, data: bytes):
        self.anchor = 0
        self.handles: dict[int, int] = {}
        self.objects: dict[str, tuple[int, bytes]] = {}
        at = 0
        while True:
            end = data.index(b"\n", at)
            words = data[at:end].decode("ascii").split()
            at = end + 1
            if words[0] == "end":
                return
            if words[0] == "anchor":
                self.anchor = int(words[1], 16)
            elif words[0] == "handle":
                self.handles[int(words[1], 16)] = int(words[2], 16)
            else:
                size = int(words[3], 16)
                self.objects[words[1]] = (int(words[2], 16), data[at:at + size])
                at += size


class Checker:
    def __init__(self, rom: bytes, sections: dict, objects: list[Object], symbols: dict, dump: Dump):
        self.rom, self.sections, self.symbols, self.dump = rom, sections, symbols, dump
        self.variables = [obj for obj in objects if obj.kind != "func"]
        self.functions = [obj for obj in objects if obj.kind == "func"]
        self.base = dump.anchor - symbols["game_var_map"][0]    # where the system loaded the program
        self.failures: list[str] = []
        self.counts: dict[str, int] = {}
        # Every variable by the address its symbol has, for turning a PC address back into a name.
        self.places = sorted((self.base + symbols[obj.name][0], obj) for obj in self.variables if obj.name in symbols)
        self.starts = [place for place, _ in self.places]
        self.function_names: dict[int, set[str]] = {}
        for name, (address, _) in symbols.items():
            self.function_names.setdefault(self.base + address, set()).add(name)
        self.inside_values: list[str] = []

    def fail(self, text: str) -> None:
        self.failures.append(text)

    def count(self, what: str) -> None:
        self.counts[what] = self.counts.get(what, 0) + 1

    def n64_address(self, pointer: int) -> tuple[int, str] | None:
        """The N64 address of what the PC's pointer points at, by the variable's name, and that name."""
        i = bisect.bisect_right(self.starts, pointer) - 1
        if i < 0:
            return None
        start, obj = self.places[i]
        if pointer - start >= obj.pc_bytes:
            return None
        place = obj.n64_place(pointer - start)
        if place is None:
            return None
        named = NAMED_ADDRESS.match(obj.name)
        address = EXCEPTIONS.get(obj.name, int(named.group(1), 16) if named else None)
        if address is None:
            return None
        if obj.fields and not any(n64 == place for n64, _, _ in self.near(obj, place)):
            self.inside_values.append(f"{obj.name}+{place:#x}")
        return address + place, obj.name

    @staticmethod
    def near(obj: Object, place: int) -> list[tuple[int, int, str]]:
        i = bisect.bisect_right(obj.fields, (place, 1 << 62, "")) - 1
        return obj.fields[max(0, i):i + 1]

    def check_address(self, where: str, word: int, pointer: int, what: str) -> None:
        if word == 0:
            if pointer != 0:
                self.fail(f"{where}: {what} is {pointer:#x}, the ROM has none")
            self.count(f"{what}, none")
            return
        found = self.n64_address(pointer)
        if found is None or found[0] != word:
            place = "no variable" if found is None else f"{found[1]}, N64 address {found[0]:08X}"
            self.fail(f"{where}: {what} leads to {place}, the ROM has {word:08X}")
        self.count(what)

    def check_function(self, where: str, word: int, pointer: int) -> None:
        if word == 0 and pointer == 0:
            self.count("function, none")
        elif f"func_{word:08X}" not in self.function_names.get(pointer, ()):
            names = ", ".join(sorted(self.function_names.get(pointer, {"no function"})))
            self.fail(f"{where}: function leads to {names}, the ROM has {word:08X}")
        else:
            self.count("function")

    def check_field(self, obj: Object, where: str, code: str, n64: bytes, pc: bytes) -> None:
        if code in "1248":
            if pc != n64[::-1]:
                self.fail(f"{where}: the {code}-byte value is {pc[::-1].hex()}, the ROM has {n64.hex()}")
            self.count(f"{code}-byte value")
            return
        word = int.from_bytes(n64[-4:], "big")
        if code == "p":
            self.check_address(where, word, int.from_bytes(pc, "little"), "address")
        elif code == "f":
            self.check_function(where, word, int.from_bytes(pc, "little"))
        elif code == "h":
            handle = int.from_bytes(pc, "little")
            if handle and handle not in self.dump.handles:
                self.fail(f"{where}: {handle:#x} is no handle")
            else:
                self.check_address(where, word, self.dump.handles.get(handle, 0), "handle")
        elif code == "n":
            number = int.from_bytes(pc, "little", signed=True)
            if 0x80000000 <= word < 0x80800000:
                self.check_address(where, word, number, "number or address, an address")
            elif number != int.from_bytes(n64, "big", signed=True):
                self.fail(f"{where}: the number is {number:#x}, the ROM has {word:08X}")
            else:
                self.count("number or address, a number")
        else:
            w0, w1 = struct.unpack("<QQ", pc)
            first = int.from_bytes(n64[:4], "big")
            if w0 != first:
                self.fail(f"{where}: the command's first word is {w0:#x}, the ROM has {first:08X}")
            if first >> 24 in ADDRESS_COMMANDS:
                self.check_address(where, word | 0x80000000, w1, "command's address")
            elif w1 != word:
                self.fail(f"{where}: the command's second word is {w1:#x}, the ROM has {word:08X}")
            self.count("display-list command")

    def check_object(self, obj: Object) -> None:
        if obj.name not in self.symbols or obj.name not in self.dump.objects:
            self.fail(f"{obj.name}: the program has no such variable")
            return
        symbol, size = self.symbols[obj.name]
        address, data = self.dump.objects[obj.name]
        named = NAMED_ADDRESS.match(obj.name)
        if named and EXCEPTIONS.get(obj.name, int(named.group(1), 16)) != obj.n64:
            self.fail(f"{obj.name}: its N64 address is {obj.n64:08X}")
        if f"__odr_asan_gen_{obj.name}" in self.symbols:
            size = len(data)    # clang's AddressSanitizer counts its guard bytes into the symbol's size
        if size != obj.pc_bytes or len(data) != obj.pc_bytes:
            self.fail(f"{obj.name}: the variable has {min(size, len(data)):#x} bytes, the map says {obj.pc_bytes:#x}")
            return
        if address != self.base + symbol or address % obj.align:
            self.fail(f"{obj.name}: filled at {address:#x}, the variable is at {self.base + symbol:#x}, "
                      f"alignment {obj.align:#x}")
            return
        if obj.kind in ("zero", "port"):
            expected = START_VALUES.get(obj.name, b"").ljust(obj.pc_bytes, b"\0")
            if data != expected:
                place = next(i for i in range(len(data)) if data[i] != expected[i])
                self.fail(f"{obj.name}+{place:#x}: {data[place]:#x}, expected {expected[place]:#x}")
            self.count("variable that starts as zeros" if obj.kind == "zero" else "variable of the port")
            return
        start, rom = self.sections[obj.section]
        at = rom + obj.n64 - start
        n64 = self.rom[at:at + obj.n64_bytes]
        rest = bytearray(data)      # what is left when every field is taken out: the bytes between them
        for n64_place, pc_place, code in obj.fields:
            width = {"p": 8, "f": 8, "n": 8, "g": 16}.get(code, N64_WIDTH[code])
            self.check_field(obj, f"{obj.name}+{n64_place:#x}", code, n64[n64_place:n64_place + N64_WIDTH[code]],
                             data[pc_place:pc_place + width])
            rest[pc_place:pc_place + width] = bytes(width)
        if any(rest):
            self.fail(f"{obj.name}: a byte between the fields is not 0")
        self.count("variable filled from the ROM")

    def run(self) -> None:
        for obj in self.variables:
            self.check_object(obj)
        if set(self.dump.objects) != {obj.name for obj in self.variables}:
            self.fail("the program fills other variables than the map has")
        for obj in self.functions:      # a function's second name must be the same function
            if obj.name not in self.symbols or self.symbols[obj.name][0] != self.symbols.get(obj.layout, (None,))[0]:
                self.fail(f"{obj.name} is not the function {obj.layout}")
            self.count("name of a function")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--program", required=True)
    parser.add_argument("--map", required=True)
    parser.add_argument("--or-rom")
    parser.add_argument("--fault", choices=["unturned", "moved", "function", "small"])
    args = parser.parse_args()
    rom = read_rom(args.or_rom)
    if rom is None:
        print("check: no ROM (set FM_ROM)")
        return 77
    sections, objects = read_map(args.map)
    command = [args.program, "dump", ""]
    filled = [obj for obj in objects if obj.kind == "table" or obj.kind == "data"]
    if args.fault == "small":
        next(obj for obj in filled if obj.same).pc_bytes += 8
    elif args.fault:
        # The first object whose first field shows the fault: a value that is not the same backwards, or an address that
        # is not 0.
        for obj in filled:
            start, rom_start = sections[obj.section]
            n64, _, code = obj.fields[0]
            at = rom_start + obj.n64 - start + n64
            word = rom[at:at + N64_WIDTH[code]]
            if (code in "248" and word != word[::-1]) if args.fault == "unturned" else \
                    (code == {"moved": "p", "function": "f"}[args.fault] and any(word)):
                command += [args.fault, obj.name]
                break
        else:
            print(f"check: no variable to show the fault {args.fault} in")
            return 2
    environment = dict(os.environ)
    if args.or_rom and "FM_ROM" not in environment and not Path("baserom.z64").is_file():
        environment["FM_ROM"] = args.or_rom
    result = subprocess.run(command, capture_output=True, env=environment)
    sys.stdout.write(result.stderr.decode("utf-8", "replace"))
    if result.returncode != 0:
        print(f"check: {args.program} ended with exit code {result.returncode}")
        return 2
    checker = Checker(rom, sections, objects, read_symbols(args.program), Dump(result.stdout))
    checker.run()
    for what, count in sorted(checker.counts.items()):
        print(f"  {count:7} {what}")
    inside = sorted(set(checker.inside_values))
    if inside:
        print(f"  {len(inside):7} places inside a value that an address leads to: {', '.join(inside[:8])}")
    for text in checker.failures[:20]:
        print(f"FAIL: {text}")
    if checker.failures:
        print(f"FAIL: {len(checker.failures)} differences")
        return 1
    print("ok: every variable is what the ROM and the map say")
    return 0


if __name__ == "__main__":
    sys.exit(main())
