#pragma once

#include <string>
#include <vector>

namespace aarmy {

bool IsMenuOpen();
void ToggleMenu();
bool IsConsoleOpen();
void ToggleConsole();
void AppendConsoleLine(const char* line);
std::vector<std::string> TakePendingConsoleCommands();
void SetDebugCounters(bool show_fps, bool show_frame_counter);
void DrawUi(double fps);

}  // namespace aarmy
