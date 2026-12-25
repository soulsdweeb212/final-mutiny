#!/usr/bin/env python3
"""Writes THIRD-PARTY-NOTICES.txt for a release (docs/CI.md, "Releases"): the licence terms of the program as a whole,
where its source is, and the licence of every library built into the program or carried beside it in the AppImage.

    python3 tools/third_party_notices.py BUILD_DIR APPDIR OUTPUT [--allow-local-changes]    (Linux)
    python  tools/third_party_notices.py BUILD_DIR OUTPUT [--allow-local-changes]           (Windows)

BUILD_DIR is the build folder of the release (build/relwithdebinfo, or build/windows-relwithdebinfo); APPDIR the
AppImage's folder after linuxdeploy has copied the libraries in (tools/make_appimage.sh); OUTPUT the file to write.

The program holds Final Mutiny's own code (MIT, LICENSE) and the game's code, compiled from the No Mercy decompilation,
which is under the GNU General Public License version 3. So the release as a whole is distributed under GPL-3.0's terms:
the file gives that licence's text, from the decompilation's LICENSE, and names the two repositories at the commits
built, which hold the whole source. A tree with changes not in its commit would make that untrue, so it stops the
script, unless --allow-local-changes (a rehearsal) marks the commits as changed.

The libraries' notices are read from the build itself, so they follow the libraries when a version changes:
- the libraries LibUltraShip fetches (into BUILD_DIR/_deps, ImGui into build/_sources), LibUltraShip itself, the fonts
  they embed, and the game pad list;
- on Linux, every shared library in APPDIR/usr/lib, with the copyright file of the Debian package it came from, and the
  headers compiled in from Debian packages (nlohmann-json);
- on Windows, every library vcpkg built for the program (SDL3, GLEW, libzip, zlib, bzip2, nlohmann-json, tinyxml2,
  spdlog and what they need), each with the copyright file vcpkg installs beside it. Everything there is linked into
  the one .exe, the C library too (CMakeLists.txt), so the zip carries no library of its own.
A notice that cannot be found stops the script with an error, so no release goes out without one.

Adapted from Turnbuckle Dive's tools/third_party_notices.py (MIT, Copyright (c) 2026 soulsdweeb212).
"""
import argparse
import glob
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FINAL_MUTINY_URL = "https://github.com/soulsdweeb212/final-mutiny"
DECOMP_URL = "https://github.com/soulsdweeb212/wwf-no-mercy"
# Debian packages whose headers are compiled into the program (no shared library to find them by).
LINUX_HEADERS = ("nlohmann-json3-dev",)


def fail(message):
    sys.exit(f"third_party_notices: {message}")


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read().strip()


def first(pattern):
    """The one file matching pattern, or an error."""
    hits = sorted(glob.glob(pattern))
    if not hits:
        fail(f"no file matches {pattern}")
    return hits[0]


def text_between(path, start_marker, end_marker):
    """The lines of path from the one holding start_marker up to the one holding end_marker, both included."""
    text = read(path)
    start = text.find(start_marker)
    end = text.find(end_marker, start)
    if start < 0 or end < 0:
        fail(f"no licence found in {path}")
    line_start = text.rfind("\n", 0, start) + 1
    line_end = text.find("\n", end)
    return text[line_start:line_end if line_end >= 0 else len(text)]


def stb_licence(path):
    """stb_image.h keeps its licence (MIT, or public domain) at the end of the file."""
    text = read(path)
    start = text.find("This software is available under 2 licenses")
    if start < 0:
        fail(f"no licence found in {path}")
    return text[start:].rstrip("*/ \n")


def cache_value(build, name):
    """A variable of the build's CMakeCache.txt, or "" when it has none."""
    cache = os.path.join(build, "CMakeCache.txt")
    if not os.path.isfile(cache):
        fail(f"{cache} not found: BUILD_DIR must be a configured build folder")
    match = re.search(rf"^{name}:[A-Z]+=(.*)$", read(cache), re.M)
    return match.group(1).strip() if match else ""


def decomp_dir(build):
    """The decompilation the build compiled the game's code from."""
    decomp = cache_value(build, "FM_DECOMP_DIR")
    if not decomp:
        fail(f"{build}/CMakeCache.txt has no FM_DECOMP_DIR")
    return decomp


def fetched_source(build, name):
    """Where FetchContent put a library's source: BUILD_DIR/_deps/NAME-src, or the folder a build gave it instead
    (FETCHCONTENT_SOURCE_DIR_NAME, as the build folders of a worktree do)."""
    given = cache_value(build, "FETCHCONTENT_SOURCE_DIR_" + name.upper())
    return given or os.path.join(build, "_deps", f"{name}-src")


def commit_of(repository, name, allow_local_changes):
    """The commit a repository's folder is at, and whether its tracked files differ from it."""
    head = subprocess.run(["git", "-C", repository, "rev-parse", "HEAD"], capture_output=True, text=True)
    if head.returncode != 0:
        fail(f"{repository} is not a git repository, so the notices cannot say which commit of {name} was built")
    status = subprocess.run(["git", "-C", repository, "status", "--porcelain", "--untracked-files=no"],
                            capture_output=True, text=True, check=True)
    changed = bool(status.stdout.strip())
    if changed and not allow_local_changes:
        fail(f"{repository} has changes that are not in its commit {head.stdout.strip()}, so the notices would name "
             f"source that is not what was built:\n{status.stdout}")
    return head.stdout.strip(), changed


def licence_terms(build, allow_local_changes):
    """The first part of the file: the terms of the whole, where its source is, and the GPL-3.0's text."""
    decomp = decomp_dir(build)
    gpl = os.path.join(decomp, "LICENSE")
    if not os.path.isfile(gpl):
        fail(f"{gpl} not found: the decompilation's licence")
    gpl_text = read(gpl)
    if not gpl_text.startswith("GNU GENERAL PUBLIC LICENSE") or "Version 3, 29 June 2007" not in gpl_text[:200]:
        fail(f"{gpl} is not the GNU General Public License version 3, which this file says the release is under")
    own_commit, own_changed = commit_of(ROOT, "final-mutiny", allow_local_changes)
    decomp_commit, decomp_changed = commit_of(decomp, "the decompilation", allow_local_changes)
    own_note = " (with local changes that are not in that commit)" if own_changed else ""
    decomp_note = " (with local changes that are not in that commit)" if decomp_changed else ""
    rule = "=" * 78
    return [
        "Final Mutiny, a native PC port of No Mercy (Nintendo 64) built on LibUltraShip.",
        "",
        "Final Mutiny's own code is under the MIT licence (below). This program also holds the game's code, compiled",
        "from the No Mercy decompilation, which is under the GNU General Public License version 3 (GPL-3.0). So this",
        "program as a whole is distributed under the terms of the GPL-3.0, whose text follows. You may copy, change",
        "and pass it on under those terms; they come with no warranty.",
        "",
        "The whole source of this program is in two repositories, at the commits it was built from:",
        f"  Final Mutiny:      {FINAL_MUTINY_URL}/tree/{own_commit}{own_note}",
        f"  The decompilation: {DECOMP_URL}/tree/{decomp_commit}{decomp_note}",
        "The libraries it is built with are listed after the two licences, each with its own licence. No game data is",
        "part of this program: it writes the game's archive from the player's own ROM.",
        "",
        rule, "GNU General Public License version 3 (the program as a whole; the decompilation's code)", rule,
        gpl_text,
        "",
        rule, "Final Mutiny (MIT)", rule,
        read(os.path.join(ROOT, "LICENSE")),
    ]


def built_libraries(build):
    """(name, licence text) for the libraries every build has, from the build's own sources."""
    lus = os.path.join(ROOT, "lib", "libultraship")
    imgui = fetched_source(build, "imgui")
    found = [
        ("LibUltraShip", read(os.path.join(lus, "LICENSE"))),
        ("Fast3D, in LibUltraShip (src/fast)", read(os.path.join(lus, "src", "fast", "LICENSE.txt"))),
        ("StrHash64, in LibUltraShip (src/ship/utils/StrHash64.cpp)",
         text_between(os.path.join(lus, "src", "ship", "utils", "StrHash64.cpp"),
                      "Below are the various copyright notices", "jloup@gzip.org")),
        ("Font Awesome 4, in LibUltraShip", read(os.path.join(ROOT, "packaging", "notices", "font-awesome.txt"))),
        ("Dear ImGui", read(os.path.join(imgui, "LICENSE.txt"))),
        ("ProggyClean.ttf, in Dear ImGui",
         text_between(os.path.join(imgui, "imgui_draw.cpp"), "// ProggyClean.ttf", "// MIT license")),
        ("Monocypher", read(first(os.path.join(fetched_source(build, "monocypher"), "LICENCE.md")))),
        ("prism", read(first(os.path.join(fetched_source(build, "prism"), "LICENSE")))),
        ("thread-pool", read(first(os.path.join(fetched_source(build, "threadpool"), "LICENSE.txt")))),
        ("stb_image", stb_licence(first(os.path.join(build, "_deps", "stb", "stb_image.h")))),
        ("SDL_GameControllerDB (gamecontrollerdb.txt)",
         read(os.path.join(ROOT, "lib", "SDL_GameControllerDB", "LICENSE"))),
    ]
    # The Linux build compiles SDL3 from its release (cmake/libultraship.cmake); on Windows it is one of vcpkg's.
    if sys.platform != "win32":
        found.append(("SDL3", read(first(os.path.join(fetched_source(build, "sdl3"), "LICENSE.txt")))))
    # prism fetches the GSL only when it is built under WSL (its CMakeLists.txt looks for
    # /mnt/c/WINDOWS/system32/wsl.exe), so a build on a CI runner or on Windows has none. A build that fetched it names
    # its build folder in the cache.
    if cache_value(build, "GSL_BINARY_DIR"):
        found.append(("Guidelines Support Library (GSL)",
                      read(first(os.path.join(fetched_source(build, "gsl"), "LICENSE")))))
    return found


def debian_package(path):
    """The Debian package that installed a file (merged /usr: the database may name either path)."""
    candidates = [path]
    candidates.append(path[4:] if path.startswith("/usr/") else "/usr" + path)
    for candidate in candidates:
        result = subprocess.run(["dpkg", "-S", candidate], capture_output=True, text=True)
        if result.returncode == 0:
            return result.stdout.split(":")[0].strip()
    fail(f"no Debian package owns {path}")


def system_paths(program):
    """{library file name: its path on this system} for every shared library the program loads (ldd)."""
    out = subprocess.run(["ldd", program], capture_output=True, text=True, check=True).stdout
    paths = {}
    for line in out.splitlines():
        match = re.match(r"\s*(\S+) => (/\S+)", line)
        if match:
            paths[match.group(1)] = match.group(2)
    return paths


def carried_libraries(build, appdir):
    """(name, licence text) for each shared library the AppImage carries, and for the compiled-in headers. A library
    is found by its file name among those the built program loads from the system (the AppImage's copy loads the
    carried ones), and its notice is its Debian package's copyright file, with the text of every common licence that
    file names but does not quote."""
    program = os.path.join(build, "final-mutiny")
    if not os.path.isdir(os.path.join(appdir, "usr", "bin")):
        fail(f"{appdir}/usr/bin not found: APPDIR must be the AppImage's folder")
    library_dir = os.path.join(appdir, "usr", "lib")
    carried = []
    if os.path.isdir(library_dir):
        carried = sorted(name for name in os.listdir(library_dir) if os.path.isfile(os.path.join(library_dir, name)))
    if not carried:
        fail(f"{library_dir} holds no libraries: run linuxdeploy on APPDIR first")
    loaded = system_paths(program)
    packages = []
    for name in carried:
        if name not in loaded:
            fail(f"{library_dir}/{name} is not among the libraries {program} loads (ldd), so its package is unknown")
        packages.append((name, debian_package(os.path.realpath(loaded[name]))))
    packages += [(header_package, header_package) for header_package in LINUX_HEADERS]
    found = []
    named_licences = set()
    for name, package in packages:
        text = read(first(f"/usr/share/doc/{package}/copyright"))
        found.append((f"{name} (Debian package {package})", text))
        named_licences.update(re.findall(r"/usr/share/common-licenses/([A-Za-z0-9.+-]+[A-Za-z0-9+])", text))
    for licence in sorted(named_licences):
        path = f"/usr/share/common-licenses/{licence}"
        if not os.path.isfile(path):
            fail(f"{path}, which a Debian copyright file above names, not found")
        found.append((f"The {licence} licence named above", read(path)))
    return found


def vcpkg_root(build):
    """The vcpkg the build installed its libraries with: the folder of the build's vcpkg toolchain file
    (VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake), or build/_vcpkg, where the Windows presets put it."""
    toolchain = cache_value(build, "CMAKE_TOOLCHAIN_FILE")
    if toolchain.endswith("scripts/buildsystems/vcpkg.cmake"):
        return os.path.dirname(os.path.dirname(os.path.dirname(toolchain)))
    return os.path.join(ROOT, "build", "_vcpkg")


def vcpkg_libraries(build):
    """(name, licence text) for each library vcpkg installed for the build: every port in its list of installed ports
    (installed/vcpkg/info), with the copyright file vcpkg puts in installed/TRIPLET/share/PORT. Its helper ports
    (vcpkg-cmake and the like) only help to build the others, and are not built into the program."""
    installed = os.path.join(vcpkg_root(build), "installed")
    info = os.path.join(installed, "vcpkg", "info")
    if not os.path.isdir(info):
        fail(f"{info} not found: the build's libraries were not installed by vcpkg there")
    found = []
    for entry in sorted(os.listdir(info)):
        # PORT_VERSION_TRIPLET.list
        match = re.match(r"^(.+?)_([^_]+)_([^_]+)\.list$", entry)
        if not match:
            continue
        port, version, triplet = match.groups()
        if port.startswith("vcpkg-"):
            continue
        copyright_file = os.path.join(installed, triplet, "share", port, "copyright")
        if not os.path.isfile(copyright_file):
            fail(f"{copyright_file} not found: vcpkg installed {port} {version} without its licence")
        found.append((f"{port} {version} (vcpkg, {triplet})", read(copyright_file)))
    if not found:
        fail(f"{info} lists no library")
    return found


def main():
    windows = sys.platform == "win32"
    if not windows and not sys.platform.startswith("linux"):
        fail("releases are made on Linux and on Windows only")
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("build", metavar="BUILD_DIR")
    if not windows:
        parser.add_argument("appdir", metavar="APPDIR")
    parser.add_argument("output", metavar="OUTPUT")
    parser.add_argument("--allow-local-changes", action="store_true",
                        help="for a rehearsal: name the commits even when a repository has changes not in them")
    args = parser.parse_args()
    parts = licence_terms(args.build, args.allow_local_changes)
    if windows:
        found = built_libraries(args.build) + vcpkg_libraries(args.build)
    else:
        found = built_libraries(args.build) + carried_libraries(args.build, args.appdir)
    for name, text in found:
        parts += ["", "=" * 78, name, "=" * 78, text]
    with open(args.output, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(parts) + "\n")
    print(f"third_party_notices: the GPL-3.0 terms and {len(found)} notices written to {args.output}")


main()
