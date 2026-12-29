#include "blueprint.h"

#include <mmsystem.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cmath>
#include <cwctype>

namespace clickflow {

namespace {

class TimerResolution {
public:
    TimerResolution() {
        timeBeginPeriod(1);
    }
    ~TimerResolution() {
        timeEndPeriod(1);
    }
    TimerResolution(const TimerResolution&) = delete;
    TimerResolution& operator=(const TimerResolution&) = delete;
};

std::wstring ToLower(std::wstring text) {
    for (wchar_t& ch : text) {
        ch = static_cast<wchar_t>(std::towlower(ch));
    }
    return text;
}

bool ContainsIgnoreCase(const std::wstring& haystack, const std::wstring& needle) {
    if (needle.empty()) {
        return false;
    }
    return ToLower(haystack).find(ToLower(needle)) != std::wstring::npos;
}

// Parses a KeyDown expression: a single modifier name ("Shift", "Ctrl",
// "Alt", "Win") or any regular key expression ("F9", "Ctrl+C").
bool ParseKeyDownCombo(const std::wstring& keyText, KeyCombo& out) {
    const std::wstring lower = ToLower(TrimWhitespace(keyText));
    if (lower == L"ctrl" || lower == L"control") {
        out = KeyCombo{};
        out.ctrl = true;
        out.keyName = L"Ctrl";
        return true;
    }
    if (lower == L"alt") {
        out = KeyCombo{};
        out.alt = true;
        out.keyName = L"Alt";
        return true;
    }
    if (lower == L"shift") {
        out = KeyCombo{};
        out.shift = true;
        out.keyName = L"Shift";
        return true;
    }
    if (lower == L"win" || lower == L"meta" || lower == L"cmd") {
        out = KeyCombo{};
        out.win = true;
        out.keyName = L"Win";
        return true;
    }
    return ParseKeyCombo(keyText, out, nullptr);
}

bool IsKeyDown(int vk) {
    return vk != 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
}

bool EvaluateVariableCompare(const BlueprintNode& node, const BlueprintState& state) {
    long long value = 0;
    const auto it = state.variables.find(node.condVar);
    if (it != state.variables.end()) {
        value = it->second;
    }
    const long long target = node.condValue;
    switch (node.condOp) {
        case CompareOp::Eq:
            return value == target;
        case CompareOp::Ne:
            return value != target;
        case CompareOp::Gt:
            return value > target;
        case CompareOp::Lt:
            return value < target;
        case CompareOp::Ge:
            return value >= target;
        case CompareOp::Le:
            return value <= target;
        default:
            return false;
    }
}

bool EvaluateTimeBetween(const BlueprintNode& node) {
    int start = 0;
    int end = 0;
    if (!ParseClockTime(node.condTimeStart, start) || !ParseClockTime(node.condTimeEnd, end)) {
        return false;
    }
    SYSTEMTIME now{};
    GetLocalTime(&now);
    const int current = static_cast<int>(now.wHour) * 3600 + static_cast<int>(now.wMinute) * 60 +
                        static_cast<int>(now.wSecond);
    if (start <= end) {
        return current >= start && current <= end;
    }
    // Range crosses midnight, e.g. 22:00 – 06:00.
    return current >= start || current <= end;
}

bool EvaluateSignalReceived(const BlueprintNode& node, const BlueprintState& state) {
    const auto it = state.signalCounts.find(node.condSignal);
    return it != state.signalCounts.end() && it->second > 0;
}

bool EvaluateMouseInRect(const BlueprintNode& node) {
    POINT cursor{};
    if (!GetCursorPos(&cursor)) {
        return false;
    }
    const int left = std::min(node.condX1, node.condX2);
    const int right = std::max(node.condX1, node.condX2);
    const int top = std::min(node.condY1, node.condY2);
    const int bottom = std::max(node.condY1, node.condY2);
    return cursor.x >= left && cursor.x <= right && cursor.y >= top && cursor.y <= bottom;
}

bool EvaluatePixelColor(const BlueprintNode& node) {
    COLORREF target = 0;
    if (!ParseHexColor(node.detColor, target)) {
        return false;
    }
    HDC screen = GetDC(nullptr);
    if (screen == nullptr) {
        return false;
    }
    const COLORREF actual = GetPixel(screen, node.detX, node.detY);
    ReleaseDC(nullptr, screen);
    if (actual == CLR_INVALID) {
        return false;
    }
    const int tolerance = ClampInt(node.detTolerance, 0, 255);
    const int dr = std::abs(static_cast<int>(GetRValue(actual)) - static_cast<int>(GetRValue(target)));
    const int dg = std::abs(static_cast<int>(GetGValue(actual)) - static_cast<int>(GetGValue(target)));
    const int db = std::abs(static_cast<int>(GetBValue(actual)) - static_cast<int>(GetBValue(target)));
    return dr <= tolerance && dg <= tolerance && db <= tolerance;
}

bool EvaluateForegroundWindowTitle(const BlueprintNode& node) {
    const HWND foreground = GetForegroundWindow();
    if (foreground == nullptr) {
        return false;
    }
    wchar_t title[512]{};
    const int length = GetWindowTextW(foreground, title, static_cast<int>(std::size(title)));
    if (length <= 0) {
        return false;
    }
    return ContainsIgnoreCase(std::wstring(title, static_cast<size_t>(length)), node.detText);
}

struct WindowSearch {
    const std::wstring* needle = nullptr;
    bool found = false;
};

BOOL CALLBACK EnumWindowsForTitle(HWND hwnd, LPARAM lParam) {
    auto* search = reinterpret_cast<WindowSearch*>(lParam);
    wchar_t title[512]{};
    const int length = GetWindowTextW(hwnd, title, static_cast<int>(std::size(title)));
    if (length > 0 && ContainsIgnoreCase(std::wstring(title, static_cast<size_t>(length)), *search->needle)) {
        search->found = true;
        return FALSE;
    }
    return TRUE;
}

bool EvaluateWindowExists(const BlueprintNode& node) {
    if (TrimWhitespace(node.detText).empty()) {
        return false;
    }
    WindowSearch search;
    search.needle = &node.detText;
    EnumWindows(EnumWindowsForTitle, reinterpret_cast<LPARAM>(&search));
    return search.found;
}

bool EvaluateProcessRunning(const BlueprintNode& node) {
    const std::wstring needle = ToLower(TrimWhitespace(node.detText));
    if (needle.empty()) {
        return false;
    }
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return false;
    }
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (ToLower(entry.szExeFile).find(needle) != std::wstring::npos) {
                found = true;
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return found;
}

enum class SignalWaitOutcome {
    Received,
    Timeout,
    Stopped,
};

SignalWaitOutcome WaitForSignal(const BlueprintState& state, const BlueprintNode& node, int baseline,
                                HANDLE stopEvent) {
    auto countFor = [&state, &node]() -> int {
        const auto it = state.signalCounts.find(node.sigName);
        return it == state.signalCounts.end() ? 0 : it->second;
    };
    if (node.sigLatch && countFor() > 0) {
        return SignalWaitOutcome::Received;
    }
    const ULONGLONG startTick = GetTickCount64();
    for (;;) {
        if (countFor() > baseline) {
            return SignalWaitOutcome::Received;
        }
        int slice = 25;
        if (node.sigTimeoutMs > 0) {
            const ULONGLONG elapsed = GetTickCount64() - startTick;
            if (elapsed >= static_cast<ULONGLONG>(node.sigTimeoutMs)) {
                return SignalWaitOutcome::Timeout;
            }
            const int remaining = node.sigTimeoutMs - static_cast<int>(elapsed);
            slice = std::max(1, std::min(25, remaining));
        }
        if (!WaitInterruptible(stopEvent, slice)) {
            return SignalWaitOutcome::Stopped;
        }
    }
}

}  // namespace

bool IsKeyComboDown(const std::wstring& keyText) {
    KeyCombo combo{};
    if (!ParseKeyDownCombo(keyText, combo)) {
        return false;
    }
    if (combo.ctrl && !IsKeyDown(VK_CONTROL)) {
        return false;
    }
    if (combo.alt && !IsKeyDown(VK_MENU)) {
        return false;
    }
    if (combo.shift && !IsKeyDown(VK_SHIFT)) {
        return false;
    }
    if (combo.win && !IsKeyDown(VK_LWIN) && !IsKeyDown(VK_RWIN)) {
        return false;
    }
    if (combo.vk != 0 && !IsKeyDown(combo.vk)) {
        return false;
    }
    return combo.ctrl || combo.alt || combo.shift || combo.win || combo.vk != 0;
}

bool EvaluateCondition(const BlueprintNode& node, const BlueprintState& state) {
    switch (node.condKind) {
        case ConditionKind::VariableCompare:
            return EvaluateVariableCompare(node, state);
        case ConditionKind::TimeBetween:
            return EvaluateTimeBetween(node);
        case ConditionKind::SignalReceived:
            return EvaluateSignalReceived(node, state);
        case ConditionKind::KeyDown:
            return IsKeyComboDown(node.condKey);
        case ConditionKind::MouseInRect:
            return EvaluateMouseInRect(node);
        default:
            return false;
    }
}

bool EvaluateStateDetect(const BlueprintNode& node) {
    switch (node.detectKind) {
        case DetectKind::PixelColor:
            return EvaluatePixelColor(node);
        case DetectKind::ForegroundWindowTitle:
            return EvaluateForegroundWindowTitle(node);
        case DetectKind::WindowExists:
            return EvaluateWindowExists(node);
        case DetectKind::ProcessRunning:
            return EvaluateProcessRunning(node);
        default:
            return false;
    }
}

ExecResult RunBlueprint(const BlueprintGraph& graph, const LoopSettings& settings, HANDLE stopEvent,
                        const std::function<void(const BlueprintProgress&)>& onProgress, std::wstring* error,
                        BlueprintState* finalState) {
    auto fail = [&](const std::wstring& message) {
        if (error) {
            *error = message;
        }
        return ExecResult::Failed;
    };

    std::wstring validationError;
    if (!ValidateBlueprint(graph, &validationError)) {
        return fail(validationError);
    }

    const BlueprintNode* start = nullptr;
    for (const BlueprintNode& node : graph.nodes) {
        if (node.type == NodeType::Start) {
            start = &node;
            break;
        }
    }
    if (start == nullptr) {
        return fail(L"蓝图缺少「开始」节点。");
    }

    TimerResolution timerResolution;

    if (settings.startDelayMs > 0) {
        if (!WaitInterruptible(stopEvent, settings.startDelayMs)) {
            return ExecResult::Stopped;
        }
    }

    BlueprintState state;
    for (int round = 1; settings.loopCount <= 0 || round <= settings.loopCount; ++round) {
        int currentId = start->id;
        int visits = 0;
        bool roundFinished = false;
        while (!roundFinished) {
            if (!WaitInterruptible(stopEvent, 0)) {
                return ExecResult::Stopped;
            }
            const BlueprintNode* node = FindNode(graph, currentId);
            if (node == nullptr) {
                return fail(L"连线指向不存在的节点 #" + std::to_wstring(currentId) + L"。");
            }
            if (++visits > kMaxNodeVisitsPerRound) {
                return fail(L"单轮内节点执行次数超过上限（" + std::to_wstring(kMaxNodeVisitsPerRound) +
                            L"），可能存在死循环，请检查连线。");
            }
            if (onProgress) {
                onProgress(BlueprintProgress{round, node->id});
            }

            int port = 0;
            switch (node->type) {
                case NodeType::Start:
                    port = 0;
                    break;
                case NodeType::Action: {
                    std::wstring execError;
                    if (!ExecuteStep(node->action, stopEvent, &execError)) {
                        return fail(L"节点 #" + std::to_wstring(node->id) + L"（" + NodeTypeName(node->type) +
                                    L"）：" + execError);
                    }
                    if (!WaitInterruptible(stopEvent, 0)) {
                        return ExecResult::Stopped;
                    }
                    if (node->action.type != StepType::Delay && node->action.waitAfterMs > 0) {
                        if (!WaitInterruptible(stopEvent, node->action.waitAfterMs)) {
                            return ExecResult::Stopped;
                        }
                    }
                    port = 0;
                    break;
                }
                case NodeType::Condition:
                    port = EvaluateCondition(*node, state) ? 0 : 1;
                    break;
                case NodeType::StateDetect:
                    port = EvaluateStateDetect(*node) ? 0 : 1;
                    break;
                case NodeType::Broadcast: {
                    const int next = ++state.signalCounts[node->sigName];
                    state.signalPayloads[node->sigName] = node->sigPayload;
                    (void)next;
                    port = 0;
                    break;
                }
                case NodeType::WaitBroadcast: {
                    const auto it = state.signalCounts.find(node->sigName);
                    const int baseline = (it == state.signalCounts.end()) ? 0 : it->second;
                    const SignalWaitOutcome outcome = WaitForSignal(state, *node, baseline, stopEvent);
                    if (outcome == SignalWaitOutcome::Stopped) {
                        return ExecResult::Stopped;
                    }
                    port = (outcome == SignalWaitOutcome::Received) ? 0 : 1;
                    break;
                }
                case NodeType::SetVariable: {
                    long long value = 0;
                    const auto it = state.variables.find(node->varName);
                    if (it != state.variables.end()) {
                        value = it->second;
                    }
                    switch (node->varOp) {
                        case VarOp::Assign:
                            value = node->varValue;
                            break;
                        case VarOp::Add:
                            value += node->varValue;
                            break;
                        case VarOp::Sub:
                            value -= node->varValue;
                            break;
                        default:
                            value = node->varValue;
                            break;
                    }
                    value = std::max<long long>(-kMaxVarValue, std::min<long long>(kMaxVarValue, value));
                    state.variables[node->varName] = value;
                    port = 0;
                    break;
                }
                case NodeType::End:
                    roundFinished = true;
                    break;
                default:
                    return fail(L"节点 #" + std::to_wstring(node->id) + L" 类型无效。");
            }

            if (roundFinished) {
                break;
            }
            const int linkIndex = FindLinkIndex(graph, currentId, port);
            if (linkIndex < 0) {
                roundFinished = true; // An unconnected output ends this round.
                break;
            }
            currentId = graph.links[static_cast<size_t>(linkIndex)].toId;
        }

        const bool moreRounds = (settings.loopCount <= 0) || (round < settings.loopCount);
        if (moreRounds && settings.loopIntervalMs > 0) {
            if (!WaitInterruptible(stopEvent, settings.loopIntervalMs)) {
                return ExecResult::Stopped;
            }
        }
    }

    if (finalState != nullptr) {
        *finalState = state;
    }
    return ExecResult::Completed;
}

}  // namespace clickflow
