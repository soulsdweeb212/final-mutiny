"""Tests tools/game_vars.py on small maps made here: no ROM, no decompilation.

    python3 tests/game_vars/test_tool.py tools/game_vars.py

A right map must give C that defines its objects. Then each wrong map below differs from it in one line, and the tool
must stop with exit code 1, name that line and give the reason. Exit codes: 0 all of it held; 1 not.
"""
from __future__ import annotations

import subprocess
import sys
import tempfile
from pathlib import Path

RIGHT = [
    "# section main.data 80040000 80041000 rom 41000",
    "# section main.bss 80041000 80042000 rom -",
    "# section ovl4.data 80144000 80145000 rom 1AF000",
    "# section ovl4.bss 80145000 80146000 rom -",
    "D_80040000\t80040000\tmain.data\t10\t10\t10\tdata\t4:4:4:0.0.4\t-",
    "D_80040010\t80040010\tmain.data\tc\t18\t10\ttable\t1:c:18:0.0.p,4.8.2,8.10.f\t-",
    "D_80040020\t80040020\tmain.data\t8\t10\t10\tgfx\t1:8:10:0.0.g\tGfx[1]",
    "D_80041000\t80041000\tmain.bss\t4\t4\t4\tzero\t-\t-",
    "rom_80144000\t80144000\tovl4.data\t20\t20\t10\traw\t20:1:1:0.0.1\t-",
    "func_80001000\t80001000\tcode\t0\t0\t0\tfunc\tfunc_80001000\t-",
    "D_80001000\t80001000\tcode\t0\t0\t0\tfunc\tfunc_80001000\t-",
    "D_80000300\t80000300\tother\t4\t4\t4\tport\t-\t-",
]
OUTPUT = {
    "game_vars.c": ["_Alignas(16) unsigned char D_80040010[0x18];",
                    "{ 0x80040000, 0x80041000, 0x41000 }, /* main.data */",
                    '{ "D_80000300", D_80000300, 0x80000300, 0x4, sizeof(D_80000300),'],
    "game_functions.c": ["void func_80001000(void);", "{ 0x80001000, func_80001000 },", "count = 1;"],
    "game_vars_link.txt": ["D_80001000=func_80001000\n"],
}
# (the line to change, its new text, a part of the message)
WRONG = [
    (0, "# section main.data 80040000 80041000", "not a section line"),
    (0, "# main.data is missing", "no comment line gives the place of the section main.data"),
    (4, "D_80040000\t80040000\tmain.data\t10\t10\t10\tdata\t4:4:4:0.0.4", "8 columns, expected 9"),
    (4, "D_80040000\t8004000G\tmain.data\t10\t10\t10\tdata\t4:4:4:0.0.4\t-", "the address is not a hexadecimal number"),
    (4, "D-80040000\t80040000\tmain.data\t10\t10\t10\tdata\t4:4:4:0.0.4\t-", "not a C name"),
    (4, "D_80040000\t80040000\tovl1.data\t10\t10\t10\tdata\t4:4:4:0.0.4\t-", "unknown section"),
    (4, "D_80040000\t80040000\tmain.data\t10\t10\t10\tdatum\t4:4:4:0.0.4\t-", "unknown kind"),
    (4, "D_80040000\t80040000\tmain.data\t10\t10\t10\tdata\t?\t-", "not a part of a layout"),
    (4, "D_80040000\t80040000\tmain.data\t10\t10\t10\tdata\t-\t-", "needs a layout"),
    (4, "D_80040000\t80040000\tmain.data\t10\t10\t10\tdata\t3:4:4:0.0.4\t-", "the layout covers 0xc bytes"),
    (4, "D_80040000\t80040000\tmain.data\t10\t10\t10\tdata\t4:4:4:0.0.3\t-", "not a field of a layout"),
    (4, "D_80040000\t80040000\tmain.data\t10\t10\t10\tdata\t4:4:4:2.0.4\t-", "does not fit in its row"),
    (4, "D_80040000\t80040000\tmain.data\t10\t10\t10\tdata\t4:4:4:0.0.4,2.2.2\t-", "lies over another field"),
    (4, "D_80040000\t80040000\tmain.data\t10\t10\t8\tdata\t4:4:4:0.0.4\t-", "the object needs 0x10"),
    (4, "D_80040000\t80040000\tmain.data\t14\t14\t10\tdata\t5:4:4:0.0.4\t-",
     "D_80040010 (80040010) lies over D_80040000"),
    (5, "D_80040010\t80040010\tmain.data\tc\t18\t10\ttable\t1:c:18:0.0.p,4.8.2,8.c.f\t-", "not at a multiple of 8"),
    (5, "D_80040000\t80040010\tmain.data\tc\t18\t10\ttable\t1:c:18:0.0.p,4.8.2,8.10.f\t-", "is already on line 5"),
    (6, "D_80040020\t80040020\tmain.data\t8\t10\t10\tgfx\t1:8:10:0.0.8\tGfx[1]", "only commands"),
    (7, "D_80041000\t80041000\tmain.bss\t4\t4\t4\tdata\t1:4:4:0.0.4\t-", "which is not in the ROM"),
    (7, "D_80041FFE\t80041FFE\tmain.bss\t4\t4\t4\tzero\t-\t-", "is not inside main.bss"),
    (7, "D_80041000\t80041000\tmain.bss\t4\t8\t8\tzero\t-\t-", "the same size on both machines"),
    (8, "rom_80144000\t80144000\tovl4.data\t20\t20\t10\traw\t10:2:2:0.0.2\t-", "copied byte by byte"),
    (9, "func_80001000\t80001000\tcode\t0\t0\t0\tfunc\t-\t-", "the C function's name"),
    (10, "D_80001000\t80001000\tcode\t0\t0\t0\tfunc\tfunc_80002000\t-", "is the function func_80002000 on line"),
]


def main() -> int:
    tool = sys.argv[1]
    failures = 0
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder) / "game_vars.tsv"

        def run(lines: list[str]) -> subprocess.CompletedProcess:
            path.write_text("\n".join(lines) + "\n", encoding="utf-8")
            return subprocess.run([sys.executable, "-B", tool, str(path), folder], capture_output=True, text=True)

        result = run(RIGHT)
        if result.returncode != 0:
            print(f"FAIL: the right map: exit code {result.returncode}\n{result.stderr}")
            return 1
        for name, wanted in OUTPUT.items():
            text = (Path(folder) / name).read_text(encoding="utf-8")
            for part in wanted:
                if part not in text:
                    print(f"FAIL: {name} lacks: {part}")
                    failures += 1
        for line, text, message in WRONG:
            result = run(RIGHT[:line] + [text] + RIGHT[line + 1:])
            if result.returncode != 1 or message not in result.stderr:
                print(f"FAIL: {text!r}: exit code {result.returncode}, expected 1 and \"{message}\"\n{result.stderr}")
                failures += 1
    if failures:
        return 1
    print(f"ok: a right map, and {len(WRONG)} wrong ones that the tool refused")
    return 0


if __name__ == "__main__":
    sys.exit(main())
