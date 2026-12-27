// The graphics settings (graphics_settings.h).
// Adapted from Turnbuckle Dive's src/graphics_settings.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include "graphics_settings.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#include "fast/Fast3dWindow.h"
#include "fast/backends/gfx_rendering_api.h"
#include "fast/interpreter.h"
#include "frame_blend.h"
#include "ship/config/Config.h"
#include "ship/config/ConsoleVariable.h"
#include "ship/core/Context.h"

namespace fm {

namespace {

// The slider's step, a quarter of the picture's size in the window.
constexpr float kResolutionStep = 0.25f;

constexpr const char* kNextStart = "From the next start";

constexpr const char* kBackendId = "Window.Backend.Id";
constexpr const char* kBackendName = "Window.Backend.Name";

// LibUltraShip's names for its renderers (Fast3dWindow::GetWindowBackendName, which only names the one in use).
const char* RendererName(int32_t backend) {
    switch (backend) {
        case Fast::FAST3D_DXGI_DX11:
            return "DirectX 11";
        case Fast::FAST3D_SDL_OPENGL:
            return "OpenGL";
        case Fast::FAST3D_SDL_METAL:
            return "Metal";
        default:
            return "Unknown";
    }
}

void DrawFullscreen(Fast::Fast3dWindow& window, Ship::ConsoleVariable& cvars) {
    bool fullscreen = window.IsFullscreen();
    std::string label = "Fullscreen";
    const char* key = window.GetKeyName(window.GetFullscreenScancode());

    if (key != nullptr && key[0] != '\0') {
        label += std::string(" (") + key + ")";
    }
    if (ImGui::Checkbox((label + "###fullscreen").c_str(), &fullscreen)) {
        window.SetFullscreen(fullscreen);
    }
    // DirectX 11's fullscreen is always a borderless window, so it has no such choice.
    if (window.SupportsWindowedFullscreen()) {
        bool borderless = cvars.GetInteger(kBorderlessFullscreen, kDefaultBorderlessFullscreen) != 0;

        if (ImGui::Checkbox("Borderless fullscreen", &borderless)) {
            cvars.SetInteger(kBorderlessFullscreen, borderless ? 1 : 0);
            cvars.Save();
        }
        ImGui::SetItemTooltip("Fullscreen is a window as big as the screen, which other windows can cover.\n"
                              "It takes effect the next time fullscreen is turned on.");
    }
}

void DrawResolution(Fast::Fast3dWindow& window, Ship::ConsoleVariable& cvars) {
    float resolution = ValidResolution(cvars.GetFloat(kInternalResolution, kDefaultResolution));
    int steps = (int)std::lround(resolution / kResolutionStep);
    const int leastSteps = (int)(kLeastResolution / kResolutionStep);
    const int mostSteps = (int)(kMostResolution / kResolutionStep);
    uint32_t width = 0;
    uint32_t height = 0;

    if (auto interpreter = window.GetInterpreterWeak().lock()) {
        interpreter->GetCurDimensions(&width, &height);
    }
    const long percent = std::lround(resolution * 100.0f);
    const std::string label =
        std::to_string(percent) + "%% (" + std::to_string(width) + " x " + std::to_string(height) + ")";
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    if (ImGui::SliderInt("Internal resolution", &steps, leastSteps, mostSteps, label.c_str(),
                         ImGuiSliderFlags_NoInput)) {
        resolution = (float)steps * kResolutionStep;
        cvars.SetFloat(kInternalResolution, resolution);
        window.SetResolutionMultiplier(resolution);
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        cvars.Save();
    }
    ImGui::SetItemTooltip("The size the game is drawn at, next to its size in the window (100%%).\n"
                          "More is smoother and costs more; less costs less.");
}

void DrawAntiAliasing(Fast::Fast3dWindow& window, Ship::ConsoleVariable& cvars) {
    int samples = ValidAntiAliasing(cvars.GetInteger(kAntiAliasing, kDefaultAntiAliasing));
    bool changed = false;

    ImGui::TextUnformatted("Anti-aliasing (MSAA)");
    ImGui::SetItemTooltip("Smooths the edges of wrestlers, ropes and the ring. More samples cost more.\n"
                          "A graphics card that cannot do as many does as many as it can.");
    changed |= ImGui::RadioButton("Off", &samples, 1);
    for (int choice : { 2, 4, 8 }) {
        const std::string choiceLabel = std::to_string(choice) + "x";

        ImGui::SameLine();
        changed |= ImGui::RadioButton(choiceLabel.c_str(), &samples, choice);
    }
    if (changed) {
        cvars.SetInteger(kAntiAliasing, samples);
        cvars.Save();
        window.SetMsaaLevel((uint32_t)samples);
    }
}

// Read when the window starts: the shaders are made for one filter.
void DrawTextureFilter(Ship::ConsoleVariable& cvars) {
    int filter = ValidTextureFilter(cvars.GetInteger(kTextureFilter, Fast::FILTER_THREE_POINT));
    bool changed = false;

    ImGui::TextUnformatted("Texture filter");
    changed |= ImGui::RadioButton("Three-point (the N64's)", &filter, Fast::FILTER_THREE_POINT);
    changed |= ImGui::RadioButton("Linear", &filter, Fast::FILTER_LINEAR);
    changed |= ImGui::RadioButton("None (sharp pixels)", &filter, Fast::FILTER_NONE);
    ImGui::TextDisabled("%s", kNextStart);
    if (changed) {
        cvars.SetInteger(kTextureFilter, filter);
        cvars.Save();
    }
}

// The player's wish, kVsyncWanted. The game's window applies it at its next picture (ChooseVsync), and keeps VSync off
// on a slow screen whatever the wish.
void DrawVsync(Fast::Fast3dWindow& window, Ship::ConsoleVariable& cvars) {
    bool wanted = cvars.GetInteger(kVsyncWanted, kDefaultVsyncWanted) != 0;
    const uint32_t refreshRate = window.GetCurrentRefreshRate();

    // DirectX 11 cannot do without it on every computer.
    ImGui::BeginDisabled(!window.CanDisableVerticalSync());
    if (ImGui::Checkbox("VSync", &wanted)) {
        cvars.SetInteger(kVsyncWanted, wanted ? 1 : 0);
        cvars.Save();
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Shows each picture whole, when the screen is ready for it. Without it a picture can be torn.\n"
                          "The game runs at its own speed either way.");
    if (wanted && refreshRate < kLeastRefreshRateForVsync) {
        ImGui::TextDisabled("VSync stays off on this screen (%u refreshes a second)", refreshRate);
    }
}

// 30 or 60 pictures a second. The game's window reads it at each of the game's frames, so it takes effect at once.
void DrawFrameRate(Fast::Fast3dWindow& window, Ship::ConsoleVariable& cvars) {
    int rate = ValidFrameRate(cvars.GetInteger(kFrameRate, kDefaultFrameRate));
    const uint32_t screenRate = window.GetCurrentRefreshRate();

    ImGui::TextUnformatted("Frame rate");
    ImGui::SetItemTooltip("The game makes 30 pictures a second. With 60, a picture halfway between is drawn between\n"
                          "every two of them, so movement is smoother. The game runs at its own speed either way.\n"
                          "60 costs twice the drawing, needs a screen that shows 60 a second, and shows each of\n"
                          "the game's own pictures a 60th of a second later.");
    const bool thirtyChosen = ImGui::RadioButton("30 (the game's)", &rate, kDefaultFrameRate);
    ImGui::SameLine();
    const bool sixtyChosen = ImGui::RadioButton("60", &rate, kSixtyFrameRate);
    const bool slowScreen = screenRate != 0 && screenRate < kLeastScreenFor60;
    if (rate == kSixtyFrameRate && slowScreen) {
        ImGui::TextDisabled("This screen shows %u pictures a second, so the game stays at 30", screenRate);
    }
    if (thirtyChosen || sixtyChosen) {
        cvars.SetInteger(kFrameRate, rate);
        cvars.Save();
    }
}

// Where there is more than one (Windows). It takes effect from the next start, which StartLibUltraShip
// (src/context.cpp) makes with the settings file's renderer; where OpenGL cannot draw, with DirectX 11 in its place.
void DrawRenderer(Fast::Fast3dWindow& window, Ship::Config& config) {
    auto backends = window.GetAvailableWindowBackends();
    if (backends == nullptr || backends->size() < 2) {
        return;
    }
    const int32_t chosen = config.GetInt(kBackendId, window.GetWindowBackend());

    ImGui::Separator();
    ImGui::TextUnformatted("Renderer");
    for (int32_t backend : *backends) {
        const bool picked = ImGui::RadioButton(RendererName(backend), chosen == backend);

        if (picked && chosen != backend) {
            config.SetInt(kBackendId, backend);
            config.SetString(kBackendName, RendererName(backend));
            config.Save();
        }
    }
    ImGui::TextDisabled("%s; now: %s", kNextStart, RendererName(window.GetWindowBackend()));
}

// The value of a setting that the window reads when it starts, if the settings file has it with the type LibUltraShip
// reads (a real number for the resolution, a whole number for the others); false when it has not, which gives the
// starting value already.
bool ReadSetAside(Ship::ConsoleVariable& cvars, const char* name, bool isReal, SetAsideSetting* setting) {
    auto variable = cvars.Get(name);
    if (variable == nullptr) {
        return false;
    }
    const Ship::ConsoleVariableType wantedType =
        isReal ? Ship::ConsoleVariableType::Float : Ship::ConsoleVariableType::Integer;
    if (variable->Type != wantedType) {
        return false;
    }
    setting->name = name;
    setting->isReal = isReal;
    setting->integer = isReal ? 0 : variable->Integer;
    setting->real = isReal ? variable->Float : 0.0f;
    return true;
}

} // namespace

float ValidResolution(float value) {
    return std::isfinite(value) ? std::clamp(value, kLeastResolution, kMostResolution) : kDefaultResolution;
}

int ValidAntiAliasing(int value) {
    if (value >= 8) {
        return 8;
    }
    if (value >= 4) {
        return 4;
    }
    if (value >= 2) {
        return 2;
    }
    return 1;
}

int ValidTextureFilter(int value) {
    if (value == Fast::FILTER_LINEAR || value == Fast::FILTER_NONE) {
        return value;
    }
    return (int)Fast::FILTER_THREE_POINT;
}

int ValidFrameRate(int value) {
    // Halfway between the two, so that a hand-edited 50 or 100 is read as the nearer one.
    constexpr int kBetween = 45;

    return value >= kBetween ? kSixtyFrameRate : kDefaultFrameRate;
}

void CheckGraphicsSettings(Ship::ConsoleVariable& cvars) {
    using Type = Ship::ConsoleVariableType;

    // LibUltraShip reads a setting only when it has the setting's type, else its starting value; so a setting of
    // another type needs no correction. But a whole number in the file is an integer, also where it means a resolution.
    if (auto resolution = cvars.Get(kInternalResolution)) {
        if (resolution->Type == Type::Integer) {
            cvars.SetFloat(kInternalResolution, ValidResolution((float)resolution->Integer));
        } else if (resolution->Type == Type::Float) {
            cvars.SetFloat(kInternalResolution, ValidResolution(resolution->Float));
        }
    }
    if (auto samples = cvars.Get(kAntiAliasing); samples != nullptr && samples->Type == Type::Integer) {
        cvars.SetInteger(kAntiAliasing, ValidAntiAliasing(samples->Integer));
    }
    if (auto filter = cvars.Get(kTextureFilter); filter != nullptr && filter->Type == Type::Integer) {
        cvars.SetInteger(kTextureFilter, ValidTextureFilter(filter->Integer));
    }
    if (auto rate = cvars.Get(kFrameRate); rate != nullptr && rate->Type == Type::Integer) {
        cvars.SetInteger(kFrameRate, ValidFrameRate(rate->Integer));
    }
}

std::vector<SetAsideSetting> UseDefaultGraphicsSettings(Ship::ConsoleVariable& cvars) {
    std::vector<SetAsideSetting> setAside;
    SetAsideSetting setting = {};

    if (ReadSetAside(cvars, kInternalResolution, true, &setting)) {
        setAside.push_back(setting);
        cvars.SetFloat(kInternalResolution, kDefaultResolution);
    }
    if (ReadSetAside(cvars, kAntiAliasing, false, &setting)) {
        setAside.push_back(setting);
        cvars.SetInteger(kAntiAliasing, kDefaultAntiAliasing);
    }
    if (ReadSetAside(cvars, kTextureFilter, false, &setting)) {
        setAside.push_back(setting);
        cvars.SetInteger(kTextureFilter, Fast::FILTER_THREE_POINT);
    }
    if (ReadSetAside(cvars, kBorderlessFullscreen, false, &setting)) {
        setAside.push_back(setting);
        cvars.SetInteger(kBorderlessFullscreen, kDefaultBorderlessFullscreen);
    }
    return setAside;
}

void PutBackGraphicsSettings(Ship::ConsoleVariable& cvars, const std::vector<SetAsideSetting>& setAside) {
    for (const SetAsideSetting& setting : setAside) {
        if (setting.isReal) {
            cvars.SetFloat(setting.name, setting.real);
        } else {
            cvars.SetInteger(setting.name, setting.integer);
        }
    }
}

void DrawGraphicsSettings(const std::shared_ptr<Fast::Fast3dWindow>& window) {
    auto& parts = window->GetContext()->GetChildren();
    auto cvars = parts.GetFirst<Ship::ConsoleVariable>();
    auto config = parts.GetFirst<Ship::Config>();

    DrawFullscreen(*window, *cvars);
    DrawVsync(*window, *cvars);
    DrawFrameRate(*window, *cvars);
    ImGui::Separator();
    DrawResolution(*window, *cvars);
    DrawAntiAliasing(*window, *cvars);
    ImGui::Separator();
    DrawTextureFilter(*cvars);
    DrawRenderer(*window, *config);
}

} // namespace fm
