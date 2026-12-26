"""windows_subsystem: which Windows programs open a console window, read from each program file's PE header.

Every program is a console program (subsystem 3): a double-click on final-mutiny.exe opens its console window beside the
game, as in v0.0.1, and what the console shows also goes into logs/final-mutiny.log (src/console_log.h). The developer
programs (final-mutiny-match, viewer, hello) are console programs too.

Usage: check.py [--plant-gui COPY] KIND=PROGRAM ...   (KIND gui or console)
With --plant-gui, the first program is copied to COPY with the subsystem a GUI program has (2), as the linker writes it
for /SUBSYSTEM:WINDOWS, and the copy is checked in its place: the control that a GUI final-mutiny.exe is found.
"""
import os
import struct
import sys

SUBSYSTEMS = {"gui": 2, "console": 3}
PE_POINTER_OFFSET = 0x3C
PE_SIGNATURE = b"PE\0\0"
COFF_HEADER_BYTES = 20
SUBSYSTEM_OFFSET = 68  # in the optional header, the same in PE32 and PE32+
HEADER_BYTES = 4096


def subsystem_offset_of(data):
    pe = struct.unpack_from("<I", data, PE_POINTER_OFFSET)[0]
    if data[pe:pe + 4] != PE_SIGNATURE:
        return None
    optional_header = pe + 4 + COFF_HEADER_BYTES
    return optional_header + SUBSYSTEM_OFFSET


def subsystem_of(path):
    with open(path, "rb") as f:
        data = f.read(HEADER_BYTES)
    offset = subsystem_offset_of(data)
    if offset is None:
        return None
    return struct.unpack_from("<H", data, offset)[0]


def plant_gui(path, copy):
    with open(path, "rb") as f:
        data = bytearray(f.read())
    offset = subsystem_offset_of(data)
    if offset is not None:
        struct.pack_into("<H", data, offset, SUBSYSTEMS["gui"])
    os.makedirs(os.path.dirname(copy), exist_ok=True)
    with open(copy, "wb") as f:
        f.write(data)


def main():
    arguments = sys.argv[1:]
    planted_copy = None
    if len(arguments) >= 2 and arguments[0] == "--plant-gui":
        planted_copy = arguments[1]
        arguments = arguments[2:]
    if not arguments:
        print("usage: check.py [--plant-gui COPY] KIND=PROGRAM ...")
        return 2
    if planted_copy is not None:
        kind, path = arguments[0].split("=", 1)
        plant_gui(path, planted_copy)
        print(f"planted: {planted_copy} is {path} made a GUI program")
        arguments[0] = f"{kind}={planted_copy}"
    failed = False
    for argument in arguments:
        kind, path = argument.split("=", 1)
        wanted = SUBSYSTEMS[kind]
        found = subsystem_of(path)
        ok = found == wanted
        print(f"{'ok' if ok else 'FAIL'}: {path}: subsystem {found}, a {kind} program wants {wanted}")
        failed = failed or not ok
    if failed:
        return 1
    print("PASS: each program has the subsystem it should")
    return 0


if __name__ == "__main__":
    sys.exit(main())
