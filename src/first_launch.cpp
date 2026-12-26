// The player's launch: the game's archive, written once from the player's ROM (src/first_launch.h says what it does).
// Adapted from Turnbuckle Dive's src/first_launch.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
extern "C" {
#include "console_log.h"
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

#ifdef __linux__
// The port's folder under the user's data folder, as packaging/AppRun names it.
constexpr const char* kDataFolderName = "final-mutiny";
#endif

std::string sShown; // the file first_launch_open shows the player (its *shown)
bool sBoxes;        // first_launch_boxes: messages are also shown in a message box

// Before the console log opens, the log keeps the line for its file too (src/console_log.h).
void Tell(const std::string& text, SDL_MessageBoxFlags kind) {
    std::fflush(stdout);
    console_log_print_line(stderr, text.c_str());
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

// The folder that holds the AppImage, when the program runs from one: the AppImage's runtime sets $APPIMAGE to the
// AppImage file's path. Empty when $APPIMAGE is not set or empty.
fs::path AppImageFolder() {
    const char* appImage = std::getenv("APPIMAGE");
    if (appImage == nullptr || appImage[0] == '\0') {
        return {};
    }
    std::error_code ec;
    const fs::path appImageFile = fs::absolute(appImage, ec);
    if (ec) {
        return {};
    }
    return appImageFile.parent_path();
}

// The folder the player put the program in: the AppImage's folder when it runs from an AppImage (the program itself is
// then inside the AppImage's read-only mount, where no ROM can be), else the program's own folder.
fs::path PlayerProgramFolder() {
    const fs::path appImageFolder = AppImageFolder();
    if (!appImageFolder.empty()) {
        return appImageFolder;
    }
    return Ship::Context::GetAppBundlePath();
}

// Where the player's ROM may be, in the order they are tried: the port's folder, the AppImage's folder (or the
// program's folder, without an AppImage) and the current folder, each once, then the decompilation's baserom.z64
// (rom_find, without a ROM given or $FM_ROM).
std::vector<fs::path> RomCandidates(const fs::path& appFolder) {
    std::vector<fs::path> folders = { appFolder };
    std::error_code ec;
    const fs::path programFolder = PlayerProgramFolder();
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

// Whether the program can make files in folder: it makes one and removes it again. A folder that is not there yet is
// made first.
bool CanWriteIn(const fs::path& folder) {
    std::error_code ec;

    fs::create_directories(folder, ec);
    const fs::path probe = folder / ".final-mutiny-write-check";
    std::FILE* file = std::fopen(probe.string().c_str(), "wb");
    if (file == nullptr) {
        return false;
    }
    std::fclose(file);
    fs::remove(probe, ec);
    return true;
}

#ifdef __linux__
// The folder for the port's files when the program's own folder cannot be written: ${XDG_DATA_HOME:-~/.local/share}
// /final-mutiny, as the AppImage's launcher (packaging/AppRun) chooses it. Empty when there is no home folder.
fs::path DataFolder() {
    const char* dataHome = std::getenv("XDG_DATA_HOME");
    const char* home = std::getenv("HOME");

    // The XDG rule: a relative $XDG_DATA_HOME is ignored.
    if (dataHome != nullptr && dataHome[0] == '/') {
        return fs::path(dataHome) / kDataFolderName;
    }
    if (home != nullptr && home[0] != '\0') {
        return fs::path(home) / ".local" / "share" / kDataFolderName;
    }
    return {};
}
#endif

} // namespace

extern "C" int first_launch_choose_folder(void) {
    // The folder the player put the program in, when it cannot be written to and the port's files go elsewhere.
    fs::path unwritable;
#ifdef __linux__
    // LibUltraShip's app folder is $SHIP_HOME on Linux, when it is set; else the program's folder.
    const char* shipHome = std::getenv("SHIP_HOME");
    const fs::path appImageFolder = AppImageFolder();
    if (shipHome == nullptr || shipHome[0] == '\0') {
        const fs::path programFolder = Ship::Context::GetAppBundlePath();
        const fs::path dataFolder = DataFolder();

        // An empty $SHIP_HOME counts as not set, as in packaging/AppRun; LibUltraShip would take it as the folder "".
        unsetenv("SHIP_HOME");
        if (!CanWriteIn(programFolder) && !dataFolder.empty()) {
            setenv("SHIP_HOME", dataFolder.string().c_str(), 1);
            unwritable = programFolder;
        }
    } else if (!appImageFolder.empty()) {
        // The AppImage's launcher (packaging/AppRun) has made the same choice for the AppImage's folder.
        if (!SameFile(appImageFolder, shipHome) && !CanWriteIn(appImageFolder)) {
            unwritable = appImageFolder;
        }
    }
#endif
    const fs::path folder = Ship::Context::GetAppDirectoryPath();
    // Printed before the console log can open in this folder: the log keeps the line for its file (src/console_log.h).
    const std::string folderLine = "Folder: " + folder.string();
    console_log_print_line(stdout, folderLine.c_str());
    if (!CanWriteIn(folder)) {
#ifdef _WIN32
        // On Windows LibUltraShip's app folder is always the program's own; it does not read $SHIP_HOME.
        const char* remedy = "Move the program to a folder you can write to (not Program Files).";
#else
        const char* remedy = "Move the program to a folder you can write to, or set SHIP_HOME to one.";
#endif
        const std::string text = "Final Mutiny cannot write to its folder " + folder.string() +
                                 ", so it cannot keep the game's archive, your save, its settings or its logs there. " +
                                 remedy;
        Tell(text, SDL_MESSAGEBOX_ERROR);
        return 0;
    }
    if (!unwritable.empty()) {
        const std::string text = "The folder " + unwritable.string() + " cannot be written to, so the game keeps "
                                 "its archive, your save, its settings and its logs in " + folder.string() + ".";
        std::error_code ec;
        const bool firstTime = !fs::exists(folder / FM_ARCHIVE_NAME, ec);

        // Shown once, on the start that writes the archive there; printed on every start.
        if (firstTime) {
            Tell(text, SDL_MESSAGEBOX_INFORMATION);
        } else {
            console_log_print_line(stdout, text.c_str());
        }
    }
    return 1;
}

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

    const fs::path appImageFolder = AppImageFolder();
    std::string where = "in " + appFolder.string();
    if (!appImageFolder.empty()) {
        where = "beside the AppImage, in " + appImageFolder.string();
        if (!SameFile(appImageFolder, appFolder)) {
            where += " (or in " + appFolder.string() + ", the game's folder)";
        }
    }
    std::string text = "No ROM found. Final Mutiny needs your ROM once, to write the game's archive " + archive +
                       "; after that it starts from the archive.\n"
                       "Put the ROM (a .z64, .n64 or .v64 file of 32 MiB, under any name) " + where +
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
