#include "common/menu.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#include <imgui.h>

#include "app/app.h"
#include "common/input.h"
#include "gpu/backend.h"
#include "xam/xam.h"

namespace aarmy {

namespace {

std::atomic<bool> g_menu_open{false};

struct AchievementToast {
    std::string name;
    std::string description;
    uint16_t gamerscore = 0;
    std::chrono::steady_clock::time_point expires{};
};

std::vector<xam::Achievement> g_achievements;
std::deque<AchievementToast> g_toasts;
bool g_was_menu_open = false;

void RefreshAchievements() { g_achievements = xam::Achievements(); }

void DrawAchievementToasts() {
    using clock = std::chrono::steady_clock;
    const auto now = clock::now();
    const std::vector<uint16_t> unlocked = xam::TakeUnlocked();
    if (!unlocked.empty()) {
        RefreshAchievements();
        for (uint16_t id : unlocked) {
            for (const xam::Achievement& ach : g_achievements) {
                if (ach.id == id) {
                    g_toasts.push_back(
                        {ach.name, ach.description, ach.gamerscore, now + std::chrono::milliseconds(4500)});
                    break;
                }
            }
        }
    }
    while (!g_toasts.empty() && now >= g_toasts.front().expires) g_toasts.pop_front();
    if (g_toasts.empty()) return;

    const ImGuiIO& io = ImGui::GetIO();
    if (io.DisplaySize.x <= 0.0f || io.DisplaySize.y <= 0.0f) return;
    const AchievementToast& toast = g_toasts.front();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 16.0f, 16.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.88f);
    constexpr ImGuiWindowFlags kToastFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                             ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin("##AchievementToast", nullptr, kToastFlags)) {
        ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.45f, 1.0f), "Achievement Unlocked! (%u G)", toast.gamerscore);
        ImGui::TextUnformatted(toast.name.c_str());
        if (!toast.description.empty()) {
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 320.0f);
            ImGui::TextDisabled("%s", toast.description.c_str());
            ImGui::PopTextWrapPos();
        }
    }
    ImGui::End();
}

void DrawPerfOverlay() {
    if (!gpu::g_perf_overlay.load(std::memory_order_relaxed)) return;
    const gpu::PerfStats st = gpu::GetPerfStats();
    ImGui::SetNextWindowPos(ImVec2(12.0f, 12.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.78f);
    constexpr ImGuiWindowFlags kOverlayFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                               ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin("##PerfOverlay", nullptr, kOverlayFlags)) {
        if (st.fps <= 0.0) {
            ImGui::Text("Perf Profiler: Sampling...");
        } else {
            const char* label = "Balanced / Capped";
            ImVec4 col(0.45f, 0.90f, 0.45f, 1.0f);
            if (st.gpu_wait_ms >= 0.5 || (!app::Get().vsync && st.flip_ms >= 0.5)) {
                label = "GPU bound";
                col = ImVec4(1.0f, 0.45f, 0.35f, 1.0f);
            } else if (st.title_wait_ms >= 0.5 && st.render_idle_ms < 0.5) {
                label = "Render-thread CPU bound";
                col = ImVec4(1.0f, 0.85f, 0.30f, 1.0f);
            } else if (st.render_idle_ms >= 0.5 && st.title_wait_ms < 0.5) {
                label = "Title-thread CPU bound";
                col = ImVec4(0.40f, 0.88f, 1.0f, 1.0f);
            }
            ImGui::Text("%.1f FPS (%.2f ms)", st.fps, st.frame_ms);
            ImGui::SameLine();
            ImGui::TextColored(col, "[%s]", label);
            ImGui::Text("TitleWait: %.2f ms | TitleD3D: %.2f ms | RenderIdle: %.2f ms",
                        st.title_wait_ms, st.title_d3d_ms, st.render_idle_ms);
            ImGui::Text("GpuWait: %.2f ms | Present: %.2f ms (Flip %.2f) | PostPres: %.2f ms",
                        st.gpu_wait_ms, st.present_ms, st.flip_ms, st.post_present_ms);
            const double other_ms = std::max(0.0, st.draw_ms - (st.idx_ms + st.vtx_ms + st.tex_ms + st.const_ms));
            ImGui::Text("Draw: %.2f ms (prep %.2f | idx %.2f | vtx %.2f | tex %.2f | const %.2f | other %.2f)",
                        st.draw_ms, st.prepare_ms, st.idx_ms, st.vtx_ms, st.tex_ms, st.const_ms, other_ms);
            ImGui::Text("Batch: %.0f/%.0f draws (maxRun %.0f) | Apply: %.2f | Res/Clr: %.2f",
                        st.batch_draws, st.draws, st.max_draw_run, st.apply_ms, st.resolve_ms);
            ImGui::Text("Queries: %.1f (stalls %.1f) | Fences: %.1f | Chunks: %.1f", st.queries, st.query_stalls,
                        st.fences, st.chunks);
            ImGui::Text("Upload: %.1f MB (vtx %.1f MB [%.0f/%.0f] | idx %.1f MB [%.0f/%.0f] | tex %.1f MB)",
                        st.upload_mb, st.vtx_mb, st.vtx_hits, st.vtx_misses, st.idx_mb, st.idx_hits, st.idx_misses,
                        st.tex_mb);
        }
    }
    ImGui::End();
}

}  // namespace

bool IsMenuOpen() { return g_menu_open.load(std::memory_order_relaxed); }

void ToggleMenu() { g_menu_open.store(!g_menu_open.load(std::memory_order_relaxed), std::memory_order_relaxed); }

void DrawUi(double fps) {
    DrawAchievementToasts();
    DrawPerfOverlay();
    const bool menu_open = IsMenuOpen();
    if (!menu_open) {
        g_was_menu_open = false;
        return;
    }
    if (!g_was_menu_open) {
        RefreshAchievements();
        g_was_menu_open = true;
    }

    ImGui::SetNextWindowSize(ImVec2(520.0f, 540.0f), ImGuiCond_FirstUseEver);
    bool open = true;
    if (ImGui::Begin("America's Army: True Soldiers - Settings (F10)", &open)) {
        ImGui::Text("FPS: %.1f   |   Mouse Lock: %s (F9 toggle, F10 close)", fps,
                    IsMouseCaptured() ? "Captured" : "Free");
        ImGui::Separator();

        InputSettings in = SnapshotInputSettings();
        app::Settings& s = app::Get();
        bool changed = false;
        bool mouse_changed = false;
        bool display_changed = false;

        if (ImGui::CollapsingHeader("Mouse & Keyboard", ImGuiTreeNodeFlags_DefaultOpen)) {
            int sens = static_cast<int>(in.mouse_sensitivity);
            if (ImGui::SliderInt("Mouse Sensitivity (%)", &sens, 10, 400)) {
                in.mouse_sensitivity = static_cast<uint32_t>(sens);
                mouse_changed = true;
            }
            int ads = static_cast<int>(in.mouse_ads_sensitivity);
            if (ImGui::SliderInt("ADS Sensitivity (%)", &ads, 25, 400)) {
                in.mouse_ads_sensitivity = static_cast<uint32_t>(ads);
                mouse_changed = true;
            }
            int dz = std::min(static_cast<int>(in.mouse_deadzone), 30);
            if (ImGui::SliderInt("Aim Response Floor (%)", &dz, 0, 30)) {
                in.mouse_deadzone = static_cast<uint32_t>(dz);
                mouse_changed = true;
            }
            if (ImGui::Checkbox("Invert Mouse Y", &in.mouse_invert_y)) mouse_changed = true;
            if (ImGui::Checkbox("Auto-Capture Mouse", &in.mouse_capture)) mouse_changed = true;
        }

        if (ImGui::CollapsingHeader("Display", ImGuiTreeNodeFlags_DefaultOpen)) {
            const char* modes[] = {"Fullscreen", "Borderless", "Windowed"};
            int mode = static_cast<int>(s.display_mode);
            if (ImGui::Combo("Display Mode", &mode, modes, 3)) {
                s.display_mode = static_cast<app::DisplayMode>(mode);
                changed = true;
                display_changed = true;
            }
            struct RenderResOption {
                uint32_t height;
                const char* label;
            };
            static constexpr RenderResOption kRenderResOptions[] = {
                {720, "1280x720 (720p)"},
                {1080, "1920x1080 (1080p)"},
                {1440, "2560x1440 (1440p)"},
                {2160, "3840x2160 (2160p)"},
            };
            const uint32_t out_h = std::max(app::Output().height, 1u);
            auto percent_for_height = [out_h](uint32_t res_h) -> uint32_t {
                return std::max(1u, static_cast<uint32_t>((uint64_t(res_h) * 100u + out_h / 2) / out_h));
            };
            char res_preview[48];
            const char* res_label = nullptr;
            for (const RenderResOption& opt : kRenderResOptions) {
                if (s.render_percent == percent_for_height(opt.height)) {
                    res_label = opt.label;
                    break;
                }
            }
            if (!res_label) {
                const uint32_t cur_h = std::max(1u, (out_h * s.render_percent + 50u) / 100u);
                std::snprintf(res_preview, sizeof(res_preview), "Custom (%up, %u%%)", cur_h, s.render_percent);
                res_label = res_preview;
            }
            if (ImGui::BeginCombo("Render Resolution", res_label)) {
                for (const RenderResOption& opt : kRenderResOptions) {
                    const uint32_t pct = percent_for_height(opt.height);
                    const bool selected = s.render_percent == pct;
                    if (ImGui::Selectable(opt.label, selected)) {
                        s.render_percent = pct;
                        changed = true;
                    }
                    if (selected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            if (ImGui::Checkbox("VSync", &s.vsync)) changed = true;
            struct FpsCapOption {
                uint32_t value;
                const char* label;
            };
            static constexpr FpsCapOption kFpsCapOptions[] = {
                {0, "Unlimited"},
                {app::kFpsCapRefresh, "Display Refresh"},
                {30, "30 FPS"},
                {60, "60 FPS"},
                {90, "90 FPS"},
                {120, "120 FPS"},
                {144, "144 FPS"},
                {165, "165 FPS"},
                {240, "240 FPS"},
            };
            char cap_preview[32];
            const char* cap_label = nullptr;
            for (const FpsCapOption& opt : kFpsCapOptions) {
                if (s.fps_cap == opt.value) {
                    cap_label = opt.label;
                    break;
                }
            }
            if (!cap_label) {
                std::snprintf(cap_preview, sizeof(cap_preview), "Custom (%u FPS)", s.fps_cap);
                cap_label = cap_preview;
            }
            if (ImGui::BeginCombo("FPS Cap", cap_label)) {
                for (const FpsCapOption& opt : kFpsCapOptions) {
                    const bool selected = s.fps_cap == opt.value;
                    if (ImGui::Selectable(opt.label, selected)) {
                        s.fps_cap = opt.value;
                        changed = true;
                    }
                    if (selected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            if (ImGui::Checkbox("Pause on Focus Loss", &s.pause_on_focus_loss)) changed = true;

            ImGui::Separator();
            const app::HdrInfo hdr = app::GetHdrInfo();
            if (ImGui::Checkbox("HDR10 Output", &s.hdr)) changed = true;
            ImGui::SameLine();
            if (hdr.active) {
                if (hdr.display_max_nits > 0.0f) {
                    ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.45f, 1.0f), "(Active - Display Max: %.0f nits)",
                                       hdr.display_max_nits);
                } else {
                    ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.45f, 1.0f), "(Active)");
                }
            } else if (!s.hdr) {
                ImGui::TextDisabled("(Disabled)");
            } else {
                ImGui::TextDisabled("(Inactive - Enable Windows HDR)");
            }

            int peak = static_cast<int>(s.hdr_peak_nits);
            if (ImGui::SliderInt("HDR Peak Brightness (nits)", &peak, 300, 4000)) {
                s.hdr_peak_nits = static_cast<uint32_t>(peak);
                changed = true;
            }
            int paper = static_cast<int>(s.hdr_paper_white);
            if (ImGui::SliderInt("HDR Paper White (nits)", &paper, 80, 500)) {
                s.hdr_paper_white = static_cast<uint32_t>(paper);
                changed = true;
            }

            ImGui::Separator();
            bool perf = gpu::g_perf_overlay.load(std::memory_order_relaxed);
            if (ImGui::Checkbox("Performance Profiler Overlay (+ Log)", &perf)) {
                gpu::g_perf_overlay.store(perf, std::memory_order_relaxed);
            }
        }

        if (mouse_changed) {
            ApplyInputSettings(in);
            changed = true;
        }
        if (display_changed) app::ApplyDisplay();

        if (ImGui::CollapsingHeader("Profile & Network")) {
            char tag[16]{};
            std::strncpy(tag, s.gamertag.c_str(), sizeof(tag) - 1);
            if (ImGui::InputText("Gamertag", tag, sizeof(tag))) {
                s.gamertag = tag;
                changed = true;
            }
            if (ImGui::Checkbox("Spoof Xbox LIVE Sign-In", &s.live_signin)) changed = true;
            char join[64]{};
            std::strncpy(join, s.join_ip.c_str(), sizeof(join) - 1);
            if (ImGui::InputText("System Link Join IP", join, sizeof(join))) {
                s.join_ip = join;
                changed = true;
            }
            char lan[64]{};
            std::strncpy(lan, s.lan_ip.c_str(), sizeof(lan) - 1);
            if (ImGui::InputText("LAN IP Override (restart)", lan, sizeof(lan))) {
                s.lan_ip = lan;
                changed = true;
            }
        }

        if (changed) app::Save();

        if (ImGui::CollapsingHeader("PC Controls Reference", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::BeginTable("ControlsTable", 2,
                                  ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("Input");
                ImGui::TableSetupColumn("Action (Xbox 360 Mapping)");
                ImGui::TableHeadersRow();

                constexpr const char* kRows[][2] = {
                    {"W / A / S / D", "Move (Left Stick)"},
                    {"Mouse", "Aim / Look (Right Stick)"},
                    {"Left Click", "Shoot (Right Trigger)"},
                    {"Right Click", "Focus / Scope Mode (Left Trigger)"},
                    {"Middle Click / V", "Adjust Scope / Hold Breath (R3)"},
                    {"E / Space / Enter", "Perform Action / Clamber / Confirm (A)"},
                    {"C / Ctrl / Backspace", "Change Stance / Back (B)"},
                    {"R", "Reload Weapon (X)"},
                    {"Q / Mouse Wheel", "Select Previous Weapon (Y)"},
                    {"Shift", "Sprint (L3)"},
                    {"Alt / Z / Mouse4", "Lean (LB)"},
                    {"F / Mouse5", "Toggle Leader Chat / Medic (RB)"},
                    {"1 / Left Arrow", "Primary Weapon / Left (D-Pad Left)"},
                    {"2 / Right Arrow", "Secondary Weapon / Right (D-Pad Right)"},
                    {"3 / N / Up Arrow", "NVG / Equipment / Up (D-Pad Up)"},
                    {"4 / G / Down Arrow", "Select Grenade / Down (D-Pad Down)"},
                    {"Esc / P", "Pause / Start (Start)"},
                    {"Tab", "Intel Map / Scoreboard (Back)"},
                    {"T", "Voice Push-to-Talk"},
                    {"F9", "Toggle Mouse Capture"},
                    {"F10", "Toggle This Overlay"},
                };
                for (const auto& row : kRows) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted(row[0]);
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted(row[1]);
                }
                ImGui::EndTable();
            }
        }

        if (ImGui::CollapsingHeader("Achievements")) {
            size_t unlocked_count = 0;
            uint32_t earned_g = 0;
            uint32_t total_g = 0;
            for (const xam::Achievement& a : g_achievements) {
                total_g += a.gamerscore;
                if (a.unlocked) {
                    ++unlocked_count;
                    earned_g += a.gamerscore;
                }
            }
            ImGui::Text("Unlocked: %zu / %zu  |  Gamerscore: %u / %u G", unlocked_count, g_achievements.size(),
                        earned_g, total_g);
            if (ImGui::BeginChild("AchievementsList", ImVec2(0.0f, 220.0f), ImGuiChildFlags_Border)) {
                if (ImGui::BeginTable("AchievementsTable", 4,
                                      ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                    ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthFixed, 44.0f);
                    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.35f);
                    ImGui::TableSetupColumn("G", ImGuiTableColumnFlags_WidthFixed, 36.0f);
                    ImGui::TableSetupColumn("Description", ImGuiTableColumnFlags_WidthStretch, 0.65f);
                    ImGui::TableHeadersRow();
                    for (const xam::Achievement& a : g_achievements) {
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted(a.unlocked ? "[X]" : "[ ]");
                        ImGui::TableSetColumnIndex(1);
                        ImGui::TextUnformatted(a.name.c_str());
                        ImGui::TableSetColumnIndex(2);
                        ImGui::Text("%u", a.gamerscore);
                        ImGui::TableSetColumnIndex(3);
                        const std::string& desc =
                            (!a.unlocked && !a.locked_description.empty()) ? a.locked_description : a.description;
                        ImGui::TextWrapped("%s", desc.c_str());
                    }
                    ImGui::EndTable();
                }
            }
            ImGui::EndChild();
        }
    }
    ImGui::End();

    if (!open && IsMenuOpen()) {
        ToggleMenu();
        if (SnapshotInputSettings().mouse_capture) SetMouseCapture(true);
    }
}

}  // namespace aarmy
