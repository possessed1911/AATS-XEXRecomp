#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <utility>
#include <vector>

#include <imgui.h>

#include "app/app.h"
#include "common/input.h"
#include "common/menu.h"
#include "core/input.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/xaudio.h"

namespace aarmy {

namespace {

constexpr UINT kSetCaptureMsg = WM_APP + 20;

enum MouseButtonBit : uint32_t {
    kMouseLeft = 1u << 0,
    kMouseRight = 1u << 1,
    kMouseMiddle = 1u << 2,
    kMouseX1 = 1u << 3,
    kMouseX2 = 1u << 4,
};

using Clock = std::chrono::steady_clock;

std::mutex g_settings_lock;
InputSettings g_settings;
HWND g_hwnd = nullptr;

// Window-thread-only cursor state
bool g_cursor_hidden = false;
bool g_swallow_lmb_until_up = false;

std::atomic<bool> g_captured{false};
std::atomic<uint32_t> g_mouse_buttons{0};

std::mutex g_raw_lock;
int64_t g_raw_dx = 0;
int64_t g_raw_dy = 0;
Clock::time_point g_last_sample = Clock::now();
Clock::time_point g_last_move{};
Clock::time_point g_wheel_pulse_until{};
int16_t g_stick_rx = 0;
int16_t g_stick_ry = 0;

// Writable .data turn-speed globals in default.xex (verified via sentinels in ImageLoaded)
constexpr uint32_t kTurnCurveExpAddr = 0x82A04FE8u;
constexpr uint32_t kTurnTableAddr = 0x82A04FECu;
constexpr uint32_t kTurnAccelTableAddr = 0x82A14BA0u;
constexpr uint32_t kYawScaleAddr = 0x82A17114u;
constexpr uint32_t kPitchScaleAddr = 0x82A17118u;

std::mutex g_turn_lock;
bool g_turn_table_ready = false;
bool g_accel_table_ready = false;
bool g_turn_mouse_mode = false;
uint32_t g_turn_applied_ads = 0;
uint32_t g_stock_exp = 2;
uint32_t g_stock_pitch_scale = 0x3F000000u;
std::array<uint32_t, 28> g_stock_table{};
std::array<uint32_t, 7> g_stock_accel_table{};
std::atomic<bool> g_mouse_curve_active{false};

void WriteGuestFloat(uint32_t va, float v) { kernel::AtomicStore32(va, std::bit_cast<uint32_t>(v)); }

void WriteTurnTableLocked(bool mouse_mode, uint32_t ads_percent) {
    if (!g_turn_table_ready || !kernel::g_base) return;
    ads_percent = std::clamp(ads_percent, 1u, 300u);
    if (mouse_mode == g_turn_mouse_mode && (!mouse_mode || ads_percent == g_turn_applied_ads)) return;
    if (!mouse_mode) {
        kernel::AtomicStore32(kPitchScaleAddr, g_stock_pitch_scale);
        for (uint32_t i = 0; i < 28; i++) kernel::AtomicStore32(kTurnTableAddr + i * 4, g_stock_table[i]);
        if (g_accel_table_ready) {
            for (uint32_t i = 0; i < 7; i++) kernel::AtomicStore32(kTurnAccelTableAddr + i * 4, g_stock_accel_table[i]);
        }
        kernel::AtomicStore32(kTurnCurveExpAddr, g_stock_exp);
        g_turn_mouse_mode = false;
        g_mouse_curve_active.store(false, std::memory_order_release);
        return;
    }
    constexpr float kMouseMin[7] = {0.02f, 0.02f, 0.015f, 0.012f, 0.010f, 0.006f, 0.004f};
    constexpr float kMouseMax[7] = {6.00f, 6.00f, 4.50f, 3.20f, 2.40f, 1.40f, 0.90f};
    WriteGuestFloat(kPitchScaleAddr, 1.0f);
    const float ads_scale = float(ads_percent) / 100.0f;
    for (uint32_t i = 0; i < 7; i++) {
        const float scale = (i >= 2) ? ads_scale : 1.0f;
        const float mn = kMouseMin[i] * scale;
        const float mx = kMouseMax[i] * scale;
        WriteGuestFloat(kTurnTableAddr + i * 4, mn);
        WriteGuestFloat(kTurnTableAddr + (7 + i) * 4, mx);
        WriteGuestFloat(kTurnTableAddr + (14 + i) * 4, mn);
        WriteGuestFloat(kTurnTableAddr + (21 + i) * 4, mx);
    }
    // Disable the thumbstick angular-acceleration ramp in mouse mode so micro-gaps between
    // mouse packets at >120 FPS do not collapse ADS turn rates to max_accel * dt.
    if (g_accel_table_ready) {
        for (uint32_t i = 0; i < 7; i++) WriteGuestFloat(kTurnAccelTableAddr + i * 4, 1000000.0f);
    }
    kernel::AtomicStore32(kTurnCurveExpAddr, 1u);
    g_turn_mouse_mode = true;
    g_turn_applied_ads = ads_percent;
    g_mouse_curve_active.store(true, std::memory_order_release);
}

void ApplyTurnTable(bool mouse_mode, uint32_t ads_percent) {
    std::lock_guard lock(g_turn_lock);
    WriteTurnTableLocked(mouse_mode, ads_percent);
}

void RefreshTurnTableAdsIfMouse(uint32_t ads_percent) {
    std::lock_guard lock(g_turn_lock);
    if (g_turn_mouse_mode) WriteTurnTableLocked(true, ads_percent);
}

// Exact inverse of AATS's two-stage per-axis right-stick deadzone:
//   1) 0x8253E2B0: f = (|raw| - 7864) / 24903.0f
//   2) 0x8253EFC0 + 0x8215CB98: i = trunc(f * 100), u = clamp((i - 23) / 57.0f, 0, 1)
// Maps normalized velocity in [-1, 1] directly onto i in [24..80] per axis.
int16_t AxisToRightStick(float norm_vel, float extra_floor) {
    float a = std::fabs(norm_vel);
    if (a < 1e-6f) return 0;
    if (g_mouse_curve_active.load(std::memory_order_relaxed)) {
        // Aim hooks in src/game/hooks.cpp bypass both internal deadzones and accumulate fractional steps,
        // so map normalized velocity linearly over the full int16 stick range.
        float u = std::clamp(extra_floor + (1.0f - extra_floor) * std::min(a, 1.0f), 0.0f, 1.0f);
        int16_t mag = static_cast<int16_t>(std::clamp(std::lround(u * 32767.0f), 0l, 32767l));
        return norm_vel >= 0.0f ? mag : static_cast<int16_t>(-mag);
    }
    float u = std::clamp(extra_floor + (1.0f - extra_floor) * std::min(a, 1.0f), 1.0f / 57.0f, 1.0f);
    float f = std::clamp((23.0f + u * 57.0f + 0.5f) / 100.0f, 0.245f, 0.810f);
    float raw = 7864.0f + f * 24903.0f;
    int16_t mag = static_cast<int16_t>(std::clamp(std::lround(raw), 0l, 32767l));
    return norm_vel >= 0.0f ? mag : static_cast<int16_t>(-mag);
}

std::atomic<uint8_t> g_key_down[256]{};

void ClearInputState() {
    g_mouse_buttons.store(0, std::memory_order_relaxed);
    for (auto& k : g_key_down) k.store(0, std::memory_order_relaxed);
    g_swallow_lmb_until_up = false;
    std::lock_guard lock(g_raw_lock);
    g_raw_dx = 0;
    g_raw_dy = 0;
    g_last_move = {};
    g_wheel_pulse_until = {};
    g_stick_rx = 0;
    g_stick_ry = 0;
}

void UpdateClipRect() {
    if (!g_hwnd || !g_captured.load(std::memory_order_relaxed)) return;
    RECT client{};
    if (!GetClientRect(g_hwnd, &client)) return;
    POINT tl{client.left, client.top};
    POINT br{client.right, client.bottom};
    if (!ClientToScreen(g_hwnd, &tl) || !ClientToScreen(g_hwnd, &br)) return;
    if (br.x <= tl.x || br.y <= tl.y) return;
    RECT clip{tl.x, tl.y, br.x, br.y};
    ClipCursor(&clip);
}

void SetCursorHidden(bool hide) {
    if (hide == g_cursor_hidden) return;
    if (hide) {
        while (ShowCursor(FALSE) >= 0) {
        }
    } else {
        while (ShowCursor(TRUE) < 0) {
        }
    }
    g_cursor_hidden = hide;
}

bool KeyDown(int vk) { return g_key_down[vk & 0xFF].load(std::memory_order_relaxed) != 0; }

bool IsWindowActive() { return g_hwnd && GetForegroundWindow() == g_hwnd && !IsIconic(g_hwnd); }

}  // namespace

InputSettings& GetInputSettings() { return g_settings; }

InputSettings SnapshotInputSettings() {
    std::lock_guard lock(g_settings_lock);
    return g_settings;
}

void ApplyInputSettings(const InputSettings& next) {
    std::lock_guard lock(g_settings_lock);
    g_settings = next;
}

void ImageLoaded() {
    if (kernel::g_base && kernel::R8(0x82A2DF14u) == 127u && kernel::R32(0x82A2DF14u + 4) == 0x82837690u &&
        kernel::R32(0x82A2DF14u + 8) == 0x82837768u) {
        xaudio::RegisterEffect(127u, 0x82837768u);
        LOGR("xaudio: registered XHV headset mixer effect 127");
    }
    const InputSettings s = SnapshotInputSettings();
    std::lock_guard lock(g_turn_lock);
    if (!kernel::g_base) return;
    if (kernel::R32(kTurnCurveExpAddr) != 2u || kernel::R32(kTurnTableAddr + 7 * 4) != 0x40E00000u ||
        kernel::R32(kYawScaleAddr) != 0x3F800000u || kernel::R32(kPitchScaleAddr) != 0x3F000000u) {
        return;
    }
    g_stock_exp = kernel::R32(kTurnCurveExpAddr);
    g_stock_pitch_scale = kernel::R32(kPitchScaleAddr);
    for (uint32_t i = 0; i < 28; i++) g_stock_table[i] = kernel::R32(kTurnTableAddr + i * 4);
    g_turn_table_ready = true;
    if (kernel::R32(kTurnAccelTableAddr) == 0x40E00000u &&
        kernel::R32(kTurnAccelTableAddr + 4) == 0x40A00000u &&
        kernel::R32(kTurnAccelTableAddr + 8) == 0x3FC00000u) {
        for (uint32_t i = 0; i < 7; i++) g_stock_accel_table[i] = kernel::R32(kTurnAccelTableAddr + i * 4);
        g_accel_table_ready = true;
    }
    LOGR("input: detected turn-speed table at %08X, PC mouse curve enabled", kTurnCurveExpAddr);
    if (s.mouse_capture) WriteTurnTableLocked(true, s.mouse_ads_sensitivity);
}

inline bool IsOverlayOpen() { return IsMenuOpen() || IsConsoleOpen(); }

bool IsMouseCaptured() { return g_captured.load(std::memory_order_relaxed); }

bool IsMouseCurveActive() { return g_mouse_curve_active.load(std::memory_order_acquire); }

void SetMouseCapture(bool capture) {
    if (g_hwnd && GetCurrentThreadId() != GetWindowThreadProcessId(g_hwnd, nullptr)) {
        PostMessageW(g_hwnd, kSetCaptureMsg, capture ? 1 : 0, 0);
        return;
    }
    if (capture && (!g_hwnd || IsOverlayOpen() || GetForegroundWindow() != g_hwnd || IsIconic(g_hwnd))) {
        capture = false;
    }
    if (capture) {
        g_captured.store(true, std::memory_order_relaxed);
        g_mouse_buttons.store(0, std::memory_order_relaxed);
        UpdateClipRect();
        SetCursorHidden(true);
        std::lock_guard lock(g_raw_lock);
        g_raw_dx = 0;
        g_raw_dy = 0;
        g_last_sample = Clock::now();
        g_last_move = {};
        g_wheel_pulse_until = {};
    } else {
        g_captured.store(false, std::memory_order_relaxed);
        ClipCursor(nullptr);
        SetCursorHidden(false);
        ClearInputState();
    }
}

void WindowUp(void* hwnd) {
    g_hwnd = static_cast<HWND>(hwnd);
    if (!g_hwnd) return;
    RAWINPUTDEVICE rid{};
    rid.usUsagePage = 0x01;  // Generic Desktop
    rid.usUsage = 0x02;      // Mouse
    rid.dwFlags = 0;
    rid.hwndTarget = g_hwnd;
    if (!RegisterRawInputDevices(&rid, 1, sizeof(rid))) {
        LOGE("input: RegisterRawInputDevices failed (%lu)", GetLastError());
    }
    if (SnapshotInputSettings().mouse_capture && !IsOverlayOpen() && GetForegroundWindow() == g_hwnd) {
        SetMouseCapture(true);
    }
}

bool HandleMessage(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    (void)hwnd;
    switch (msg) {
        case WM_SYSKEYDOWN:
        case WM_KEYDOWN: {
            if (wp < 256) g_key_down[wp].store(1, std::memory_order_relaxed);
            bool repeat = (lp & (1ll << 30)) != 0;
            if (wp == VK_F2) {
                if (!repeat) {
                    ToggleConsole();
                    if (IsOverlayOpen()) {
                        SetMouseCapture(false);
                    } else if (SnapshotInputSettings().mouse_capture && IsWindowActive()) {
                        SetMouseCapture(true);
                    }
                }
                if (result) *result = 0;
                return true;
            }
            if (wp == VK_F10) {
                if (!repeat) {
                    ToggleMenu();
                    if (IsOverlayOpen()) {
                        SetMouseCapture(false);
                    } else if (SnapshotInputSettings().mouse_capture && IsWindowActive()) {
                        SetMouseCapture(true);
                    }
                }
                if (result) *result = 0;
                return true;
            }
            if (msg == WM_KEYDOWN && wp == VK_F9) {
                if (!repeat && !IsOverlayOpen()) {
                    SetMouseCapture(!IsMouseCaptured());
                }
                if (result) *result = 0;
                return true;
            }
            if (msg == WM_SYSKEYDOWN) {
                if (wp == VK_F4) return false;
                if (wp == VK_MENU && !IsOverlayOpen()) {
                    if (result) *result = 0;
                    return true;
                }
            }
            return false;
        }
        case WM_KEYUP:
            if (wp < 256) g_key_down[wp].store(0, std::memory_order_relaxed);
            return false;
        case WM_SYSKEYUP:
            if (wp < 256) g_key_down[wp].store(0, std::memory_order_relaxed);
            if (wp == VK_F4) return false;
            if (wp == VK_F2 || wp == VK_F10 || (wp == VK_MENU && !IsOverlayOpen())) {
                if (result) *result = 0;
                return true;
            }
            return false;
        case kSetCaptureMsg:
            SetMouseCapture(wp != 0);
            if (result) *result = 0;
            return true;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) {
                SetMouseCapture(false);
            } else if (SnapshotInputSettings().mouse_capture && !IsOverlayOpen() && !IsIconic(g_hwnd)) {
                SetMouseCapture(true);
            }
            return false;
        case WM_KILLFOCUS:
        case WM_DESTROY:
            SetMouseCapture(false);
            return false;
        case WM_SIZE:
        case WM_MOVE:
            UpdateClipRect();
            return false;
        case WM_LBUTTONDOWN:
            if (!IsOverlayOpen() && !IsMouseCaptured() && SnapshotInputSettings().mouse_capture &&
                (!ImGui::GetCurrentContext() || !ImGui::GetIO().WantCaptureMouse)) {
                g_swallow_lmb_until_up = true;
                SetMouseCapture(true);
                if (result) *result = 0;
                return true;
            }
            return false;
        case WM_INPUT: {
            if (!IsWindowActive() || IsOverlayOpen()) return false;
            UINT size = 0;
            GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
            if (size == 0) return false;
            alignas(RAWINPUT) uint8_t stack_buf[256];
            std::vector<uint8_t> heap_buf;
            uint8_t* ptr = stack_buf;
            if (size > sizeof(stack_buf)) {
                heap_buf.resize(size);
                ptr = heap_buf.data();
            }
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, ptr, &size, sizeof(RAWINPUTHEADER)) !=
                size) {
                return false;
            }
            const auto* raw = reinterpret_cast<const RAWINPUT*>(ptr);
            if (raw->header.dwType != RIM_TYPEMOUSE) return false;

            const RAWMOUSE& m = raw->data.mouse;
            const bool captured = IsMouseCaptured();
            uint32_t buttons = g_mouse_buttons.load(std::memory_order_relaxed);
            if (m.usButtonFlags & RI_MOUSE_LEFT_BUTTON_DOWN) {
                if (captured && !g_swallow_lmb_until_up) buttons |= kMouseLeft;
            }
            if (m.usButtonFlags & RI_MOUSE_LEFT_BUTTON_UP) {
                buttons &= ~kMouseLeft;
                g_swallow_lmb_until_up = false;
            }
            if (captured && (m.usButtonFlags & RI_MOUSE_RIGHT_BUTTON_DOWN)) buttons |= kMouseRight;
            if (m.usButtonFlags & RI_MOUSE_RIGHT_BUTTON_UP) buttons &= ~kMouseRight;
            if (captured && (m.usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_DOWN)) buttons |= kMouseMiddle;
            if (m.usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_UP) buttons &= ~kMouseMiddle;
            if (captured && (m.usButtonFlags & RI_MOUSE_BUTTON_4_DOWN)) buttons |= kMouseX1;
            if (m.usButtonFlags & RI_MOUSE_BUTTON_4_UP) buttons &= ~kMouseX1;
            if (captured && (m.usButtonFlags & RI_MOUSE_BUTTON_5_DOWN)) buttons |= kMouseX2;
            if (m.usButtonFlags & RI_MOUSE_BUTTON_5_UP) buttons &= ~kMouseX2;
            g_mouse_buttons.store(buttons, std::memory_order_relaxed);

            const bool has_wheel = captured && (m.usButtonFlags & RI_MOUSE_WHEEL) && int16_t(m.usButtonData) != 0;
            const bool has_delta =
                captured && !(m.usFlags & MOUSE_MOVE_ABSOLUTE) && (m.lLastX != 0 || m.lLastY != 0);
            if (has_wheel || has_delta) {
                std::lock_guard lock(g_raw_lock);
                if (has_wheel) g_wheel_pulse_until = Clock::now() + std::chrono::milliseconds(80);
                if (has_delta) {
                    g_raw_dx += m.lLastX;
                    g_raw_dy += m.lLastY;
                    g_last_move = Clock::now();
                }
            }
            return false;
        }
        default:
            return false;
    }
}

void GamePad(int port, input::Pad& pad) {
    if (IsOverlayOpen()) {
        pad.buttons = 0;
        pad.left_trigger = 0;
        pad.right_trigger = 0;
        pad.lx = 0;
        pad.ly = 0;
        pad.rx = 0;
        pad.ry = 0;
        return;
    }
    if (port != input::KeyboardPort() || !IsWindowActive()) return;

    const InputSettings s = SnapshotInputSettings();
    const auto now = Clock::now();
    bool wheel_pulse = false;
    int16_t mouse_rx = 0;
    int16_t mouse_ry = 0;
    {
        std::lock_guard lock(g_raw_lock);
        wheel_pulse = now < g_wheel_pulse_until;
        float raw_dt = std::chrono::duration<float>(now - g_last_sample).count();
        if (raw_dt >= 0.0005f) {
            float dt = std::clamp(raw_dt, 0.0005f, 0.033f);
            g_last_sample = now;
            if (g_raw_dx != 0 || g_raw_dy != 0) {
                int64_t dx = std::exchange(g_raw_dx, 0);
                int64_t dy = std::exchange(g_raw_dy, 0);

                // 6.00 rad/s / 15626 counts/s = 0.022 deg/count at sens 1.00 (standard PC FPS / UE2 baseline)
                constexpr float kFullSpeedCountsPerSec = 15626.0f;
                float sens = std::clamp(float(s.mouse_sensitivity) / 100.0f, 0.01f, 3.0f);
                float extra_floor = std::clamp(float(s.mouse_deadzone) / 100.0f, 0.0f, 0.30f);
                float vx = (float(dx) / dt) / kFullSpeedCountsPerSec * sens;
                float vy = (float(dy) / dt) / kFullSpeedCountsPerSec * sens;
                g_stick_rx = AxisToRightStick(vx, extra_floor);
                float sy = s.mouse_invert_y ? vy : -vy;
                g_stick_ry = AxisToRightStick(sy, extra_floor);
            } else {
                g_stick_rx = 0;
                g_stick_ry = 0;
            }
        }
        mouse_rx = g_stick_rx;
        mouse_ry = g_stick_ry;
    }

    if (mouse_rx != 0 || mouse_ry != 0) {
        ApplyTurnTable(true, s.mouse_ads_sensitivity);
        pad.rx = mouse_rx;
        pad.ry = mouse_ry;
    } else if (std::abs(int(pad.rx)) > 7864 || std::abs(int(pad.ry)) > 7864) {
        ApplyTurnTable(false, 100);
    } else {
        RefreshTurnTableAdsIfMouse(s.mouse_ads_sensitivity);
    }

    const bool lean_left = KeyDown('Q');
    const bool lean_right = KeyDown('E');
    const int ix = (KeyDown('D') ? 1 : 0) - (KeyDown('A') ? 1 : 0);
    const int iy = (KeyDown('W') ? 1 : 0) - (KeyDown('S') ? 1 : 0);
    if (lean_left != lean_right) {
        pad.buttons |= input::kLeftShoulder;
        pad.lx = lean_left ? -32767 : 32767;
        pad.ly = static_cast<int16_t>(iy * 32767);
    } else if (ix != 0 || iy != 0) {
        const int16_t scale = (ix != 0 && iy != 0) ? 23170 : 32767;
        pad.lx = static_cast<int16_t>(ix * scale);
        pad.ly = static_cast<int16_t>(iy * scale);
    }

    const uint32_t mb = g_mouse_buttons.load(std::memory_order_relaxed);
    if (mb & kMouseLeft) pad.right_trigger = 255;
    if (mb & kMouseRight) pad.left_trigger = 255;

    // Xbox 360 Configuration A mapping:
    //   A = Reload / Accept, B = Previous Weapon / Cancel, X = Leader Chat, Y = Perform Action
    //   LB = Lean, RB = Change Stance, L3 = Sprint, R3 = Adjust Scope
    //   D-Pad Up/Down = Primary/Secondary, D-Pad Left/Right = Select Grenade
    if (KeyDown('R') || KeyDown(VK_RETURN)) pad.buttons |= input::kA;
    if (wheel_pulse || KeyDown('Z') || KeyDown(VK_BACK)) pad.buttons |= input::kB;
    if (KeyDown('H') || (mb & kMouseX2)) pad.buttons |= input::kX;
    if (KeyDown('F') || KeyDown(VK_SPACE)) pad.buttons |= input::kY;
    if (KeyDown(VK_MENU) || (mb & kMouseX1)) pad.buttons |= input::kLeftShoulder;
    if (KeyDown('C') || KeyDown('X') || KeyDown(VK_CONTROL)) pad.buttons |= input::kRightShoulder;
    if (KeyDown(VK_SHIFT)) pad.buttons |= input::kLeftThumb;
    if ((mb & kMouseMiddle) || KeyDown('V')) pad.buttons |= input::kRightThumb;
    if (KeyDown('1') || KeyDown(VK_UP)) pad.buttons |= input::kDpadUp;
    if (KeyDown('2') || KeyDown(VK_DOWN)) pad.buttons |= input::kDpadDown;
    if (KeyDown('3') || KeyDown(VK_LEFT)) pad.buttons |= input::kDpadLeft;
    if (KeyDown('4') || KeyDown('G') || KeyDown(VK_RIGHT)) pad.buttons |= input::kDpadRight;
    if (KeyDown(VK_ESCAPE) || KeyDown('P')) pad.buttons |= input::kStart;
    if (KeyDown(VK_TAB)) pad.buttons |= input::kBack;
}

bool TalkKey() { return IsWindowActive() && !IsOverlayOpen() && KeyDown('T'); }

}  // namespace aarmy
