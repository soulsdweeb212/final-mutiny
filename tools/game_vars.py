"""Writes the C that defines the game's variables for the PC, from the decompilation's port/game_vars.tsv
(src/game_vars.h). CMake runs it when it configures; it needs only Python 3.

    python3 tools/game_vars.py MAP OUT_DIR

MAP is the decompilation's port/game_vars.tsv, which its tools/port_data.py writes: one line per variable, with its N64
address, its section of the N64's memory, its size on both machines and how its bytes are turned. This tool writes:

- OUT_DIR/game_vars.c: one C variable per object, and the map of them that src/game_vars_fill.c works by. An object is
  defined as bytes, aligned for every type the game files use for it. It is never a part of another variable: GCC and
  Clang take two names for two objects, and would go on using an old value after a write through the other name.
- OUT_DIR/game_functions.c: the functions whose addresses the game's tables hold, each with its N64 address. It names
  game functions, so only a program that links every game file can link it.
- OUT_DIR/game_vars_link.txt: one line NAME=FUNCTION for each function that some game files call under another name. C
  cannot give a function of another file a second name, so the linker does (cmake/match.cmake).

None of them holds a value of the game. A file whose text would stay the same is not written again, so that nothing is
compiled again for it.

A map may describe one memory configuration (port/game_vars.tsv: the main program and overlay 4, the match) or several
(port/game_vars_boot.tsv, the developer boot: the main program with overlays 1 and 2, with overlays 1 and 3, with
overlays 1 and 5, or with overlay 4). On the N64 overlays 2, 3, 4 and 5 are loaded at the same addresses, so their
objects may share N64 addresses; the objects of one configuration (CONFIGURATIONS below) never do. The section
overlays.bss holds D_801594D8, a variable of the second slot that the main program reads too: it lies inside the own
memory of overlays 2, 3 and 5, so it is checked beside overlay 4 and overlay 1 only. A name with an overlay's mark,
such as D_80150640_ovl2, is a C name like any other: the file that uses it says which overlay it means.

It stops with the line's number and the reason at the first line it does not understand. It also checks what the filler
relies on: that no two objects of one configuration share memory on the N64, that an object's parts add up to its
sizes, and that each field lies inside its row without touching another.

Exit codes: 0 written; 1 the map is wrong; 2 wrong arguments or a file that cannot be read or written.

Adapted in part from Turnbuckle Dive's tools/game_vars.py (MIT, Copyright (c) 2026 soulsdweeb212).
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

# The sections in the order of GameVarSectionId (src/game_vars.h). "other" has no line of its own in the map.
SECTIONS = ["main.data", "main.bss", "ovl1.data", "ovl1.bss", "ovl2.data", "ovl2.bss", "ovl3.data", "ovl3.bss",
            "ovl5.data", "ovl5.bss", "ovl4.data", "ovl4.bss", "overlays.bss", "other"]
# Their names in C, for the generated map.
SECTION_IDS = ["GAME_VARS_MAIN_DATA", "GAME_VARS_MAIN_BSS", "GAME_VARS_OVL1_DATA", "GAME_VARS_OVL1_BSS",
               "GAME_VARS_OVL2_DATA", "GAME_VARS_OVL2_BSS", "GAME_VARS_OVL3_DATA", "GAME_VARS_OVL3_BSS",
               "GAME_VARS_OVL5_DATA", "GAME_VARS_OVL5_BSS", "GAME_VARS_OVL4_DATA", "GAME_VARS_OVL4_BSS",
               "GAME_VARS_OVERLAYS_BSS", "GAME_VARS_OTHER"]
# The sections every map has: those of the match.
REQUIRED_SECTIONS = ["main.data", "main.bss", "ovl4.data", "ovl4.bss"]
# The memory configurations: sections that are in the N64's memory at the same time. Within one, no two objects may
# share an address. Overlay 1 and overlay 2, 3 or 5 are loaded side by side (slots 1 and 2); overlay 4 fills both
# slots. The variable of overlays.bss lies in the second slot: beside overlay 4 it is overlay 4's memory, and beside
# overlay 1 alone (after a match, before overlay 2 is loaded again) nothing else is there; beside overlay 2, 3 or 5 it
# lies inside that overlay's own objects (overlay 2's picture cache, overlay 3's menu screens D_80158360_ovl3, overlay
# 5's D_80150810_ovl5), which are what the N64 has there (src/overlay.c).
MAIN = ["main.data", "main.bss", "other"]
CONFIGURATIONS = {
    "the main program with overlays 1 and 2": MAIN + ["ovl1.data", "ovl1.bss", "ovl2.data", "ovl2.bss"],
    "the main program with overlays 1 and 3": MAIN + ["ovl1.data", "ovl1.bss", "ovl3.data", "ovl3.bss"],
    "the main program with overlays 1 and 5": MAIN + ["ovl1.data", "ovl1.bss", "ovl5.data", "ovl5.bss"],
    "the main program with overlay 1 alone": MAIN + ["ovl1.data", "ovl1.bss", "overlays.bss"],
    "the main program with overlay 4": MAIN + ["ovl4.data", "ovl4.bss", "overlays.bss"],
}
# What to do with an object: the kind of game_vars.tsv -> GameVarKind.
KINDS = {"zero": "GAME_VAR_ZERO", "data": "GAME_VAR_FILL", "raw": "GAME_VAR_FILL", "table": "GAME_VAR_FILL",
         "gfx": "GAME_VAR_FILL", "port": "GAME_VAR_PORT"}
# The field codes: the bytes a field takes in the ROM and on the PC, and the alignment it needs on the PC.
CODES = {"1": (1, 1, 1), "2": (2, 2, 2), "4": (4, 4, 4), "8": (8, 8, 8), "p": (4, 8, 8), "f": (4, 8, 8),
         "h": (4, 4, 4), "n": (4, 8, 8), "g": (8, 16, 8)}
C_NAME = re.compile(r"[A-Za-z_][A-Za-z0-9_]*\Z")
HEX = re.compile(r"[0-9A-Fa-f]+\Z")


class MapError(Exception):
    """A line of the map that is wrong or that this tool does not understand."""


def number(text: str, what: str) -> int:
    if not HEX.match(text):
        raise MapError(f"{what} is not a hexadecimal number: {text!r}")
    return int(text, 16)


class Var:
    def __init__(self, cells: list[str], line: int):
        if len(cells) != 9:
            raise MapError(f"{len(cells)} columns, expected 9")
        self.name, address, self.section, n64_bytes, pc_bytes, align, self.kind, self.layout, self.pc_type = cells
        self.line = line
        if not C_NAME.match(self.name):
            raise MapError(f"not a C name: {self.name!r}")
        self.address = number(address, "the address")
        self.n64_bytes = number(n64_bytes, "n64_bytes")
        self.pc_bytes = number(pc_bytes, "pc_bytes")
        self.align = number(align, "align")
        self.parts: list[tuple[int, int, int, tuple[tuple[int, int, str], ...]]] = []


def parse_layout(var: Var) -> None:
    """Reads the layout column into var.parts: (count, n64_row, pc_row, ((n64, pc, code), ...)) for each part."""
    if var.layout == "-":
        if var.kind not in ("zero", "port"):
            raise MapError(f"an object of kind {var.kind} needs a layout")
        if var.n64_bytes != var.pc_bytes:
            raise MapError("an object without a layout has the same size on both machines")
        return
    n64_total = pc_total = 0
    for text in var.layout.split(";"):
        cells = text.split(":")
        if len(cells) != 4:
            raise MapError(f"not a part of a layout (count:n64_row:pc_row:fields): {text!r}")
        count, n64_row, pc_row = (number(cell, "a number of the layout") for cell in cells[:3])
        if count == 0 or n64_row == 0 or pc_row == 0:
            raise MapError(f"an empty part in the layout: {text!r}")
        fields = []
        n64_used = bytearray(n64_row)
        pc_used = bytearray(pc_row)
        for field in cells[3].split(",") if cells[3] else []:
            place = field.split(".")
            if len(place) != 3 or place[2] not in CODES:
                raise MapError(f"not a field of a layout (n64.pc.code): {field!r}")
            n64, pc = number(place[0], "a field's place"), number(place[1], "a field's place")
            n64_width, pc_width, align = CODES[place[2]]
            if n64 + n64_width > n64_row or pc + pc_width > pc_row:
                raise MapError(f"field {field} does not fit in its row")
            if any(n64_used[n64:n64 + n64_width]) or any(pc_used[pc:pc + pc_width]):
                raise MapError(f"field {field} lies over another field")
            if place[2] in "pfnhg" and ((pc_total + pc) % align or (count > 1 and pc_row % align)):
                raise MapError(f"field {field} is not at a multiple of {align} bytes on the PC")
            n64_used[n64:n64 + n64_width] = b"\1" * n64_width
            pc_used[pc:pc + pc_width] = b"\1" * pc_width
            fields.append((n64, pc, place[2]))
        if var.kind == "raw" and any(code != "1" for _, _, code in fields):
            raise MapError("a raw object is copied byte by byte, so its fields have code 1")
        if var.kind == "gfx" and any(code != "g" for _, _, code in fields):
            raise MapError("a display list holds only commands, code g")
        var.parts.append((count, n64_row, pc_row, tuple(fields)))
        n64_total += count * n64_row
        pc_total += count * pc_row
    if (n64_total, pc_total) != (var.n64_bytes, var.pc_bytes):
        raise MapError(f"the layout covers {n64_total:#x} bytes on the N64 and {pc_total:#x} on the PC, the object has "
                       f"{var.n64_bytes:#x} and {var.pc_bytes:#x}")


def check_var(var: Var, sections: dict[str, tuple[int, int, int | None]]) -> None:
    """Checks an object's columns on their own."""
    if var.section not in SECTIONS:
        raise MapError(f"unknown section {var.section!r}")
    if var.kind not in KINDS:
        raise MapError(f"unknown kind {var.kind!r}")
    if var.section != "other":
        if var.section not in sections:
            raise MapError(f"no comment line gives the place of the section {var.section}")
        start, end, rom = sections[var.section]
        if var.address < start or var.address + var.n64_bytes > end:
            raise MapError(f"{var.address:08X} to {var.address + var.n64_bytes:08X} is not inside {var.section}, "
                           f"{start:08X} to {end:08X}")
        if KINDS[var.kind] == "GAME_VAR_FILL" and rom is None:
            raise MapError(f"an object of kind {var.kind} in {var.section}, which is not in the ROM")
    elif KINDS[var.kind] == "GAME_VAR_FILL":
        raise MapError(f"an object of kind {var.kind} in the section other, which is not in the ROM")
    if var.n64_bytes == 0 or var.pc_bytes == 0:
        raise MapError("an object without bytes")
    parse_layout(var)
    if var.align not in (1, 2, 4, 8, 16):
        raise MapError(f"align is {var.align:#x}, expected 1, 2, 4, 8 or 10")
    needed = 16 if var.pc_bytes >= 16 else 1
    for _, _, _, fields in var.parts:
        for _, _, code in fields:
            needed = max(needed, CODES[code][2] if code in "pfnhg" else 1)
    if var.align < needed:
        raise MapError(f"align is {var.align:#x}, but the object needs {needed:#x}")


def read_map(path: Path) -> tuple[dict[str, tuple[int, int, int | None]], list[Var], list[Var]]:
    """The sections, the objects and the functions of the map, the last two sorted by address."""
    sections: dict[str, tuple[int, int, int | None]] = {}
    objects: list[Var] = []
    functions: list[Var] = []
    names: dict[str, int] = {}
    for line, text in enumerate(path.read_text(encoding="utf-8").split("\n"), start=1):
        try:
            if not text:
                continue
            if text.startswith("#"):
                words = text[1:].split()
                if words[:1] == ["section"]:
                    if len(words) != 6 or words[1] not in SECTIONS or words[4] != "rom" or words[1] in sections:
                        raise MapError("not a section line (# section NAME START END rom OFFSET)")
                    rom = None if words[5] == "-" else number(words[5], "the ROM offset")
                    sections[words[1]] = (number(words[2], "the start"), number(words[3], "the end"), rom)
                continue
            var = Var(text.split("\t"), line)
            if var.name in names:
                raise MapError(f"{var.name} is already on line {names[var.name]}")
            names[var.name] = line
            if var.kind == "func":
                if var.section != "code" or not C_NAME.match(var.layout):
                    raise MapError("a function has the section code and, as its layout, the C function's name")
                functions.append(var)
            else:
                check_var(var, sections)
                objects.append(var)
        except MapError as error:
            raise MapError(f"{path}:{line}: {error}") from None
    if not objects:
        raise MapError(f"{path}: no object in it")
    for configuration, names in CONFIGURATIONS.items():
        check_overlaps(path, [var for var in objects if in_configuration(var, names)], configuration)
    # The filler finds an object by its section and then by its address (src/game_vars.h), so they are sorted so.
    objects.sort(key=lambda var: (SECTIONS.index(var.section), var.address))
    functions.sort(key=lambda var: (var.address, var.name))
    for before, var in zip(functions, functions[1:]):
        if before.address == var.address and before.layout != var.layout:
            raise MapError(f"{path}:{var.line}: {var.address:08X} is the function {before.layout} on line "
                           f"{before.line} and {var.layout} here")
    for name in REQUIRED_SECTIONS:
        if name not in sections:
            raise MapError(f"{path}: no comment line gives the place of the section {name}")
    return sections, objects, functions


OVERLAY_MARK = re.compile(r".*_ovl([1-5])\Z")


def in_configuration(var: Var, sections: list[str]) -> bool:
    """Whether the object is in the N64's memory in a configuration of these sections. An object of the section other
    that carries an overlay's mark is the port's own variable for that overlay's code (D_8016B920_ovl3: four numbers that
    overlay 3 reads past its own memory), so it counts only where that overlay is loaded."""
    if var.section not in sections:
        return False
    mark = OVERLAY_MARK.match(var.name)
    if var.section == "other" and mark is not None:
        return f"ovl{mark.group(1)}.data" in sections
    return True


def check_overlaps(path: Path, objects: list[Var], configuration: str) -> None:
    """Stops if two of these objects, which are in the N64's memory at the same time, share an address."""
    objects = sorted(objects, key=lambda var: var.address)
    for before, var in zip(objects, objects[1:]):
        if before.address + before.n64_bytes > var.address:
            raise MapError(f"{path}:{var.line}: {var.name} ({var.address:08X}) lies over {before.name} "
                           f"({before.address:08X} to {before.address + before.n64_bytes:08X}) in {configuration}")


HEAD = ("/* Written by tools/game_vars.py from the decompilation's port/game_vars.tsv when CMake configures. "
        "Do not edit. */\n")


def vars_c(sections: dict[str, tuple[int, int, int | None]], objects: list[Var]) -> str:
    """game_vars.c: the objects, then the map (src/game_vars.h). Equal rows of fields are written once. An object's size
    in the map is the compiler's own sizeof, so the filler compares the layout with the memory that is really there."""
    fields: list[str] = []
    first_field: dict[tuple, int] = {}
    parts: list[str] = []
    rows: list[str] = []
    out = [HEAD, "/* One variable per object of the game: bytes, filled by src/game_vars_fill.c. */\n",
           '#include "game_vars.h"\n\n']
    for var in objects:
        out.append(f"_Alignas({var.align}) unsigned char {var.name}[{var.pc_bytes:#x}];\n")
    first_var: dict[str, int] = {}
    var_count: dict[str, int] = {}
    for var in objects:
        first_var.setdefault(var.section, len(rows))
        var_count[var.section] = var_count.get(var.section, 0) + 1
        first_part = len(parts)
        for count, n64_row, pc_row, row in var.parts:
            if row not in first_field:
                first_field[row] = len(fields)
                fields.extend(f"    {{ {n64:#x}, {pc:#x}, '{code}' }},\n" for n64, pc, code in row)
            parts.append(f"    {{ {count:#x}, {n64_row:#x}, {pc_row:#x}, {first_field[row]}, {len(row)} }},\n")
        rows.append(f'    {{ "{var.name}", {var.name}, {var.address:#010x}, {var.n64_bytes:#x}, sizeof({var.name}), '
                    f"{first_part}, {len(var.parts)}, {SECTION_IDS[SECTIONS.index(var.section)]}, "
                    f"{KINDS[var.kind]} }},\n")
    out.append("\nstatic const GameVarField kFields[] = {\n")
    out += fields or ["    { 0, 0, '1' },\n"]
    out.append("};\n\nstatic const GameVarPart kParts[] = {\n")
    out += parts or ["    { 0, 0, 0, 0, 0 },\n"]
    out.append("};\n\nstatic const GameVar kVars[] = {\n")
    out += rows
    out.append("};\n\n/* Each section: where it lies on the N64, where it starts in the ROM, and its objects in kVars. "
               "A section that\n * this map does not have is empty: it starts and ends at 0. */\n"
               "static const GameVarSection kSections[GAME_VARS_SECTIONS] = {\n")
    for name in SECTIONS:
        # "other" has no line: it is the rest of the N64's memory.
        start, end, rom = sections.get(name, (0, 0xFFFFFFFF if name == "other" else 0, None))
        place = "GAME_VARS_NO_ROM" if rom is None else f"{rom:#x}"
        first = first_var.get(name, 0)
        count = var_count.get(name, 0)
        out.append(f"    {{ {start:#010x}, {end:#010x}, {place}, {first}, {count} }}, /* {name} */\n")
    out.append("};\n\nconst GameVarMap game_var_map = {\n"
               f"    kSections, kVars, {len(rows)}, kParts, {len(parts)}, kFields, {len(fields)},\n}};\n")
    return "".join(out)


def functions_c(functions: list[Var]) -> str:
    """game_functions.c: each address once. The types do not matter here: the game calls through its own."""
    entries = {var.address: var.layout for var in functions}
    out = [HEAD, '#include "game_vars.h"\n\n']
    out += [f"void {name}(void);\n" for name in sorted(set(entries.values()))]
    out.append("\nconst GameVarFunction game_var_functions[] = {\n")
    out += [f"    {{ {address:#010x}, {name} }},\n" for address, name in sorted(entries.items())]
    if not entries:
        out.append("    { 0, 0 },\n")
    out.append(f"}};\nconst uint32_t game_var_function_count = {len(entries)};\n")
    return "".join(out)


def link_txt(functions: list[Var]) -> str:
    return "".join(f"{var.name}={var.layout}\n" for var in functions if var.name != var.layout)


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: python3 tools/game_vars.py MAP OUT_DIR", file=sys.stderr)
        return 2
    out_dir = Path(sys.argv[2])
    try:
        sections, objects, functions = read_map(Path(sys.argv[1]))
        for name, text in (("game_vars.c", vars_c(sections, objects)), ("game_functions.c", functions_c(functions)),
                           ("game_vars_link.txt", link_txt(functions))):
            path = out_dir / name
            if not path.exists() or path.read_text(encoding="utf-8") != text:
                path.write_text(text, encoding="utf-8")
    except MapError as error:
        print(f"game_vars.py: {error}", file=sys.stderr)
        return 1
    except (OSError, UnicodeError) as error:
        print(f"game_vars.py: {error}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
