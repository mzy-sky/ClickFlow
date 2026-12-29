#include "cfas.h"

#include <algorithm>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "config.h"

namespace clickflow {

namespace {

constexpr int kCfasVersion = 1;
constexpr DWORD kMaxCfasBytes = 4 * 1024 * 1024;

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

// Decodes "hex:<utf8 bytes>". Plain values without the prefix are accepted so
// the file stays hand-editable for ASCII values.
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
    if (cut > 0 && text[cut - 1] >= 0xD800 && text[cut - 1] <= 0xDBFF) {
        --cut;
    }
    return text.substr(0, cut);
}

std::wstring SanitizeSingleLine(const std::wstring& text, size_t maxUnits) {
    std::wstring out;
    out.reserve(std::min(text.size(), maxUnits));
    for (wchar_t ch : text) {
        if (ch == L'\r' || ch == L'\n' || ch == L'\t') {
            ch = L' ';
        }
        if (out.size() >= maxUnits) {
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
        message = L"错误码 " + std::to_wstring(code);
    }
    return message;
}

bool WriteTextAtomic(const std::wstring& path, const std::wstring& text, std::wstring* error) {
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
        return fail(L"无法写入文件：" + WindowsErrorText(GetLastError()));
    }
    DWORD written = 0;
    const BOOL writeOk = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    const DWORD writeError = writeOk ? ERROR_SUCCESS : GetLastError();
    CloseHandle(file);
    if (!writeOk || written != static_cast<DWORD>(bytes.size())) {
        DeleteFileW(tempPath.c_str());
        return fail(L"写入文件失败：" + WindowsErrorText(writeError));
    }
    if (!MoveFileExW(tempPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD moveError = GetLastError();
        DeleteFileW(tempPath.c_str());
        return fail(L"替换文件失败：" + WindowsErrorText(moveError));
    }
    return true;
}

bool ReadTextFile(const std::wstring& path, std::wstring& content, std::wstring* error) {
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
            return fail(L"文件不存在");
        }
        return fail(L"无法读取文件：" + WindowsErrorText(code));
    }
    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(file, &fileSize) || fileSize.QuadPart > static_cast<LONGLONG>(kMaxCfasBytes)) {
        CloseHandle(file);
        return fail(L"文件过大（上限 4 MB）或无法读取");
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

std::wstring FileStem(const std::wstring& path) {
    std::filesystem::path p(path);
    std::wstring stem = p.stem().wstring();
    if (stem.empty()) {
        stem = L"导入的脚本";
    }
    return TruncateUnits(TrimWhitespace(stem), static_cast<size_t>(kMaxDocNameLen));
}

// Splits text into lines, stripping a trailing '\r'. Returns false when done.
bool NextLine(const std::wstring& content, size_t& cursor, std::wstring& line) {
    if (cursor > content.size()) {
        return false;
    }
    size_t end = content.find(L'\n', cursor);
    const bool last = (end == std::wstring::npos);
    if (last) {
        end = content.size();
    }
    line = content.substr(cursor, end - cursor);
    if (!line.empty() && line.back() == L'\r') {
        line.pop_back();
    }
    cursor = last ? content.size() + 1 : end + 1;
    return true;
}

bool ParseCfas(const std::wstring& content, ScriptDocument& doc, std::wstring* error) {
    auto fail = [&](const std::wstring& message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    ScriptDocument loaded;
    loaded.kind = ScriptKind::Script;
    loaded.steps.clear();
    loaded.graph.nodes.clear();
    loaded.graph.links.clear();

    std::vector<Step> tempSteps;
    std::vector<BlueprintNode> tempNodes(kMaxNodes);
    std::vector<int> rawNodeIds(kMaxNodes, 0);
    std::vector<bool> nodeTouched(kMaxNodes, false);
    struct RawLink {
        int from = 0;
        int port = 0;
        int to = 0;
        bool touched = false;
    };
    std::vector<RawLink> tempLinks(kMaxLinks);
    int declaredStepCount = -1;
    bool sawHeader = false;

    auto ensureStep = [&tempSteps](int index) -> Step& {
        if (tempSteps.size() <= static_cast<size_t>(index)) {
            tempSteps.resize(static_cast<size_t>(index) + 1);
        }
        return tempSteps[static_cast<size_t>(index)];
    };

    size_t cursor = 0;
    std::wstring line;
    while (NextLine(content, cursor, line)) {
        const std::wstring trimmedLine = TrimWhitespace(line);
        if (trimmedLine.empty() || trimmedLine[0] == L'#') {
            continue;
        }
        if (!sawHeader) {
            if (trimmedLine != L"CFAS/1") {
                return fail(L"不支持的 CFAS 文件版本（当前支持 CFAS/1）");
            }
            sawHeader = true;
            continue;
        }
        const size_t equals = line.find(L'=');
        if (equals == std::wstring::npos) {
            continue;
        }
        const std::wstring key = TrimWhitespace(line.substr(0, equals));
        const std::wstring value = TrimWhitespace(line.substr(equals + 1));
        int v = 0;

        if (key == L"kind") {
            loaded.kind = (value == L"blueprint") ? ScriptKind::Blueprint : ScriptKind::Script;
        } else if (key == L"name") {
            std::wstring decoded;
            if (DecodeString(value, decoded)) {
                loaded.name = TruncateUnits(TrimWhitespace(decoded), static_cast<size_t>(kMaxDocNameLen));
            }
        } else if (key == L"loop_count") {
            if (TryParseInt(value, v)) {
                loaded.loopCount = ClampInt(v, 0, kMaxRounds);
            }
        } else if (key == L"loop_interval_ms") {
            if (TryParseInt(value, v)) {
                loaded.loopIntervalMs = ClampInt(v, 0, kMaxWaitMs);
            }
        } else if (key == L"start_delay_sec") {
            if (TryParseInt(value, v)) {
                loaded.startDelaySec = ClampInt(v, 0, kMaxStartDelaySec);
            }
        } else if (key == L"minimize_on_start") {
            if (TryParseInt(value, v)) {
                loaded.minimizeOnStart = (v != 0);
            }
        } else if (key == L"step_count") {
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
                if (TryParseInt(value, v) && IsValidStepType(v)) {
                    step.type = static_cast<StepType>(v);
                }
            } else if (field == L"x") {
                if (TryParseInt(value, v)) {
                    step.x = ClampInt(v, -kMaxCoordAbs, kMaxCoordAbs);
                }
            } else if (field == L"y") {
                if (TryParseInt(value, v)) {
                    step.y = ClampInt(v, -kMaxCoordAbs, kMaxCoordAbs);
                }
            } else if (field == L"duration") {
                if (TryParseInt(value, v)) {
                    step.durationMs = ClampInt(v, 0, kMaxWaitMs);
                }
            } else if (field == L"wait") {
                if (TryParseInt(value, v)) {
                    step.waitAfterMs = ClampInt(v, 0, kMaxWaitMs);
                }
            } else if (field == L"enabled") {
                if (TryParseInt(value, v)) {
                    step.enabled = (v != 0);
                }
            } else if (field == L"key") {
                std::wstring decoded;
                if (DecodeString(value, decoded)) {
                    step.key = TruncateUnits(TrimWhitespace(decoded), static_cast<size_t>(kMaxKeyLen));
                }
            } else if (field == L"text") {
                std::wstring decoded;
                if (DecodeString(value, decoded)) {
                    step.text = SanitizeSingleLine(decoded, static_cast<size_t>(kMaxTextLen));
                }
            }
        } else if (key.rfind(L"node.", 0) == 0) {
            const std::wstring rest = key.substr(5);
            const size_t dot = rest.find(L'.');
            if (dot == std::wstring::npos) {
                continue;
            }
            int index = -1;
            if (!TryParseInt(rest.substr(0, dot), index) || index < 0 || index >= kMaxNodes) {
                continue;
            }
            const std::wstring field = rest.substr(dot + 1);
            BlueprintNode& node = tempNodes[static_cast<size_t>(index)];
            if (!nodeTouched[static_cast<size_t>(index)]) {
                nodeTouched[static_cast<size_t>(index)] = true;
                node = BlueprintNode{};
                node.type = NodeType::Action;
                node.id = 0;
            }
            if (field == L"id") {
                if (TryParseInt(value, v)) {
                    rawNodeIds[static_cast<size_t>(index)] = ClampInt(v, 0, 100000000);
                }
            } else if (field == L"type") {
                if (TryParseInt(value, v) && IsValidNodeType(v)) {
                    node.type = static_cast<NodeType>(v);
                }
            } else if (field == L"x") {
                if (TryParseInt(value, v)) {
                    node.x = ClampInt(v, -kMaxNodeCoord, kMaxNodeCoord);
                }
            } else if (field == L"y") {
                if (TryParseInt(value, v)) {
                    node.y = ClampInt(v, -kMaxNodeCoord, kMaxNodeCoord);
                }
            } else if (field == L"action_type") {
                if (TryParseInt(value, v) && IsValidStepType(v)) {
                    node.action.type = static_cast<StepType>(v);
                }
            } else if (field == L"action_x") {
                if (TryParseInt(value, v)) {
                    node.action.x = ClampInt(v, -kMaxCoordAbs, kMaxCoordAbs);
                }
            } else if (field == L"action_y") {
                if (TryParseInt(value, v)) {
                    node.action.y = ClampInt(v, -kMaxCoordAbs, kMaxCoordAbs);
                }
            } else if (field == L"action_duration") {
                if (TryParseInt(value, v)) {
                    node.action.durationMs = ClampInt(v, 0, kMaxWaitMs);
                }
            } else if (field == L"action_wait") {
                if (TryParseInt(value, v)) {
                    node.action.waitAfterMs = ClampInt(v, 0, kMaxWaitMs);
                }
            } else if (field == L"action_enabled") {
                if (TryParseInt(value, v)) {
                    node.action.enabled = (v != 0);
                }
            } else if (field == L"action_key") {
                std::wstring decoded;
                if (DecodeString(value, decoded)) {
                    node.action.key = TruncateUnits(TrimWhitespace(decoded), static_cast<size_t>(kMaxKeyLen));
                }
            } else if (field == L"action_text") {
                std::wstring decoded;
                if (DecodeString(value, decoded)) {
                    node.action.text = SanitizeSingleLine(decoded, static_cast<size_t>(kMaxTextLen));
                }
            } else if (field == L"cond_type") {
                if (TryParseInt(value, v) && IsValidConditionKind(v)) {
                    node.condKind = static_cast<ConditionKind>(v);
                }
            } else if (field == L"cond_var") {
                std::wstring decoded;
                if (DecodeString(value, decoded)) {
                    node.condVar = TruncateUnits(TrimWhitespace(decoded), static_cast<size_t>(kMaxVarNameLen));
                }
            } else if (field == L"cond_op") {
                if (TryParseInt(value, v) && IsValidCompareOp(v)) {
                    node.condOp = static_cast<CompareOp>(v);
                }
            } else if (field == L"cond_value") {
                if (TryParseInt(value, v)) {
                    node.condValue = ClampInt(v, -kMaxVarValue, kMaxVarValue);
                }
            } else if (field == L"cond_time_start") {
                std::wstring decoded;
                if (DecodeString(value, decoded)) {
                    node.condTimeStart = TruncateUnits(TrimWhitespace(decoded), 8);
                }
            } else if (field == L"cond_time_end") {
                std::wstring decoded;
                if (DecodeString(value, decoded)) {
                    node.condTimeEnd = TruncateUnits(TrimWhitespace(decoded), 8);
                }
            } else if (field == L"cond_signal") {
                std::wstring decoded;
                if (DecodeString(value, decoded)) {
                    node.condSignal = TruncateUnits(TrimWhitespace(decoded), static_cast<size_t>(kMaxSignalLen));
                }
            } else if (field == L"cond_key") {
                std::wstring decoded;
                if (DecodeString(value, decoded)) {
                    node.condKey = TruncateUnits(TrimWhitespace(decoded), static_cast<size_t>(kMaxKeyLen));
                }
            } else if (field == L"cond_x1") {
                if (TryParseInt(value, v)) {
                    node.condX1 = ClampInt(v, -kMaxCoordAbs, kMaxCoordAbs);
                }
            } else if (field == L"cond_y1") {
                if (TryParseInt(value, v)) {
                    node.condY1 = ClampInt(v, -kMaxCoordAbs, kMaxCoordAbs);
                }
            } else if (field == L"cond_x2") {
                if (TryParseInt(value, v)) {
                    node.condX2 = ClampInt(v, -kMaxCoordAbs, kMaxCoordAbs);
                }
            } else if (field == L"cond_y2") {
                if (TryParseInt(value, v)) {
                    node.condY2 = ClampInt(v, -kMaxCoordAbs, kMaxCoordAbs);
                }
            } else if (field == L"det_type") {
                if (TryParseInt(value, v) && IsValidDetectKind(v)) {
                    node.detectKind = static_cast<DetectKind>(v);
                }
            } else if (field == L"det_x") {
                if (TryParseInt(value, v)) {
                    node.detX = ClampInt(v, -kMaxCoordAbs, kMaxCoordAbs);
                }
            } else if (field == L"det_y") {
                if (TryParseInt(value, v)) {
                    node.detY = ClampInt(v, -kMaxCoordAbs, kMaxCoordAbs);
                }
            } else if (field == L"det_color") {
                std::wstring decoded;
                if (DecodeString(value, decoded)) {
                    node.detColor = TruncateUnits(TrimWhitespace(decoded), static_cast<size_t>(kMaxColorTextLen));
                }
            } else if (field == L"det_tolerance") {
                if (TryParseInt(value, v)) {
                    node.detTolerance = ClampInt(v, 0, 255);
                }
            } else if (field == L"det_text") {
                std::wstring decoded;
                if (DecodeString(value, decoded)) {
                    node.detText = TruncateUnits(TrimWhitespace(decoded), 128);
                }
            } else if (field == L"sig_name") {
                std::wstring decoded;
                if (DecodeString(value, decoded)) {
                    node.sigName = TruncateUnits(TrimWhitespace(decoded), static_cast<size_t>(kMaxSignalLen));
                }
            } else if (field == L"sig_payload") {
                std::wstring decoded;
                if (DecodeString(value, decoded)) {
                    node.sigPayload = TruncateUnits(decoded, 128);
                }
            } else if (field == L"sig_timeout") {
                if (TryParseInt(value, v)) {
                    node.sigTimeoutMs = ClampInt(v, 0, kMaxWaitMs);
                }
            } else if (field == L"sig_latch") {
                if (TryParseInt(value, v)) {
                    node.sigLatch = (v != 0);
                }
            } else if (field == L"var_name") {
                std::wstring decoded;
                if (DecodeString(value, decoded)) {
                    node.varName = TruncateUnits(TrimWhitespace(decoded), static_cast<size_t>(kMaxVarNameLen));
                }
            } else if (field == L"var_op") {
                if (TryParseInt(value, v) && IsValidVarOp(v)) {
                    node.varOp = static_cast<VarOp>(v);
                }
            } else if (field == L"var_value") {
                if (TryParseInt(value, v)) {
                    node.varValue = ClampInt(v, -kMaxVarValue, kMaxVarValue);
                }
            }
        } else if (key.rfind(L"link.", 0) == 0) {
            const std::wstring rest = key.substr(5);
            const size_t dot = rest.find(L'.');
            if (dot == std::wstring::npos) {
                continue;
            }
            int index = -1;
            if (!TryParseInt(rest.substr(0, dot), index) || index < 0 || index >= kMaxLinks) {
                continue;
            }
            const std::wstring field = rest.substr(dot + 1);
            RawLink& link = tempLinks[static_cast<size_t>(index)];
            link.touched = true;
            if (field == L"from") {
                if (TryParseInt(value, v)) {
                    link.from = ClampInt(v, 0, 100000000);
                }
            } else if (field == L"port") {
                if (TryParseInt(value, v)) {
                    link.port = ClampInt(v, 0, 15);
                }
            } else if (field == L"to") {
                if (TryParseInt(value, v)) {
                    link.to = ClampInt(v, 0, 100000000);
                }
            }
        }
    }

    if (!sawHeader) {
        return fail(L"文件为空，不是有效的 CFAS 脚本");
    }

    // Steps (linear script).
    const int availableSteps = static_cast<int>(std::min<size_t>(tempSteps.size(), static_cast<size_t>(kMaxSteps)));
    const int finalStepCount = (declaredStepCount >= 0) ? std::min(declaredStepCount, availableSteps) : availableSteps;
    loaded.steps.assign(tempSteps.begin(), tempSteps.begin() + finalStepCount);

    // Nodes (blueprint): keep touched entries in file order, repair ids.
    std::vector<int> idMap(kMaxNodes, 0); // temp index -> final id
    std::set<int> usedIds;
    int maxId = 0;
    for (int i = 0; i < kMaxNodes; ++i) {
        if (!nodeTouched[static_cast<size_t>(i)]) {
            continue;
        }
        const int rawId = rawNodeIds[static_cast<size_t>(i)];
        if (rawId > 0 && usedIds.count(rawId) == 0) {
            idMap[static_cast<size_t>(i)] = rawId;
            usedIds.insert(rawId);
            maxId = std::max(maxId, rawId);
        }
    }
    for (int i = 0; i < kMaxNodes; ++i) {
        if (!nodeTouched[static_cast<size_t>(i)]) {
            continue;
        }
        BlueprintNode node = tempNodes[static_cast<size_t>(i)];
        if (idMap[static_cast<size_t>(i)] == 0) {
            idMap[static_cast<size_t>(i)] = ++maxId;
        }
        node.id = idMap[static_cast<size_t>(i)];
        loaded.graph.nodes.push_back(node);
    }

    // Links: resolve ids, drop invalid/duplicate entries.
    for (int i = 0; i < kMaxLinks; ++i) {
        const RawLink& raw = tempLinks[static_cast<size_t>(i)];
        if (!raw.touched || raw.from <= 0 || raw.to <= 0 || raw.from == raw.to) {
            continue;
        }
        const BlueprintNode* from = FindNode(loaded.graph, raw.from);
        const BlueprintNode* to = FindNode(loaded.graph, raw.to);
        if (from == nullptr || to == nullptr || to->type == NodeType::Start) {
            continue;
        }
        if (raw.port < 0 || raw.port >= NodeOutputCount(from->type)) {
            continue;
        }
        if (FindLinkIndex(loaded.graph, raw.from, raw.port) >= 0) {
            continue; // keep the first wire leaving an output port
        }
        if (static_cast<int>(loaded.graph.links.size()) >= kMaxLinks) {
            break;
        }
        BlueprintLink link;
        link.fromId = raw.from;
        link.port = raw.port;
        link.toId = raw.to;
        loaded.graph.links.push_back(link);
    }

    if (loaded.kind == ScriptKind::Script) {
        loaded.graph.nodes.clear();
        loaded.graph.links.clear();
    } else {
        loaded.steps.clear();
    }
    ClampDocument(loaded);
    doc = std::move(loaded);
    return true;
}

}  // namespace

std::wstring DefaultDocumentPath() {
    return DefaultConfigPath();
}

bool SaveDocumentFile(const std::wstring& path, const ScriptDocument& input, std::wstring* error) {
    ScriptDocument doc = input;
    ClampDocument(doc);

    std::wstring text;
    text += L"CFAS/1\r\n";
    text += L"kind=" + std::wstring(doc.kind == ScriptKind::Blueprint ? L"blueprint" : L"script") + L"\r\n";
    text += L"name=" + HexEncodeString(doc.name) + L"\r\n";
    text += L"loop_count=" + std::to_wstring(doc.loopCount) + L"\r\n";
    text += L"loop_interval_ms=" + std::to_wstring(doc.loopIntervalMs) + L"\r\n";
    text += L"start_delay_sec=" + std::to_wstring(doc.startDelaySec) + L"\r\n";
    text += L"minimize_on_start=" + std::to_wstring(doc.minimizeOnStart ? 1 : 0) + L"\r\n";

    if (doc.kind == ScriptKind::Script) {
        text += L"step_count=" + std::to_wstring(doc.steps.size()) + L"\r\n";
        for (size_t i = 0; i < doc.steps.size(); ++i) {
            const Step& step = doc.steps[i];
            const std::wstring prefix = L"step." + std::to_wstring(i) + L".";
            text += prefix + L"type=" + std::to_wstring(static_cast<int>(step.type)) + L"\r\n";
            text += prefix + L"x=" + std::to_wstring(step.x) + L"\r\n";
            text += prefix + L"y=" + std::to_wstring(step.y) + L"\r\n";
            text += prefix + L"duration=" + std::to_wstring(step.durationMs) + L"\r\n";
            text += prefix + L"wait=" + std::to_wstring(step.waitAfterMs) + L"\r\n";
            text += prefix + L"enabled=" + std::to_wstring(step.enabled ? 1 : 0) + L"\r\n";
            text += prefix + L"key=" + HexEncodeString(step.key) + L"\r\n";
            text += prefix + L"text=" + HexEncodeString(step.text) + L"\r\n";
        }
    } else {
        text += L"node_count=" + std::to_wstring(doc.graph.nodes.size()) + L"\r\n";
        for (size_t i = 0; i < doc.graph.nodes.size(); ++i) {
            const BlueprintNode& node = doc.graph.nodes[i];
            const std::wstring prefix = L"node." + std::to_wstring(i) + L".";
            text += prefix + L"id=" + std::to_wstring(node.id) + L"\r\n";
            text += prefix + L"type=" + std::to_wstring(static_cast<int>(node.type)) + L"\r\n";
            text += prefix + L"x=" + std::to_wstring(node.x) + L"\r\n";
            text += prefix + L"y=" + std::to_wstring(node.y) + L"\r\n";
            text += prefix + L"action_type=" + std::to_wstring(static_cast<int>(node.action.type)) + L"\r\n";
            text += prefix + L"action_x=" + std::to_wstring(node.action.x) + L"\r\n";
            text += prefix + L"action_y=" + std::to_wstring(node.action.y) + L"\r\n";
            text += prefix + L"action_duration=" + std::to_wstring(node.action.durationMs) + L"\r\n";
            text += prefix + L"action_wait=" + std::to_wstring(node.action.waitAfterMs) + L"\r\n";
            text += prefix + L"action_enabled=" + std::to_wstring(node.action.enabled ? 1 : 0) + L"\r\n";
            text += prefix + L"action_key=" + HexEncodeString(node.action.key) + L"\r\n";
            text += prefix + L"action_text=" + HexEncodeString(node.action.text) + L"\r\n";
            text += prefix + L"cond_type=" + std::to_wstring(static_cast<int>(node.condKind)) + L"\r\n";
            text += prefix + L"cond_var=" + HexEncodeString(node.condVar) + L"\r\n";
            text += prefix + L"cond_op=" + std::to_wstring(static_cast<int>(node.condOp)) + L"\r\n";
            text += prefix + L"cond_value=" + std::to_wstring(node.condValue) + L"\r\n";
            text += prefix + L"cond_time_start=" + HexEncodeString(node.condTimeStart) + L"\r\n";
            text += prefix + L"cond_time_end=" + HexEncodeString(node.condTimeEnd) + L"\r\n";
            text += prefix + L"cond_signal=" + HexEncodeString(node.condSignal) + L"\r\n";
            text += prefix + L"cond_key=" + HexEncodeString(node.condKey) + L"\r\n";
            text += prefix + L"cond_x1=" + std::to_wstring(node.condX1) + L"\r\n";
            text += prefix + L"cond_y1=" + std::to_wstring(node.condY1) + L"\r\n";
            text += prefix + L"cond_x2=" + std::to_wstring(node.condX2) + L"\r\n";
            text += prefix + L"cond_y2=" + std::to_wstring(node.condY2) + L"\r\n";
            text += prefix + L"det_type=" + std::to_wstring(static_cast<int>(node.detectKind)) + L"\r\n";
            text += prefix + L"det_x=" + std::to_wstring(node.detX) + L"\r\n";
            text += prefix + L"det_y=" + std::to_wstring(node.detY) + L"\r\n";
            text += prefix + L"det_color=" + HexEncodeString(node.detColor) + L"\r\n";
            text += prefix + L"det_tolerance=" + std::to_wstring(node.detTolerance) + L"\r\n";
            text += prefix + L"det_text=" + HexEncodeString(node.detText) + L"\r\n";
            text += prefix + L"sig_name=" + HexEncodeString(node.sigName) + L"\r\n";
            text += prefix + L"sig_payload=" + HexEncodeString(node.sigPayload) + L"\r\n";
            text += prefix + L"sig_timeout=" + std::to_wstring(node.sigTimeoutMs) + L"\r\n";
            text += prefix + L"sig_latch=" + std::to_wstring(node.sigLatch ? 1 : 0) + L"\r\n";
            text += prefix + L"var_name=" + HexEncodeString(node.varName) + L"\r\n";
            text += prefix + L"var_op=" + std::to_wstring(static_cast<int>(node.varOp)) + L"\r\n";
            text += prefix + L"var_value=" + std::to_wstring(node.varValue) + L"\r\n";
        }
        text += L"link_count=" + std::to_wstring(doc.graph.links.size()) + L"\r\n";
        for (size_t i = 0; i < doc.graph.links.size(); ++i) {
            const BlueprintLink& link = doc.graph.links[i];
            const std::wstring prefix = L"link." + std::to_wstring(i) + L".";
            text += prefix + L"from=" + std::to_wstring(link.fromId) + L"\r\n";
            text += prefix + L"port=" + std::to_wstring(link.port) + L"\r\n";
            text += prefix + L"to=" + std::to_wstring(link.toId) + L"\r\n";
        }
    }
    return WriteTextAtomic(path, text, error);
}

bool LoadLegacyIniAsDocument(const std::wstring& path, ScriptDocument& doc, std::wstring* error) {
    AppConfig legacy;
    if (!LoadConfigFile(path, legacy, error)) {
        return false;
    }
    ScriptDocument loaded;
    loaded.kind = ScriptKind::Script;
    loaded.name = FileStem(path);
    loaded.loopCount = legacy.loopCount;
    loaded.loopIntervalMs = legacy.loopIntervalMs;
    loaded.startDelaySec = legacy.startDelaySec;
    loaded.minimizeOnStart = legacy.minimizeOnStart;
    loaded.steps = legacy.steps;
    ClampDocument(loaded);
    doc = std::move(loaded);
    return true;
}

bool LoadDocumentFile(const std::wstring& path, ScriptDocument& doc, std::wstring* error) {
    std::wstring content;
    if (!ReadTextFile(path, content, error)) {
        return false;
    }
    // Find the first meaningful line to decide between CFAS and legacy INI.
    size_t cursor = 0;
    std::wstring line;
    std::wstring first;
    while (NextLine(content, cursor, line)) {
        const std::wstring trimmed = TrimWhitespace(line);
        if (!trimmed.empty() && trimmed[0] != L'#') {
            first = trimmed;
            break;
        }
    }
    if (first.empty()) {
        if (error) {
            *error = L"文件为空，不是有效的 CFAS 脚本";
        }
        return false;
    }
    if (first.rfind(L"CFAS/", 0) == 0) {
        return ParseCfas(content, doc, error);
    }
    if (first.rfind(L"version=", 0) == 0) {
        return LoadLegacyIniAsDocument(path, doc, error);
    }
    if (error) {
        *error = L"不是有效的 CFAS 脚本（缺少 CFAS/1 文件头）";
    }
    return false;
}

bool ExportLegacyIni(const std::wstring& path, const ScriptDocument& doc, std::wstring* error) {
    AppConfig legacy;
    legacy.loopCount = doc.loopCount;
    legacy.loopIntervalMs = doc.loopIntervalMs;
    legacy.startDelaySec = doc.startDelaySec;
    legacy.minimizeOnStart = doc.minimizeOnStart;
    legacy.steps = doc.steps;
    return SaveConfigFile(path, legacy, error);
}

}  // namespace clickflow
