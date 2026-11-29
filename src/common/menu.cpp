#include "common/menu.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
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
std::atomic<bool> g_console_open{false};
std::atomic<bool> g_show_fps{false};
std::atomic<bool> g_show_frame_counter{false};
std::atomic<uint64_t> g_frame_counter{0};

std::mutex g_console_mutex;
std::deque<std::string> g_console_lines;
std::vector<std::string> g_pending_commands;
std::vector<std::string> g_cmd_history;
int g_history_pos = -1;
bool g_console_scroll_bottom = false;
bool g_console_focus_input = false;
char g_console_input[512]{};

int ConsoleInputCallback(ImGuiInputTextCallbackData* data) {
    if (data->EventFlag == ImGuiInputTextFlags_CallbackHistory) {
        const int prev_pos = g_history_pos;
        if (data->EventKey == ImGuiKey_UpArrow) {
            if (g_history_pos == -1 && !g_cmd_history.empty()) {
                g_history_pos = static_cast<int>(g_cmd_history.size()) - 1;
            } else if (g_history_pos > 0) {
                --g_history_pos;
            }
        } else if (data->EventKey == ImGuiKey_DownArrow) {
            if (g_history_pos != -1) {
                if (++g_history_pos >= static_cast<int>(g_cmd_history.size())) {
                    g_history_pos = -1;
                }
            }
        }
        if (prev_pos != g_history_pos) {
            const char* text = (g_history_pos >= 0) ? g_cmd_history[g_history_pos].c_str() : "";
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, text);
        }
    }
    return 0;
}

void DrawConsole() {
    if (!g_console_open.load(std::memory_order_relaxed)) return;

    ImGui::SetNextWindowSize(ImVec2(720.0f, 380.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(24.0f, 24.0f), ImGuiCond_FirstUseEver);
    bool open = true;
    if (ImGui::Begin("Developer Console (F2)", &open)) {
        if (ImGui::Button("Clear")) {
            std::lock_guard lock(g_console_mutex);
            g_console_lines.clear();
        }
        ImGui::SameLine();
        if (ImGui::Button("Listcmds")) {
            AppendConsoleLine("> listcmds");
            std::lock_guard lock(g_console_mutex);
            g_pending_commands.emplace_back("listcmds");
        }
        ImGui::SameLine();
        if (ImGui::Button("Listvars")) {
            AppendConsoleLine("> listvars");
            std::lock_guard lock(g_console_mutex);
            g_pending_commands.emplace_back("listvars");
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(Up/Down history, F2 close)");
        ImGui::Separator();

        const float footer_h = ImGui::GetStyle().ItemSpacing.y + ImGui::GetFrameHeightWithSpacing();
        if (ImGui::BeginChild("ConsoleScroll", ImVec2(0.0f, -footer_h), ImGuiChildFlags_Borders,
                              ImGuiWindowFlags_HorizontalScrollbar)) {
            std::lock_guard lock(g_console_mutex);
            for (const std::string& line : g_console_lines) {
                if (!line.empty() && line[0] == '>') {
                    ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.45f, 1.0f), "%s", line.c_str());
                } else {
                    ImGui::TextUnformatted(line.c_str());
                }
            }
            if (g_console_scroll_bottom || ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
                ImGui::SetScrollHereY(1.0f);
                g_console_scroll_bottom = false;
            }
        }
        ImGui::EndChild();

        ImGui::Separator();
        if (g_console_focus_input) {
            ImGui::SetKeyboardFocusHere();
            g_console_focus_input = false;
        }
        ImGui::PushItemWidth(-1.0f);
        constexpr ImGuiInputTextFlags kInputFlags =
            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory;
        if (ImGui::InputText("##ConsoleInput", g_console_input, sizeof(g_console_input), kInputFlags,
                             ConsoleInputCallback)) {
            std::string cmd(g_console_input);
            const size_t first = cmd.find_first_not_of(" \t\r\n");
            if (first != std::string::npos) {
                const size_t last = cmd.find_last_not_of(" \t\r\n");
                cmd = cmd.substr(first, last - first + 1);
                AppendConsoleLine(("> " + cmd).c_str());
                auto handle_host_counter = [&](const char* name, std::atomic<bool>& flag) -> bool {
                    const size_t nlen = std::strlen(name);
                    if (cmd.size() < nlen) return false;
                    for (size_t i = 0; i < nlen; ++i) {
                        char a = cmd[i];
                        char b = name[i];
                        if (a >= 'A' && a <= 'Z') a |= 0x20;
                        if (b >= 'A' && b <= 'Z') b |= 0x20;
                        if (a != b) return false;
                    }
                    if (cmd.size() == nlen) {
                        const bool next = !flag.load(std::memory_order_relaxed);
                        flag.store(next, std::memory_order_relaxed);
                        AppendConsoleLine(next ? "  = 1" : "  = 0");
                        return true;
                    }
                    if (cmd[nlen] != ' ' && cmd[nlen] != '\t' && cmd[nlen] != '=') return false;
                    const size_t vpos = cmd.find_first_not_of(" \t=", nlen);
                    if (vpos == std::string::npos) return true;
                    const char c = cmd[vpos];
                    const bool val = (c != '0' && c != 'f' && c != 'F');
                    flag.store(val, std::memory_order_relaxed);
                    AppendConsoleLine(val ? "  = 1" : "  = 0");
                    return true;
                };
                if (!handle_host_counter("showframerate", g_show_fps) &&
                    !handle_host_counter("showframecounter", g_show_frame_counter)) {
                    std::lock_guard lock(g_console_mutex);
                    g_pending_commands.push_back(cmd);
                }
                if (g_cmd_history.empty() || g_cmd_history.back() != cmd) {
                    g_cmd_history.push_back(std::move(cmd));
                }
                g_history_pos = -1;
            }
            g_console_input[0] = '\0';
            g_console_focus_input = true;
        }
        ImGui::PopItemWidth();
    }
    ImGui::End();

    if (!open && IsConsoleOpen()) {
        ToggleConsole();
        if (!IsMenuOpen() && SnapshotInputSettings().mouse_capture) SetMouseCapture(true);
    }
}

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

bool IsConsoleOpen() { return g_console_open.load(std::memory_order_relaxed); }

void ToggleConsole() {
    const bool next = !g_console_open.load(std::memory_order_relaxed);
    g_console_open.store(next, std::memory_order_relaxed);
    if (next) g_console_focus_input = true;
}

void AppendConsoleLine(const char* line) {
    if (!line || !*line) return;
    std::lock_guard lock(g_console_mutex);
    g_console_lines.emplace_back(line);
    while (g_console_lines.size() > 500) g_console_lines.pop_front();
    g_console_scroll_bottom = true;
}

std::vector<std::string> TakePendingConsoleCommands() {
    std::lock_guard lock(g_console_mutex);
    std::vector<std::string> out;
    out.swap(g_pending_commands);
    return out;
}

void SetDebugCounters(bool show_fps, bool show_frame_counter) {
    g_show_fps.store(show_fps, std::memory_order_relaxed);
    g_show_frame_counter.store(show_frame_counter, std::memory_order_relaxed);
}

void DrawDebugCounters(double fps) {
    const uint64_t frame = g_frame_counter.fetch_add(1, std::memory_order_relaxed) + 1;
    const bool show_fps = g_show_fps.load(std::memory_order_relaxed);
    const bool show_fc = g_show_frame_counter.load(std::memory_order_relaxed);
    if ((!show_fps && !show_fc) || gpu::g_perf_overlay.load(std::memory_order_relaxed)) return;

    const ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 16.0f, 12.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.68f);
    constexpr ImGuiWindowFlags kHudFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                           ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                           ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin("##DebugCounters", nullptr, kHudFlags)) {
        if (show_fps) ImGui::Text("FPS: %.1f (%.2f ms)", fps, fps > 0.0 ? 1000.0 / fps : 0.0);
        if (show_fc) ImGui::Text("Frame: %llu", static_cast<unsigned long long>(frame));
    }
    ImGui::End();
}

void DrawUi(double fps) {
    DrawAchievementToasts();
    DrawPerfOverlay();
    DrawDebugCounters(fps);
    DrawConsole();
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
            float sens = static_cast<float>(in.mouse_sensitivity) / 100.0f;
            if (ImGui::SliderFloat("Mouse Sensitivity", &sens, 0.01f, 3.00f, "%.2f")) {
                in.mouse_sensitivity = static_cast<uint32_t>(std::lround(std::clamp(sens, 0.01f, 3.00f) * 100.0f));
                mouse_changed = true;
            }
            float ads = static_cast<float>(in.mouse_ads_sensitivity) / 100.0f;
            if (ImGui::SliderFloat("ADS Sensitivity", &ads, 0.01f, 3.00f, "%.2f")) {
                in.mouse_ads_sensitivity = static_cast<uint32_t>(std::lround(std::clamp(ads, 0.01f, 3.00f) * 100.0f));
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
            struct OutputResOption {
                uint32_t w;
                uint32_t h;
                const char* label;
            };
            static constexpr OutputResOption kOutputResOptions[] = {
                {0, 0, "Desktop (Auto)"},
                {1280, 720, "1280x720 (720p)"},
                {1920, 1080, "1920x1080 (1080p)"},
                {2560, 1440, "2560x1440 (1440p)"},
                {3840, 2160, "3840x2160 (2160p)"},
            };
            char out_preview[48];
            const char* out_label = nullptr;
            for (const OutputResOption& opt : kOutputResOptions) {
                if (s.width == opt.w && s.height == opt.h) {
                    out_label = opt.label;
                    break;
                }
            }
            if (!out_label) {
                std::snprintf(out_preview, sizeof(out_preview), "Custom (%ux%u)", s.width, s.height);
                out_label = out_preview;
            }
            ImGui::BeginDisabled(s.display_mode == app::DisplayMode::Borderless);
            if (ImGui::BeginCombo("Output Resolution", out_label)) {
                for (const OutputResOption& opt : kOutputResOptions) {
                    const bool selected = s.width == opt.w && s.height == opt.h;
                    if (ImGui::Selectable(opt.label, selected)) {
                        s.width = opt.w;
                        s.height = opt.h;
                        changed = true;
                        display_changed = true;
                    }
                    if (selected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            ImGui::EndDisabled();
            if (ImGui::BeginCombo("Renderer", app::RendererName(s.renderer))) {
                const app::Renderer def = app::DefaultRenderer();
                char auto_label[48];
                std::snprintf(auto_label, sizeof(auto_label), "Auto (%s)", app::RendererName(def));
                if (ImGui::Selectable(auto_label, false)) {
                    s.renderer = def;
                    changed = true;
                }
                ImGui::Separator();
                constexpr app::Renderer kRendererOptions[] = {app::Renderer::D3D12, app::Renderer::D3D11,
                                                              app::Renderer::Vulkan};
                for (app::Renderer r : kRendererOptions) {
                    const bool supported = gpu::Supported(r);
                    const bool selected = s.renderer == r;
                    ImGui::BeginDisabled(!supported);
                    char label[48];
                    std::snprintf(label, sizeof(label), "%s%s", app::RendererName(r),
                                  supported ? "" : " (Unsupported)");
                    if (ImGui::Selectable(label, selected)) {
                        s.renderer = r;
                        changed = true;
                    }
                    if (selected) ImGui::SetItemDefaultFocus();
                    ImGui::EndDisabled();
                }
                ImGui::EndCombo();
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
            changed |= ImGui::Checkbox("AMD FSR 1.02", &s.fsr);
            ImGui::BeginDisabled(!s.fsr);
            int sharp = static_cast<int>(std::min(s.fsr_sharpness, 120u));
            if (ImGui::SliderInt("FSR Sharpness", &sharp, 0, 120, "%d%%")) {
                s.fsr_sharpness = static_cast<uint32_t>(sharp);
                changed = true;
            }
            ImGui::EndDisabled();
            changed |= ImGui::Checkbox("Motion Blur", &s.motion_blur);
            ImGui::BeginDisabled(!s.motion_blur);
            int mb_str = static_cast<int>(std::min(s.motion_blur_strength, 100u));
            if (ImGui::SliderInt("Motion Blur Strength", &mb_str, 0, 100, "%d%%")) {
                s.motion_blur_strength = static_cast<uint32_t>(mb_str);
                changed = true;
            }
            ImGui::EndDisabled();
            changed |= ImGui::Checkbox("ADS Depth of Field", &s.dof);
            ImGui::BeginDisabled(!s.dof);
            int dof_str = static_cast<int>(std::min(s.dof_strength, 100u));
            if (ImGui::SliderInt("DoF Strength", &dof_str, 0, 100, "%d%%")) {
                s.dof_strength = static_cast<uint32_t>(dof_str);
                changed = true;
            }
            ImGui::EndDisabled();
            struct IntOption {
                uint32_t value;
                const char* label;
            };
            static constexpr IntOption kMsaaOptions[] = {
                {0, "Off"},
                {2, "2x"},
                {4, "4x"},
                {8, "8x"},
            };
            char msaa_preview[24];
            const char* msaa_label = nullptr;
            for (const IntOption& opt : kMsaaOptions) {
                if (s.msaa == opt.value) {
                    msaa_label = opt.label;
                    break;
                }
            }
            if (!msaa_label) {
                std::snprintf(msaa_preview, sizeof(msaa_preview), "%ux", s.msaa);
                msaa_label = msaa_preview;
            }
            if (ImGui::BeginCombo("MSAA", msaa_label)) {
                for (const IntOption& opt : kMsaaOptions) {
                    const bool selected = s.msaa == opt.value;
                    if (ImGui::Selectable(opt.label, selected)) {
                        s.msaa = opt.value;
                        changed = true;
                    }
                    if (selected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            static constexpr IntOption kAnisoOptions[] = {
                {0, "Off"},
                {2, "2x"},
                {4, "4x"},
                {8, "8x"},
                {16, "16x"},
            };
            char aniso_preview[24];
            const char* aniso_label = nullptr;
            for (const IntOption& opt : kAnisoOptions) {
                if (s.aniso == opt.value) {
                    aniso_label = opt.label;
                    break;
                }
            }
            if (!aniso_label) {
                std::snprintf(aniso_preview, sizeof(aniso_preview), "%ux", s.aniso);
                aniso_label = aniso_preview;
            }
            if (ImGui::BeginCombo("Anisotropic Filtering", aniso_label)) {
                for (const IntOption& opt : kAnisoOptions) {
                    const bool selected = s.aniso == opt.value;
                    if (ImGui::Selectable(opt.label, selected)) {
                        s.aniso = opt.value;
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
            if (ImGui::Checkbox("Async Shaders", &s.async_shaders)) changed = true;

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
                    {"Mouse", "Aim / View (Right Stick)"},
                    {"Left Click", "Shoot (Right Trigger)"},
                    {"Right Click", "Focus / Scope (Left Trigger)"},
                    {"Middle Click / V", "Adjust Scope (R3)"},
                    {"Q / E", "Lean Left / Right (LB + Stick)"},
                    {"Alt / Mouse4", "Lean Modifier (LB)"},
                    {"C / X / Ctrl", "Change Stance (RB)"},
                    {"F / Space", "Perform Action (Y)"},
                    {"R / Enter", "Reload Weapon / Accept (A)"},
                    {"Mouse Wheel / Z / Backspace", "Select Previous Weapon / Cancel (B)"},
                    {"H / Mouse5", "Toggle Leader Chat (X)"},
                    {"Shift", "Sprint (L3)"},
                    {"1 / Up Arrow", "Select Primary / Up (D-Pad Up)"},
                    {"2 / Down Arrow", "Select Secondary / Down (D-Pad Down)"},
                    {"3 / Left Arrow", "Select Grenade / Left (D-Pad Left)"},
                    {"4 / G / Right Arrow", "Select Grenade / Right (D-Pad Right)"},
                    {"Esc / P", "Menu / Pause (Start)"},
                    {"Tab", "Intel Map (Back)"},
                    {"T", "Voice Push-to-Talk"},
                    {"F2", "Toggle Developer Console"},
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
            if (ImGui::BeginChild("AchievementsList", ImVec2(0.0f, 220.0f), ImGuiChildFlags_Borders)) {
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
        if (!IsConsoleOpen() && SnapshotInputSettings().mouse_capture) SetMouseCapture(true);
    }
}

}  // namespace aarmy
