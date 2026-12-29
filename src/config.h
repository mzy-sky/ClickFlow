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

// User preferences (applied to newly created documents and the coordinate picker).
struct AppPreferences {
    int defaultLoopCount = 0;
    int defaultLoopIntervalMs = 300;
    int defaultStartDelaySec = 2;
    bool defaultMinimizeOnStart = true;
    int pickCountdownSec = 3;
    bool blueprintGridSnap = true;
    // UI / CLI language code: "zh-CN", "en-US", "ru-RU", "fr-FR", "ar-SA", "pt-BR".
    // Empty means "follow the system UI language".
    std::wstring language;
};

AppPreferences MakeDefaultPreferences();

// %APPDATA%\ClickFlow\config.ini (falls back to the executable directory).
std::wstring DefaultConfigPath();
// %APPDATA%\ClickFlow\preferences.ini (same directory as the config file).
std::wstring PreferencesPath();
bool LoadPreferences(AppPreferences& prefs, std::wstring* error = nullptr);
bool SavePreferences(const AppPreferences& prefs, std::wstring* error = nullptr);
bool LoadPreferencesFile(const std::wstring& path, AppPreferences& prefs, std::wstring* error = nullptr);
bool SavePreferencesFile(const std::wstring& path, const AppPreferences& prefs, std::wstring* error = nullptr);

// The file format is a small UTF-8 key=value text file. Strings are hex encoded
// so arbitrary Unicode text (including Chinese, newlines and '=') round-trips safely.
bool LoadConfigFile(const std::wstring& path, AppConfig& config, std::wstring* error = nullptr);
bool SaveConfigFile(const std::wstring& path, const AppConfig& config, std::wstring* error = nullptr);

}  // namespace clickflow
