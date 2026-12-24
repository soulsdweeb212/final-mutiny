#!/usr/bin/env python3
"""Turns the developer boot's save file into Project64's flash save, or back (src/game_saves.c says more).

Usage:
  python3 tools/flash_save.py to-project64 final-mutiny.flash "WWF No Mercy.fla"
  python3 tools/flash_save.py from-project64 "WWF No Mercy.fla" final-mutiny.flash

final-mutiny.flash is the flash chip's 128 KiB in the N64's byte order. Project64 keeps each 32-bit word with its 4
bytes the other way round, and writes its file only up to the last page the game wrote; to-project64 writes it so,
up to the last page that is not erased (0xFF). from-project64 does what the program does itself with such a file: it
turns the words round and fills the rest of the chip with erased bytes. Neither writes over a file that is there.
"""
import os
import sys

FLASH_BYTES = 0x20000
PAGE_BYTES = 0x80
ERASED = 0xFF


def turn_words(data):
    """Each 32-bit word's 4 bytes the other way round: the N64's order to Project64's, or back."""
    turned = bytearray(data)
    for i in range(0, len(turned), 4):
        turned[i:i + 4] = turned[i:i + 4][::-1]
    return bytes(turned)


def main():
    if len(sys.argv) != 4 or sys.argv[1] not in ("to-project64", "from-project64"):
        sys.exit(__doc__)
    command, source, target = sys.argv[1:]
    with open(source, "rb") as f:
        data = f.read()
    if command == "to-project64" and len(data) != FLASH_BYTES:
        sys.exit(f"{source} has {len(data)} bytes, where a save file has {FLASH_BYTES}")
    if command == "from-project64" and (len(data) == 0 or len(data) > FLASH_BYTES or len(data) % PAGE_BYTES != 0):
        sys.exit(f"{source} has {len(data)} bytes, where a Project64 flash save has a multiple of {PAGE_BYTES} up to "
                 f"{FLASH_BYTES}")
    if os.path.exists(target):
        sys.exit(f"{target} is there already: give a new file")
    if command == "to-project64":
        erased_page = bytes([ERASED]) * PAGE_BYTES
        while data and data[-PAGE_BYTES:] == erased_page:
            data = data[:-PAGE_BYTES]
    turned = turn_words(data)
    if command == "from-project64":
        turned += bytes([ERASED]) * (FLASH_BYTES - len(turned))
    with open(target, "wb") as f:
        f.write(turned)
    print(f"{target}: {len(turned)} bytes")


if __name__ == "__main__":
    main()
