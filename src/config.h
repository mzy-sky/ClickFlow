#pragma once

#include "automation.h"

#include <string>
#include <vector>

namespace clickflow {

// Everything that is persisted between sessions.
struct AppConfig {
    int loopCount = 0;
    int loopIntervalMs = 300;
    int startDelaySec = 2;
    bool minimizeOnStart = true;
    std::vector<Step> steps;
};

AppConfig MakeDefaultConfig();

// %APPDATA%\ClickFlow\config.ini (falls back to the executable directory).
std::wstring DefaultConfigPath();

// The file format is a small UTF-8 key=value text file. Strings are hex encoded
// so arbitrary Unicode text (including Chinese, newlines and '=') round-trips safely.
bool LoadConfigFile(const std::wstring& path, AppConfig& config, std::wstring* error = nullptr);
bool SaveConfigFile(const std::wstring& path, const AppConfig& config, std::wstring* error = nullptr);

}  // namespace clickflow
