// The player's launch: the game's archive, written once from the player's ROM (src/first_launch.h says what it does).
// Adapted from Turnbuckle Dive's src/first_launch.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
extern "C" {
#include "rom.h"
}
#include "archive.h"
#include "first_launch.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include <SDL3/SDL.h>

#include "ship/core/Context.h"

namespace fs = std::filesystem;

namespace {

// The supported ROM's size, 32 MiB; a file of any other size is never it, so the search reads no other file.
constexpr std::uintmax_t kRomSize = 0x2000000;

std::string sShown; // the file first_launch_open shows the player (its *shown)
bool sBoxes;        // first_launch_boxes: messages are also shown in a message box

void Tell(const std::string& text, SDL_MessageBoxFlags kind) {
    std::fflush(stdout);
    std::fprintf(stderr, "%s\n", text.c_str());
    // SDL's message box needs no window of the program's own, and works before LibUltraShip has started.
    if (sBoxes) {
        SDL_ShowSimpleMessageBox(kind, "Final Mutiny", text.c_str(), nullptr);
    }
}

bool HasRomName(const fs::path& path) {
    std::string extension = path.extension().string();

    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == ".z64" || extension == ".n64" || extension == ".v64";
}

// The files in folder that may be the ROM: named as a ROM and of its size, in name order, so that the same one is
// chosen each time.
std::vector<fs::path> RomsIn(const fs::path& folder) {
    std::vector<fs::path> found;
    std::error_code ec;

    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code fileEc;
        const bool isFile = it->is_regular_file(fileEc);
        const std::uintmax_t size = isFile ? it->file_size(fileEc) : 0;

        if (isFile && !fileEc && size == kRomSize && HasRomName(it->path())) {
            found.push_back(it->path());
        }
    }
    std::sort(found.begin(), found.end());
    return found;
}

bool SameFile(const fs::path& a, const fs::path& b) {
    std::error_code ec;
    const bool same = fs::equivalent(a, b, ec);

    return same && !ec;
}

bool Listed(const std::vector<fs::path>& list, const fs::path& path) {
    return std::any_of(list.begin(), list.end(), [&](const fs::path& known) { return SameFile(known, path); });
}

// Where the player's ROM may be, in the order they are tried: the port's folder, the program's folder and the current
// folder, each once, then the decompilation's baserom.z64 (rom_find, without a ROM given or $FM_ROM).
std::vector<fs::path> RomCandidates(const fs::path& appFolder) {
    std::vector<fs::path> folders = { appFolder };
    std::error_code ec;
    const fs::path programFolder = Ship::Context::GetAppBundlePath();
    const fs::path currentFolder = fs::current_path(ec);

    for (const fs::path& more : { programFolder, currentFolder }) {
        if (!more.empty() && !Listed(folders, more)) {
            folders.push_back(more);
        }
    }
    std::vector<fs::path> candidates;
    for (const fs::path& folder : folders) {
        for (const fs::path& file : RomsIn(folder)) {
            candidates.push_back(file);
        }
    }
    if (std::getenv("FM_NO_DECOMP_ROM") == nullptr) {
        const fs::path fallback = rom_find(nullptr);
        const bool isFile = fs::is_regular_file(fallback, ec);

        if (isFile && !Listed(candidates, fallback)) {
            candidates.push_back(fallback);
        }
    }
    return candidates;
}

// Opens the archive into rom in place of the ROM it holds. Returns false, with the reason in why, and rom unchanged
// when the archive cannot be used.
bool UseArchive(Rom* rom, const std::string& archive, char* why, size_t whySize) {
    Rom image;

    std::memset(&image, 0, sizeof(image));
    if (archive_open(archive.c_str(), &image, why, whySize) != 0) {
        return false;
    }
    rom_free(rom);
    *rom = image;
    sShown = archive;
    return true;
}

// Writes the archive from rom, the supported ROM read from romPath, and opens it into rom in place of the ROM. When the
// archive cannot be written or opened, rom stays the ROM, which the game then runs from this time.
void WriteAndOpen(Rom* rom, const std::string& romPath, const std::string& archive) {
    char why[512];
    std::error_code ec;

    std::printf("Writing the game's archive %s from the ROM %s; the port starts from the archive from now on\n",
                archive.c_str(), romPath.c_str());
    std::fflush(stdout);
    fs::create_directories(fs::path(archive).parent_path(), ec);
    const bool written = archive_write(rom, archive.c_str(), why, sizeof(why)) == 0;
    if (written && UseArchive(rom, archive, why, sizeof(why))) {
        return;
    }
    const char* failure = written ? " was written, but cannot be opened: " : " could not be written: ";
    const std::string text = std::string("The game's archive ") + archive + failure + why +
                             "\nThe game runs from the ROM this time.";
    Tell(text, SDL_MESSAGEBOX_WARNING);
    sShown = romPath;
}

// Says that the archive in the folder cannot be used, when there is one.
void SayArchiveUnusable(const std::string& archive, const char* why) {
    std::error_code ec;

    if (fs::exists(archive, ec)) {
        std::printf("The game's archive cannot be used (%s); it is written again from the ROM\n", why);
    }
}

} // namespace

extern "C" RomStatus first_launch_open(const char* rom_arg, Rom* rom, const char** shown) {
    const fs::path appFolder = Ship::Context::GetAppDirectoryPath();
    const std::string archive = (appFolder / FM_ARCHIVE_NAME).string();
    const char* romVariable = std::getenv("FM_ROM");
    const bool romGiven = rom_arg != nullptr || (romVariable != nullptr && romVariable[0] != '\0');
    char why[512];

    *shown = nullptr;
    // 1. A ROM given: that one, and the archive written from it unless the folder has one that can be used.
    if (romGiven) {
        sShown = rom_find(rom_arg);
        *shown = sShown.c_str();
        const RomStatus status = rom_load(sShown.c_str(), rom);
        if (status != ROM_OK) {
            return status;
        }
        const std::string romPath = sShown;
        if (!UseArchive(rom, archive, why, sizeof(why))) {
            SayArchiveUnusable(archive, why);
            WriteAndOpen(rom, romPath, archive);
        }
        *shown = sShown.c_str();
        return ROM_OK;
    }

    // 2. No ROM given: the archive, when it can be used.
    std::memset(rom, 0, sizeof(*rom));
    if (UseArchive(rom, archive, why, sizeof(why))) {
        *shown = sShown.c_str();
        return ROM_OK;
    }
    SayArchiveUnusable(archive, why);

    // Else the ROM, where the player may have put it.
    std::vector<std::string> rejected;
    for (const fs::path& file : RomCandidates(appFolder)) {
        const std::string path = file.string();
        const RomStatus status = rom_load(path.c_str(), rom);

        if (status == ROM_OK) {
            WriteAndOpen(rom, path, archive);
            *shown = sShown.c_str();
            return ROM_OK;
        }
        if (status == ROM_WRONG_HASH) {
            rejected.push_back(path + ": not the supported ROM (SHA-1 " + rom->sha1 + ")");
            rom_free(rom);
        } else {
            rejected.push_back(path + ": " + rom_status_text(status));
        }
    }

    std::string text = "No ROM found. Final Mutiny needs your ROM once, to write the game's archive " + archive +
                       "; after that it starts from the archive.\n"
                       "Put the ROM (a .z64, .n64 or .v64 file of 32 MiB, under any name) in " + appFolder.string() +
                       " and start again, or pass its path as the first argument. The supported ROM's SHA-1 is " +
                       FM_ROM_SHA1 + ".";
    for (const std::string& line : rejected) {
        text += "\nLooked at " + line;
    }
    Tell(text, SDL_MESSAGEBOX_ERROR);
    return ROM_NOT_FOUND;
}

extern "C" void first_launch_boxes(int on) {
    sBoxes = on != 0;
}

extern "C" void first_launch_tell(const char* text) {
    Tell(text, SDL_MESSAGEBOX_ERROR);
}
