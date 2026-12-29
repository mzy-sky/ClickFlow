#include "config.h"

#include "i18n.h"

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace clickflow {

namespace {

constexpr int kConfigVersion = 1;
constexpr DWORD kMaxConfigBytes = 4 * 1024 * 1024;
constexpr size_t kMaxKeyUnits = static_cast<size_t>(kMaxKeyLen);
constexpr size_t kMaxTextUnits = static_cast<size_t>(kMaxTextLen);

std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int length =
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (length <= 0) {
        return {};
    }
    std::string out(static_cast<size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), length, nullptr,
                        nullptr);
    return out;
}

std::wstring Utf8ToWide(const char* data, size_t size) {
    if (size == 0) {
        return {};
    }
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data, static_cast<int>(size), nullptr, 0);
    if (length <= 0) {
        return {};
    }
    std::wstring out(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data, static_cast<int>(size), out.data(), length);
    return out;
}

std::wstring HexEncodeString(const std::wstring& text) {
    static const wchar_t kDigits[] = L"0123456789abcdef";
    const std::string bytes = WideToUtf8(text);
    std::wstring out = L"hex:";
    out.reserve(4 + bytes.size() * 2);
    for (unsigned char byte : bytes) {
        out.push_back(kDigits[byte >> 4]);
        out.push_back(kDigits[byte & 0x0F]);
    }
    return out;
}

int HexDigit(wchar_t ch) {
    if (ch >= L'0' && ch <= L'9') {
        return ch - L'0';
    }
    if (ch >= L'a' && ch <= L'f') {
        return ch - L'a' + 10;
    }
    if (ch >= L'A' && ch <= L'F') {
        return ch - L'A' + 10;
    }
    return -1;
}

// Decodes "hex:<utf8 bytes>". Plain values without the prefix are accepted for
// hand-edited config files.
bool DecodeString(const std::wstring& raw, std::wstring& out) {
    if (raw.rfind(L"hex:", 0) != 0) {
        out = raw;
        return true;
    }
    const std::wstring hex = raw.substr(4);
    if (hex.size() % 2 != 0) {
        return false;
    }
    std::string bytes;
    bytes.reserve(hex.size() / 2);
    for (size_t i = 0; i < hex.size(); i += 2) {
        const int hi = HexDigit(hex[i]);
        const int lo = HexDigit(hex[i + 1]);
        if (hi < 0 || lo < 0) {
            return false;
        }
        bytes.push_back(static_cast<char>((hi << 4) | lo));
    }
    out = Utf8ToWide(bytes.data(), bytes.size());
    return true;
}

std::wstring TruncateUnits(const std::wstring& text, size_t maxUnits) {
    if (text.size() <= maxUnits) {
        return text;
    }
    size_t cut = maxUnits;
    // Never leave a dangling high surrogate at the end.
    if (cut > 0 && text[cut - 1] >= 0xD800 && text[cut - 1] <= 0xDBFF) {
        --cut;
    }
    return text.substr(0, cut);
}

std::wstring SanitizeText(const std::wstring& text) {
    std::wstring out;
    out.reserve(std::min(text.size(), kMaxTextUnits));
    for (wchar_t ch : text) {
        if (ch == L'\r' || ch == L'\n' || ch == L'\t') {
            ch = L' ';
        }
        if (out.size() >= kMaxTextUnits) {
            break;
        }
        out.push_back(ch);
    }
    return out;
}

std::wstring WindowsErrorText(DWORD code) {
    wchar_t* buffer = nullptr;
    const DWORD length =
        FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                       nullptr, code, 0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::wstring message;
    if (length != 0 && buffer != nullptr) {
        message.assign(buffer, length);
        while (!message.empty() && (message.back() == L'\r' || message.back() == L'\n' || message.back() == L' ')) {
            message.pop_back();
        }
    }
    if (buffer != nullptr) {
        LocalFree(buffer);
    }
    if (message.empty()) {
        message = FormatTr(L"错误码 %d", static_cast<int>(code));
    }
    return message;
}

// Writes UTF-8 text with BOM through a temporary file and atomically replaces
// the target. Shared by config / preferences saving.
bool WriteUtf8BomAtomic(const std::wstring& path, const std::wstring& text, std::wstring* error) {
    auto fail = [&](const std::wstring& message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    std::error_code ec;
    const std::filesystem::path target(path);
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path(), ec);
    }

    const std::string utf8 = WideToUtf8(text);
    std::string bytes;
    bytes.reserve(utf8.size() + 3);
    bytes.append("\xEF\xBB\xBF", 3);
    bytes += utf8;

    const std::wstring tempPath = path + L".tmp";
    HANDLE file = CreateFileW(tempPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return fail(FormatTr(L"无法写入配置文件：%ls", WindowsErrorText(GetLastError()).c_str()));
    }
    DWORD written = 0;
    const BOOL writeOk = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    const DWORD writeError = writeOk ? ERROR_SUCCESS : GetLastError();
    CloseHandle(file);
    if (!writeOk || written != static_cast<DWORD>(bytes.size())) {
        DeleteFileW(tempPath.c_str());
        return fail(FormatTr(L"写入配置文件失败：%ls", WindowsErrorText(writeError).c_str()));
    }
    if (!MoveFileExW(tempPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD moveError = GetLastError();
        DeleteFileW(tempPath.c_str());
        return fail(FormatTr(L"替换配置文件失败：%ls", WindowsErrorText(moveError).c_str()));
    }
    return true;
}

// Reads a UTF-8 (optionally BOM-prefixed) text file up to kMaxConfigBytes.
bool ReadTextFileUtf8(const std::wstring& path, std::wstring& content, std::wstring* error) {
    auto fail = [&](const std::wstring& message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const DWORD code = GetLastError();
        if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) {
            return fail(Tr(L"尚未创建配置文件"));
        }
        return fail(FormatTr(L"无法读取配置文件：%ls", WindowsErrorText(code).c_str()));
    }
    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(file, &fileSize) || fileSize.QuadPart > static_cast<LONGLONG>(kMaxConfigBytes)) {
        CloseHandle(file);
        return fail(Tr(L"配置文件过大或无法读取"));
    }
    std::string bytes(static_cast<size_t>(fileSize.QuadPart), '\0');
    DWORD totalRead = 0;
    while (totalRead < bytes.size()) {
        DWORD readNow = 0;
        const DWORD remaining = static_cast<DWORD>(bytes.size() - totalRead);
        if (!ReadFile(file, bytes.data() + totalRead, remaining, &readNow, nullptr) || readNow == 0) {
            break;
        }
        totalRead += readNow;
    }
    CloseHandle(file);
    bytes.resize(totalRead);
    size_t offset = 0;
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB && static_cast<unsigned char>(bytes[2]) == 0xBF) {
        offset = 3;
    }
    content = Utf8ToWide(bytes.data() + offset, bytes.size() - offset);
    return true;
}

}  // namespace

AppConfig MakeDefaultConfig() {
    return AppConfig{};
}

std::wstring DefaultConfigPath() {
    std::wstring base;
    wchar_t buffer[32768]{};
    const DWORD length = GetEnvironmentVariableW(L"APPDATA", buffer, static_cast<DWORD>(std::size(buffer)));
    if (length > 0 && length < std::size(buffer)) {
        base.assign(buffer, length);
    } else {
        const DWORD exeLength = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
        if (exeLength > 0 && exeLength < std::size(buffer)) {
            base.assign(buffer, exeLength);
            const size_t slash = base.find_last_of(L"\\/");
            if (slash != std::wstring::npos) {
                base.resize(slash);
            }
        }
    }
    if (base.empty()) {
        base = L".";
    }
    return base + L"\\ClickFlow\\config.ini";
}

AppPreferences MakeDefaultPreferences() {
    AppPreferences prefs;
    prefs.language = LanguageCode(DefaultSystemLanguage());
    return prefs;
}

std::wstring PreferencesPath() {
    std::wstring path = DefaultConfigPath();
    const size_t slash = path.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        path.resize(slash + 1);
        path += L"preferences.ini";
    }
    return path;
}

bool LoadPreferencesFile(const std::wstring& path, AppPreferences& prefs, std::wstring* error) {
    auto fail = [&](const std::wstring& message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    std::wstring content;
    if (!ReadTextFileUtf8(path, content, error)) {
        return false;
    }
    if (content.empty()) {
        return fail(Tr(L"偏好设置文件为空或编码无效"));
    }

    AppPreferences loaded;
    loaded.language = LanguageCode(DefaultSystemLanguage());
    bool hasVersion = false;
    size_t lineStart = 0;
    while (lineStart <= content.size()) {
        size_t lineEnd = content.find(L'\n', lineStart);
        if (lineEnd == std::wstring::npos) {
            lineEnd = content.size();
        }
        std::wstring line = content.substr(lineStart, lineEnd - lineStart);
        if (!line.empty() && line.back() == L'\r') {
            line.pop_back();
        }
        const std::wstring trimmedLine = TrimWhitespace(line);
        if (!trimmedLine.empty() && trimmedLine[0] != L'#') {
            const size_t equals = line.find(L'=');
            if (equals != std::wstring::npos) {
                const std::wstring key = TrimWhitespace(line.substr(0, equals));
                const std::wstring value = TrimWhitespace(line.substr(equals + 1));
                int v = 0;
                if (key == L"version") {
                    if (!TryParseInt(value, v) || v != 1) {
                        return fail(Tr(L"不支持的偏好设置版本"));
                    }
                    hasVersion = true;
                } else if (key == L"default_loop_count" && TryParseInt(value, v)) {
                    loaded.defaultLoopCount = ClampInt(v, 0, kMaxRounds);
                } else if (key == L"default_loop_interval_ms" && TryParseInt(value, v)) {
                    loaded.defaultLoopIntervalMs = ClampInt(v, 0, kMaxWaitMs);
                } else if (key == L"default_start_delay_sec" && TryParseInt(value, v)) {
                    loaded.defaultStartDelaySec = ClampInt(v, 0, kMaxStartDelaySec);
                } else if (key == L"default_minimize_on_start" && TryParseInt(value, v)) {
                    loaded.defaultMinimizeOnStart = (v != 0);
                } else if (key == L"pick_countdown_sec" && TryParseInt(value, v)) {
                    loaded.pickCountdownSec = ClampInt(v, 1, 10);
                } else if (key == L"blueprint_grid_snap" && TryParseInt(value, v)) {
                    loaded.blueprintGridSnap = (v != 0);
                } else if (key == L"language") {
                    Language lang = Language::EnUS;
                    if (ParseLanguageCode(value, lang)) {
                        loaded.language = LanguageCode(lang);
                    }
                }
            }
        }
        if (lineEnd >= content.size()) {
            break;
        }
        lineStart = lineEnd + 1;
    }
    if (!hasVersion) {
        return fail(Tr(L"偏好设置文件缺少版本信息"));
    }
    prefs = loaded;
    return true;
}

bool SavePreferencesFile(const std::wstring& path, const AppPreferences& prefs, std::wstring* error) {
    std::wstring text;
    text += L"version=1\r\n";
    text += L"default_loop_count=" + std::to_wstring(ClampInt(prefs.defaultLoopCount, 0, kMaxRounds)) + L"\r\n";
    text += L"default_loop_interval_ms=" + std::to_wstring(ClampInt(prefs.defaultLoopIntervalMs, 0, kMaxWaitMs)) +
            L"\r\n";
    text += L"default_start_delay_sec=" + std::to_wstring(ClampInt(prefs.defaultStartDelaySec, 0, kMaxStartDelaySec)) +
            L"\r\n";
    text += L"default_minimize_on_start=" + std::to_wstring(prefs.defaultMinimizeOnStart ? 1 : 0) + L"\r\n";
    text += L"pick_countdown_sec=" + std::to_wstring(ClampInt(prefs.pickCountdownSec, 1, 10)) + L"\r\n";
    text += L"blueprint_grid_snap=" + std::to_wstring(prefs.blueprintGridSnap ? 1 : 0) + L"\r\n";
    Language lang = DefaultSystemLanguage();
    if (!prefs.language.empty()) {
        ParseLanguageCode(prefs.language, lang);
    }
    text += std::wstring(L"language=") + LanguageCode(lang) + L"\r\n";
    return WriteUtf8BomAtomic(path, text, error);
}

bool LoadPreferences(AppPreferences& prefs, std::wstring* error) {
    return LoadPreferencesFile(PreferencesPath(), prefs, error);
}

bool SavePreferences(const AppPreferences& prefs, std::wstring* error) {
    return SavePreferencesFile(PreferencesPath(), prefs, error);
}

bool LoadConfigFile(const std::wstring& path, AppConfig& config, std::wstring* error) {
    auto fail = [&](const std::wstring& message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const DWORD code = GetLastError();
        if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) {
            return fail(Tr(L"尚未创建配置文件"));
        }
        return fail(FormatTr(L"无法读取配置文件：%ls", WindowsErrorText(code).c_str()));
    }

    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(file, &fileSize) || fileSize.QuadPart > static_cast<LONGLONG>(kMaxConfigBytes)) {
        CloseHandle(file);
        return fail(Tr(L"配置文件过大或无法读取"));
    }
    std::string bytes(static_cast<size_t>(fileSize.QuadPart), '\0');
    DWORD totalRead = 0;
    while (totalRead < bytes.size()) {
        DWORD readNow = 0;
        const DWORD remaining = static_cast<DWORD>(bytes.size() - totalRead);
        if (!ReadFile(file, bytes.data() + totalRead, remaining, &readNow, nullptr) || readNow == 0) {
            break;
        }
        totalRead += readNow;
    }
    CloseHandle(file);
    bytes.resize(totalRead);

    size_t offset = 0;
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB && static_cast<unsigned char>(bytes[2]) == 0xBF) {
        offset = 3;
    }
    const std::wstring content = Utf8ToWide(bytes.data() + offset, bytes.size() - offset);
    if (content.empty()) {
        return fail(Tr(L"配置文件为空或编码无效"));
    }

    AppConfig loaded; // starts from documented defaults
    loaded.steps.clear();
    std::vector<Step> tempSteps;
    bool hasVersion = false;
    int declaredStepCount = -1;

    auto ensureStep = [&tempSteps](int index) -> Step& {
        if (tempSteps.size() <= static_cast<size_t>(index)) {
            tempSteps.resize(static_cast<size_t>(index) + 1);
        }
        return tempSteps[static_cast<size_t>(index)];
    };

    size_t lineStart = 0;
    while (lineStart <= content.size()) {
        size_t lineEnd = content.find(L'\n', lineStart);
        if (lineEnd == std::wstring::npos) {
            lineEnd = content.size();
        }
        std::wstring line = content.substr(lineStart, lineEnd - lineStart);
        if (!line.empty() && line.back() == L'\r') {
            line.pop_back();
        }
        const std::wstring trimmedLine = TrimWhitespace(line);
        if (!trimmedLine.empty() && trimmedLine[0] != L'#') {
            const size_t equals = line.find(L'=');
            if (equals != std::wstring::npos) {
                const std::wstring key = TrimWhitespace(line.substr(0, equals));
                const std::wstring value = TrimWhitespace(line.substr(equals + 1));

                if (key == L"version") {
                    int version = 0;
                    if (!TryParseInt(value, version) || version != kConfigVersion) {
                        return fail(Tr(L"不支持的配置文件版本"));
                    }
                    hasVersion = true;
                } else if (key == L"loop_count") {
                    int v = 0;
                    if (TryParseInt(value, v)) {
                        loaded.loopCount = ClampInt(v, 0, kMaxRounds);
                    }
                } else if (key == L"loop_interval_ms") {
                    int v = 0;
                    if (TryParseInt(value, v)) {
                        loaded.loopIntervalMs = ClampInt(v, 0, kMaxWaitMs);
                    }
                } else if (key == L"start_delay_sec") {
                    int v = 0;
                    if (TryParseInt(value, v)) {
                        loaded.startDelaySec = ClampInt(v, 0, kMaxStartDelaySec);
                    }
                } else if (key == L"minimize_on_start") {
                    int v = 1;
                    if (TryParseInt(value, v)) {
                        loaded.minimizeOnStart = (v != 0);
                    }
                } else if (key == L"step_count") {
                    int v = -1;
                    if (TryParseInt(value, v)) {
                        declaredStepCount = ClampInt(v, 0, kMaxSteps);
                    }
                } else if (key.rfind(L"step.", 0) == 0) {
                    const std::wstring rest = key.substr(5);
                    const size_t dot = rest.find(L'.');
                    if (dot == std::wstring::npos) {
                        continue;
                    }
                    int index = -1;
                    if (!TryParseInt(rest.substr(0, dot), index) || index < 0 || index >= kMaxSteps) {
                        continue;
                    }
                    const std::wstring field = rest.substr(dot + 1);
                    Step& step = ensureStep(index);
                    if (field == L"type") {
                        int v = 0;
                        if (TryParseInt(value, v) && IsValidStepType(v)) {
                            step.type = static_cast<StepType>(v);
                        }
                    } else if (field == L"x") {
                        int v = 0;
                        if (TryParseInt(value, v)) {
                            step.x = ClampInt(v, -kMaxCoordAbs, kMaxCoordAbs);
                        }
                    } else if (field == L"y") {
                        int v = 0;
                        if (TryParseInt(value, v)) {
                            step.y = ClampInt(v, -kMaxCoordAbs, kMaxCoordAbs);
                        }
                    } else if (field == L"duration") {
                        int v = 0;
                        if (TryParseInt(value, v)) {
                            step.durationMs = ClampInt(v, 0, kMaxWaitMs);
                        }
                    } else if (field == L"wait") {
                        int v = 0;
                        if (TryParseInt(value, v)) {
                            step.waitAfterMs = ClampInt(v, 0, kMaxWaitMs);
                        }
                    } else if (field == L"enabled") {
                        int v = 1;
                        if (TryParseInt(value, v)) {
                            step.enabled = (v != 0);
                        }
                    } else if (field == L"key") {
                        std::wstring decoded;
                        if (DecodeString(value, decoded)) {
                            step.key = TruncateUnits(TrimWhitespace(decoded), kMaxKeyUnits);
                        }
                    } else if (field == L"text") {
                        std::wstring decoded;
                        if (DecodeString(value, decoded)) {
                            step.text = SanitizeText(decoded);
                        }
                    }
                }
            }
        }
        if (lineEnd >= content.size()) {
            break;
        }
        lineStart = lineEnd + 1;
    }

    if (!hasVersion) {
        return fail(Tr(L"配置文件缺少版本信息"));
    }

    const int available = static_cast<int>(std::min<size_t>(tempSteps.size(), static_cast<size_t>(kMaxSteps)));
    const int finalCount = (declaredStepCount >= 0) ? std::min(declaredStepCount, available) : available;
    loaded.steps.assign(tempSteps.begin(), tempSteps.begin() + finalCount);
    config = std::move(loaded);
    return true;
}

bool SaveConfigFile(const std::wstring& path, const AppConfig& config, std::wstring* error) {
    auto fail = [&](const std::wstring& message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    const int stepCount = std::min(static_cast<int>(config.steps.size()), kMaxSteps);
    std::wstring text;
    text += L"version=" + std::to_wstring(kConfigVersion) + L"\r\n";
    text += L"loop_count=" + std::to_wstring(ClampInt(config.loopCount, 0, kMaxRounds)) + L"\r\n";
    text += L"loop_interval_ms=" + std::to_wstring(ClampInt(config.loopIntervalMs, 0, kMaxWaitMs)) + L"\r\n";
    text += L"start_delay_sec=" + std::to_wstring(ClampInt(config.startDelaySec, 0, kMaxStartDelaySec)) + L"\r\n";
    text += L"minimize_on_start=" + std::to_wstring(config.minimizeOnStart ? 1 : 0) + L"\r\n";
    text += L"step_count=" + std::to_wstring(stepCount) + L"\r\n";
    for (int i = 0; i < stepCount; ++i) {
        const Step& step = config.steps[static_cast<size_t>(i)];
        const std::wstring prefix = L"step." + std::to_wstring(i) + L".";
        text += prefix + L"type=" + std::to_wstring(static_cast<int>(step.type)) + L"\r\n";
        text += prefix + L"x=" + std::to_wstring(ClampInt(step.x, -kMaxCoordAbs, kMaxCoordAbs)) + L"\r\n";
        text += prefix + L"y=" + std::to_wstring(ClampInt(step.y, -kMaxCoordAbs, kMaxCoordAbs)) + L"\r\n";
        text += prefix + L"duration=" + std::to_wstring(ClampInt(step.durationMs, 0, kMaxWaitMs)) + L"\r\n";
        text += prefix + L"wait=" + std::to_wstring(ClampInt(step.waitAfterMs, 0, kMaxWaitMs)) + L"\r\n";
        text += prefix + L"enabled=" + std::to_wstring(step.enabled ? 1 : 0) + L"\r\n";
        text += prefix + L"key=" + HexEncodeString(TruncateUnits(TrimWhitespace(step.key), kMaxKeyUnits)) + L"\r\n";
        text += prefix + L"text=" + HexEncodeString(SanitizeText(step.text)) + L"\r\n";
    }

    std::error_code ec;
    const std::filesystem::path target(path);
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path(), ec);
    }

    // UTF-8 with BOM so Notepad and other editors show Chinese text correctly.
    const std::string utf8 = WideToUtf8(text);
    std::string bytes;
    bytes.reserve(utf8.size() + 3);
    bytes.append("\xEF\xBB\xBF", 3);
    bytes += utf8;

    const std::wstring tempPath = path + L".tmp";
    HANDLE file = CreateFileW(tempPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return fail(FormatTr(L"无法写入配置文件：%ls", WindowsErrorText(GetLastError()).c_str()));
    }
    DWORD written = 0;
    const BOOL writeOk = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    const DWORD writeError = writeOk ? ERROR_SUCCESS : GetLastError();
    CloseHandle(file);
    if (!writeOk || written != static_cast<DWORD>(bytes.size())) {
        DeleteFileW(tempPath.c_str());
        return fail(FormatTr(L"写入配置文件失败：%ls", WindowsErrorText(writeError).c_str()));
    }
    if (!MoveFileExW(tempPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD moveError = GetLastError();
        DeleteFileW(tempPath.c_str());
        return fail(FormatTr(L"替换配置文件失败：%ls", WindowsErrorText(moveError).c_str()));
    }
    return true;
}

}  // namespace clickflow
