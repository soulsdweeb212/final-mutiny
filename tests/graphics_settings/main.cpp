// Checks the graphics settings' values in the settings file (src/graphics_settings.h), and that no game pad button can
// open the F1 menu bar.
//
// test_graphics_settings, with a settings file of its own and no window:
// - each value is brought to the nearest one the menu can choose, whatever the file holds;
// - CheckGraphicsSettings corrects a file's bad values, keeps good ones, reads a whole-number resolution, and adds no
//   setting that the file does not have, so that LibUltraShip's starting values stay;
// - a test run's starting values (UseDefaultGraphicsSettings) are put back as they were (PutBackGraphicsSettings), so
//   that a save of the settings afterwards writes the file's own values again;
// - no file of the port's src folder (FM_SOURCE_FOLDER) names LibUltraShip's controller navigation, with which a game
//   pad's View button opens the F1 menu bar, nor turns ImGui's game pad navigation on: there is no menu item for it and
//   no default of the port's, so it stays off, as in Turnbuckle Dive, and View plays the N64's Z (src/context.cpp);
// - the port's names for the settings are LibUltraShip's (LUS_CVARS, from its cmake/cvars.cmake).
// test_graphics_settings window: LibUltraShip started as the player's launch starts it (StartLibUltraShip), with a
//   window (SDL's offscreen driver will do) and a settings file graphics_settings.cfg.json beside the test that holds
//   a resolution of 150 %, 3 samples and the linear filter: the window draws at 150 %, with 2 samples (3 corrected
//   before the window starts) and the linear filter.
// test_graphics_settings window test-run: the same with StartGraphics::Defaults, as the tests' runs start, and 4
//   samples and borderless fullscreen in the file: the window draws at 100 %, with 1 sample and the three-point
//   filter, and when the program has ended the file still holds the player's values.
// Both window ones also check that LibUltraShip, started by the port, reads its controller navigation as off.
//
// The controls, which must fail:
//   test_graphics_settings unchecked          the test leaves CheckGraphicsSettings out: "FAILED: a file's bad
//                                             anti-aliasing"
//   test_graphics_settings not-put-back       the test saves the settings without putting them back: "FAILED: a test
//                                             run leaves the file's anti-aliasing"
//   test_graphics_settings pad-menu           the test also reads wave 2's menu item for the navigation, as if it were
//                                             a file of src: "FAILED: planted.cpp names gControlNav"
//   test_graphics_settings window player-settings  the test run's checks on a window started with the file's settings:
//                                             "FAILED: a test run's window draws with 1 sample"
// Prints what failed and ends with code 1; ends with 0 when all is right; 77 when there is no screen for the window.
// Adapted from Turnbuckle Dive's tests/graphics_settings/main.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "context.h"
#include "fast/Fast3dWindow.h"
#include "fast/backends/gfx_rendering_api.h"
#include "fast/interpreter.h"
#include "graphics_settings.h"
#include "ship/config/Config.h"
#include "ship/config/ConsoleVariable.h"
#include "ship/core/Context.h"
#include "ship/window/gui/Gui.h"

namespace {

constexpr const char* kFile = "test_graphics_settings.cfg.json";
constexpr const char* kProgram = "graphics_settings";
constexpr const char* kWindowSettingsFile = "graphics_settings.cfg.json";
// LibUltraShip's settings file name for its controller navigation (CVAR_IMGUI_CONTROLLER_NAV, checked in CheckNames).
constexpr const char* kPadMenuSetting = "gControlNav";
// What would turn the navigation on: the setting's names, ImGui's flag, and LibUltraShip's call that sets the flag.
const char* const kPadMenuWords[] = { kPadMenuSetting, "CVAR_IMGUI_CONTROLLER_NAV", "NavEnableGamepad",
                                      "UnblockGamepadNavigation" };
// The control pad-menu's planted file: wave 2's menu item, which turned the navigation on.
constexpr const char* kPlantedName = "planted.cpp";
constexpr const char* kPlantedText = "bool navigation = cvars->GetInteger(\"gControlNav\", 0) != 0;\n"
                                     "if (ImGui::Checkbox(\"Game pad opens this menu (View)\", &navigation)) {\n"
                                     "    cvars->SetInteger(\"gControlNav\", navigation ? 1 : 0);\n"
                                     "}\n";

int gFailures = 0;

void Expect(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what.c_str());
        gFailures++;
    }
}

void WriteCvars(const std::string& path, const char* cvarsJson) {
    std::ofstream(path, std::ios::trunc) << "{ \"CVars\": " << cvarsJson << " }";
}

// The settings file's CVars as they are on the disk.
nlohmann::json CvarsOnDisk(const std::string& path) {
    std::ifstream file(path);
    const nlohmann::json settings = nlohmann::json::parse(file, nullptr, false);
    if (!settings.is_object() || !settings.contains("CVars")) {
        return nlohmann::json::object();
    }
    return settings["CVars"];
}

std::shared_ptr<Ship::ConsoleVariable> Loaded(const char* cvarsJson) {
    WriteCvars(kFile, cvarsJson);
    return std::make_shared<Ship::ConsoleVariable>(std::make_shared<Ship::Config>(kFile));
}

// The settings read from a file that holds these CVars, after CheckGraphicsSettings (left out by the control
// "unchecked").
std::shared_ptr<Ship::ConsoleVariable> Checked(const char* cvarsJson, const std::string& control) {
    auto cvars = Loaded(cvarsJson);

    if (control != "unchecked") {
        fm::CheckGraphicsSettings(*cvars);
    }
    return cvars;
}

void CheckValues() {
    Expect(fm::ValidResolution(1.0f) == 1.0f, "resolution 1");
    Expect(fm::ValidResolution(0.75f) == 0.75f, "resolution 0.75");
    Expect(fm::ValidResolution(1.1f) == 1.1f, "a resolution between the slider's steps");
    Expect(fm::ValidResolution(0.0f) == fm::kLeastResolution, "resolution 0");
    Expect(fm::ValidResolution(-3.0f) == fm::kLeastResolution, "a resolution below 0");
    Expect(fm::ValidResolution(100.0f) == fm::kMostResolution, "resolution 100");
    Expect(fm::ValidResolution(std::nanf("")) == 1.0f, "a resolution that is not a number");
    Expect(fm::ValidResolution(std::numeric_limits<float>::infinity()) == 1.0f, "an infinite resolution");

    const int samples[][2] = { { -1, 1 }, { 0, 1 }, { 1, 1 }, { 2, 2 }, { 3, 2 }, { 4, 4 }, { 7, 4 }, { 8, 8 },
                               { 16, 8 }, { 1000000, 8 } };
    for (auto [value, valid] : samples) {
        Expect(fm::ValidAntiAliasing(value) == valid, "anti-aliasing samples " + std::to_string(value));
    }
    const int filters[][2] = { { -1, 0 }, { 0, 0 }, { 1, 1 }, { 2, 2 }, { 3, 0 } };
    for (auto [value, valid] : filters) {
        Expect(fm::ValidTextureFilter(value) == valid, "texture filter " + std::to_string(value));
    }
    const int rates[][2] = { { -1, 30 }, { 0, 30 }, { 30, 30 }, { 44, 30 }, { 45, 60 }, { 50, 60 }, { 60, 60 },
                             { 120, 60 } };
    for (auto [value, valid] : rates) {
        Expect(fm::ValidFrameRate(value) == valid, "frame rate " + std::to_string(value));
    }
}

void CheckFile(const std::string& control) {
    auto bad = Checked("{ \"gInternalResolution\": 50.0, \"gMSAAValue\": 300, \"gTextureFilter\": 9, "
                       "\"gFrameRate\": 120 }",
                       control);
    Expect(bad->GetFloat(fm::kInternalResolution, -1.0f) == fm::kMostResolution, "a file's bad resolution");
    Expect(bad->GetInteger(fm::kAntiAliasing, -1) == 8, "a file's bad anti-aliasing");
    Expect(bad->GetInteger(fm::kTextureFilter, -1) == 0, "a file's bad texture filter");
    Expect(bad->GetInteger(fm::kFrameRate, -1) == 60, "a file's bad frame rate");

    auto good = Checked("{ \"gInternalResolution\": 1.5, \"gMSAAValue\": 4, \"gTextureFilter\": 2, "
                        "\"gFrameRate\": 30 }",
                        control);
    Expect(good->GetFloat(fm::kInternalResolution, -1.0f) == 1.5f, "a file's good resolution");
    Expect(good->GetInteger(fm::kAntiAliasing, -1) == 4, "a file's good anti-aliasing");
    Expect(good->GetInteger(fm::kTextureFilter, -1) == 2, "a file's good texture filter");
    Expect(good->GetInteger(fm::kFrameRate, -1) == 30, "a file's good frame rate");

    auto whole = Checked("{ \"gInternalResolution\": 2 }", control);
    Expect(whole->GetFloat(fm::kInternalResolution, -1.0f) == 2.0f, "a file's whole-number resolution");
    // LibUltraShip does not read these, so they are left as they are.
    auto words = Checked("{ \"gInternalResolution\": \"big\", \"gMSAAValue\": 4.5, \"gTextureFilter\": \"none\" }",
                         control);
    Expect(words->GetFloat(fm::kInternalResolution, 1.0f) == 1.0f, "a file's resolution in words");
    Expect(words->GetInteger(fm::kAntiAliasing, 1) == 1, "a file's anti-aliasing that is not a whole number");
    Expect(words->GetInteger(fm::kTextureFilter, 0) == 0, "a file's texture filter in words");

    auto empty = Checked("{ \"gOpenMenuBar\": 1 }", control);
    for (const char* name : { fm::kInternalResolution, fm::kAntiAliasing, fm::kTextureFilter, fm::kFrameRate }) {
        Expect(empty->Get(name) == nullptr, std::string("a setting the file does not have: ") + name);
    }
}

// A test run's starting values, and the player's values put back before the settings are saved (the controllers save
// theirs when they start). The control "not-put-back" saves without putting them back.
void CheckTestRun(const std::string& control) {
    auto cvars = Loaded("{ \"gInternalResolution\": 1.5, \"gMSAAValue\": 4, \"gTextureFilter\": 1, "
                        "\"gSdlWindowedFullscreen\": 1, \"gOpenMenuBar\": 1 }");
    const std::vector<fm::SetAsideSetting> setAside = fm::UseDefaultGraphicsSettings(*cvars);

    Expect(setAside.size() == 4, "a test run sets aside the file's four settings the window reads when it starts");
    Expect(cvars->GetFloat(fm::kInternalResolution, -1.0f) == fm::kDefaultResolution,
           "a test run starts with the resolution's starting value");
    Expect(cvars->GetInteger(fm::kAntiAliasing, -1) == fm::kDefaultAntiAliasing,
           "a test run starts with anti-aliasing off");
    Expect(cvars->GetInteger(fm::kTextureFilter, -1) == Fast::FILTER_THREE_POINT,
           "a test run starts with the three-point filter");
    Expect(cvars->GetInteger(fm::kBorderlessFullscreen, -1) == fm::kDefaultBorderlessFullscreen,
           "a test run starts without borderless fullscreen");
    const nlohmann::json onDiskMeanwhile = CvarsOnDisk(kFile);
    Expect(onDiskMeanwhile.value(fm::kAntiAliasing, -1) == 4, "a test run's starting values are not written");

    if (control != "not-put-back") {
        fm::PutBackGraphicsSettings(*cvars, setAside);
    }
    cvars->Save();
    const nlohmann::json onDisk = CvarsOnDisk(kFile);
    Expect(onDisk.value(fm::kInternalResolution, -1.0f) == 1.5f, "a test run leaves the file's resolution as it was");
    Expect(onDisk.value(fm::kAntiAliasing, -1) == 4, "a test run leaves the file's anti-aliasing as it was");
    Expect(onDisk.value(fm::kTextureFilter, -1) == 1, "a test run leaves the file's texture filter as it was");
    Expect(onDisk.value(fm::kBorderlessFullscreen, -1) == 1,
           "a test run leaves the file's borderless fullscreen as it was");
    Expect(onDisk.value("gOpenMenuBar", -1) == 1, "a test run leaves the file's other settings as they were");

    // Settings the file does not have, or has in a type LibUltraShip does not read, give the starting values already.
    auto other = Loaded("{ \"gMSAAValue\": \"many\" }");
    const std::vector<fm::SetAsideSetting> nothing = fm::UseDefaultGraphicsSettings(*other);
    Expect(nothing.empty(), "a test run sets nothing aside that the window does not read");
    Expect(other->Get(fm::kInternalResolution) == nullptr, "a test run adds no setting");
}

// Expects text, the file named name, to have none of the words that would turn the navigation on.
void ExpectNoPadMenu(const std::string& name, const std::string& text) {
    for (const char* word : kPadMenuWords) {
        Expect(text.find(word) == std::string::npos, name + " names " + word + ", so a game pad could open the menu");
    }
}

// The navigation would take View for the menu bar, and View plays the N64's Z in the default pad layout.
void CheckNoPadMenu(const std::string& control) {
    int files = 0;

    for (const auto& entry : std::filesystem::recursive_directory_iterator(FM_SOURCE_FOLDER)) {
        if (!entry.is_regular_file()) {
            continue;
        }
        std::ifstream file(entry.path(), std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        ExpectNoPadMenu(entry.path().filename().string(), text);
        files++;
    }
    Expect(files > 0, std::string("the port's source files are in ") + FM_SOURCE_FOLDER);
    if (control == "pad-menu") {
        ExpectNoPadMenu(kPlantedName, kPlantedText);
    }
}

void CheckNames() {
    const char* lus[] = { LUS_CVARS };
    const char* port[] = { fm::kInternalResolution, fm::kAntiAliasing, fm::kTextureFilter, fm::kVsync,
                           fm::kBorderlessFullscreen, kPadMenuSetting };

    static_assert(sizeof(lus) == sizeof(port));
    for (size_t i = 0; i < sizeof(port) / sizeof(port[0]); i++) {
        Expect(std::strcmp(lus[i], port[i]) == 0, std::string("LibUltraShip's name ") + port[i]);
    }
}

int TestWithoutWindow(const std::string& control) {
    CheckValues();
    CheckFile(control);
    CheckTestRun(control);
    CheckNoPadMenu(control);
    CheckNames();
    std::remove(kFile);
    return 0;
}

// What the window draws with, as Fast3D took it when the window started.
struct WindowGraphics {
    float resolution;
    unsigned samples;
    int filter;
};

WindowGraphics ReadWindowGraphics(const fm::LibUltraShip& lus) {
    WindowGraphics graphics = {};
    auto interpreter = lus.window->GetInterpreterWeak().lock();

    graphics.resolution = interpreter->mCurDimensions.internal_mul;
    graphics.samples = interpreter->mMsaaLevel;
    graphics.filter = (int)interpreter->GetCurrentRenderingAPI()->GetTextureFilter();
    std::printf("graphics_settings: the window draws at %.0f %%, with %u samples and filter %d\n",
                graphics.resolution * 100.0f, graphics.samples, graphics.filter);
    return graphics;
}

// testRun: the window is expected to draw as a test run's does; startedAs: how it is started (the control
// "player-settings" starts it with the file's settings and expects a test run's).
int TestWindow(bool testRun, fm::StartGraphics startedAs) {
    const std::string settings = Ship::Context::GetPathRelativeToAppDirectory(kWindowSettingsFile);
    if (testRun) {
        WriteCvars(settings, "{ \"gInternalResolution\": 1.5, \"gMSAAValue\": 4, \"gTextureFilter\": 1, "
                             "\"gSdlWindowedFullscreen\": 1 }");
    } else {
        WriteCvars(settings, "{ \"gInternalResolution\": 1.5, \"gMSAAValue\": 3, \"gTextureFilter\": 1 }");
    }

    fm::LibUltraShip lus = fm::StartLibUltraShip(kProgram, false, 0, 0, startedAs);
    if (lus.window == nullptr) {
        if (lus.noScreen) {
            std::printf("graphics_settings: skipped, no screen for the window\n");
            return 77;
        }
        std::printf("FAILED: LibUltraShip did not start\n");
        return 1;
    }
    const WindowGraphics graphics = ReadWindowGraphics(lus);
    auto cvars = lus.ctx->GetChildren().GetFirst<Ship::ConsoleVariable>();
    const bool padMenu = cvars->GetInteger(kPadMenuSetting, 0) != 0 || lus.window->GetGui()->GamepadNavigationEnabled();
    fm::StopLibUltraShip(&lus);
    Expect(!padMenu, "LibUltraShip's controller navigation is off, so no game pad button opens the menu bar");

    if (!testRun) {
        Expect(graphics.resolution == 1.5f, "the player's window draws at the file's 150 %");
        Expect(graphics.samples == 2, "the player's window draws with 2 samples, the file's 3 corrected");
        Expect(graphics.filter == Fast::FILTER_LINEAR, "the player's window draws with the file's linear filter");
        return 0;
    }
    Expect(graphics.resolution == fm::kDefaultResolution, "a test run's window draws at 100 %");
    Expect(graphics.samples == (unsigned)fm::kDefaultAntiAliasing,
           "a test run's window draws with 1 sample: it draws with " + std::to_string(graphics.samples));
    Expect(graphics.filter == Fast::FILTER_THREE_POINT, "a test run's window draws with the three-point filter");
    const nlohmann::json onDisk = CvarsOnDisk(settings);
    Expect(onDisk.value(fm::kInternalResolution, -1.0f) == 1.5f, "a test run leaves the file's resolution as it was");
    Expect(onDisk.value(fm::kAntiAliasing, -1) == 4, "a test run leaves the file's anti-aliasing as it was");
    Expect(onDisk.value(fm::kTextureFilter, -1) == 1, "a test run leaves the file's texture filter as it was");
    Expect(onDisk.value(fm::kBorderlessFullscreen, -1) == 1,
           "a test run leaves the file's borderless fullscreen as it was");
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    const std::string first = argc >= 2 ? argv[1] : "";
    const std::string second = argc >= 3 ? argv[2] : "";
    int status = 0;

    if (argc == 1 || (argc == 2 && (first == "unchecked" || first == "not-put-back" || first == "pad-menu"))) {
        status = TestWithoutWindow(first);
    } else if (argc == 2 && first == "window") {
        status = TestWindow(false, fm::StartGraphics::FromSettingsFile);
    } else if (argc == 3 && first == "window" && second == "test-run") {
        status = TestWindow(true, fm::StartGraphics::Defaults);
    } else if (argc == 3 && first == "window" && second == "player-settings") {
        status = TestWindow(true, fm::StartGraphics::FromSettingsFile);
    } else {
        std::fprintf(stderr, "usage: test_graphics_settings [unchecked | not-put-back | pad-menu | window [test-run | "
                             "player-settings]]\n");
        return 2;
    }
    if (status != 0) {
        return status;
    }
    if (gFailures == 0) {
        std::printf("graphics_settings: all right\n");
    }
    return gFailures == 0 ? 0 : 1;
}
