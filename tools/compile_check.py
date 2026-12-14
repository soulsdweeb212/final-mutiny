"""Checks that both gcc and clang accept every game file of the match, with the settings of this build.

    python3 tools/compile_check.py COMPILE_COMMANDS LIST DECOMP [--jobs N]

COMPILE_COMMANDS is the compile_commands.json that CMake writes into the build folder; LIST names the game files, one
path inside DECOMP (the decompilation's folder) per line. Each file is compiled once with gcc and once with clang, as
the build does it but without writing an object file. The build's target match_compile_check runs this.

Exit codes: 0 no error and no warning; 1 a compiler said something; 2 wrong arguments, or a compiler, a
list or a file's command is missing.
"""
from __future__ import annotations

import argparse
import json
import os
import shlex
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

COMPILERS = ("gcc", "clang")
# What cmake/match.cmake switches off for one compiler only. The commands of a build with the other one lack it.
ONLY_FOR = {"clang": ["-Wno-deprecated-non-prototype"]}


def check_command(words: list[str], compiler: str) -> list[str]:
    """The build's command with another compiler and without its output files."""
    out = [compiler, "-fsyntax-only", *ONLY_FOR.get(compiler, [])]
    skip = False
    for word in words[1:]:
        if skip:
            skip = False
        elif word in ("-o", "-MF", "-MT", "-MQ"):
            skip = True
        elif word not in ("-c", "-MD", "-MMD"):
            out.append(word)
    return out


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("commands")
    parser.add_argument("list")
    parser.add_argument("decomp")
    parser.add_argument("--jobs", type=int, default=2)
    args = parser.parse_args()
    missing = [name for name in COMPILERS if shutil.which(name) is None]
    if missing:
        print(f"compile_check: not installed: {', '.join(missing)}", file=sys.stderr)
        return 2
    try:
        with open(args.commands, encoding="utf-8") as file:
            entries = {os.path.normpath(entry["file"]): entry for entry in json.load(file)
                       if "fm_match_game" in entry.get("output", entry.get("command", ""))}
        with open(args.list, encoding="utf-8") as file:
            paths = [os.path.normpath(os.path.join(args.decomp, line)) for line in file.read().split("\n") if line]
        tasks = [(path, entries[path], compiler) for path in paths for compiler in COMPILERS]
    except (OSError, ValueError) as error:
        print(f"compile_check: {error}", file=sys.stderr)
        return 2
    except KeyError as error:
        print(f"compile_check: no command for {error} in {args.commands}", file=sys.stderr)
        return 2
    if not tasks:
        print(f"compile_check: {args.list} names no file", file=sys.stderr)
        return 2

    def run(task: tuple[str, dict, str]) -> str:
        path, entry, compiler = task
        words = entry["arguments"] if "arguments" in entry else shlex.split(entry["command"])
        result = subprocess.run(check_command(words, compiler), cwd=entry["directory"], capture_output=True, text=True)
        if result.returncode != 0 or result.stderr:
            return f"{compiler} {path} (exit status {result.returncode}):\n{result.stderr}"
        return ""

    with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        reports = [report for report in pool.map(run, tasks) if report]
    for report in reports:
        print(report)
    print(f"compile_check: {len(paths)} files with {' and '.join(COMPILERS)}: {len(reports)} with errors or warnings")
    return 1 if reports else 0


if __name__ == "__main__":
    sys.exit(main())
