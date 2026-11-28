#pragma once
#include <cstdint>

namespace input {
struct Pad;
}

namespace aarmy {

struct InputSettings {
    uint32_t mouse_sensitivity = 100;      // 10..400%
    uint32_t mouse_ads_sensitivity = 100;  // 25..400%
    uint32_t mouse_deadzone = 0;           // 0..30% extra response floor (game's 42.2% axial deadzone is auto-compensated)
    bool mouse_invert_y = false;
    bool mouse_capture = true;
};

InputSettings& GetInputSettings();
InputSettings SnapshotInputSettings();
void ApplyInputSettings(const InputSettings& next);

void ImageLoaded();
void WindowUp(void* hwnd);
bool HandleMessage(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);
void GamePad(int port, input::Pad& pad);
bool TalkKey();

void SetMouseCapture(bool capture);
bool IsMouseCaptured();
bool IsMouseCurveActive();

}  // namespace aarmy
