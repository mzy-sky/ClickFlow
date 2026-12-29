#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

namespace clickflow {

constexpr int kMaxSteps = 200;
constexpr int kMaxRounds = 1000000;
constexpr int kMaxWaitMs = 3600000;      // 1 hour
constexpr int kMaxStartDelaySec = 3600;  // 1 hour
constexpr int kMaxTextLen = 512;
constexpr int kMaxKeyLen = 64;
constexpr int kMaxCoordAbs = 100000;

enum class StepType : int {
    LeftClick = 0,
    DoubleClick = 1,
    RightClick = 2,
    Move = 3,
    KeyPress = 4,
    TextInput = 5,
    Delay = 6,
};

constexpr int kStepTypeCount = 7;

struct Step {
    StepType type = StepType::LeftClick;
    int x = 0;
    int y = 0;
    int durationMs = 500;  // Delay step: how long to wait
    int waitAfterMs = 200; // Extra pause after this step (ignored for Delay)
    bool enabled = true;
    std::wstring key;      // KeyPress: e.g. "Ctrl+C", "Enter"
    std::wstring text;     // TextInput: Unicode text
};

struct StepSnapshot {
    Step step;
    int originalIndex = 0;
};

struct LoopSettings {
    int loopCount = 0;        // 0 = infinite
    int loopIntervalMs = 300; // Pause between complete rounds
    int startDelayMs = 2000;  // Grace period before the first step
};

struct ProgressInfo {
    int round = 1;
    int execIndex = 0;
    int execCount = 0;
    int originalIndex = 0;
};

enum class ExecResult {
    Completed = 0,
    Stopped = 1,
    Failed = 2,
};

struct KeyCombo {
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
    bool win = false;
    WORD vk = 0;
    bool extended = false;
    std::wstring keyName; // Canonical display name, e.g. "C", "Enter", "F5"
};

// ---------------------------------------------------------------------------
// Small utilities
// ---------------------------------------------------------------------------
int ClampInt(long long value, int lo, int hi);
std::wstring TrimWhitespace(const std::wstring& text);
bool TryParseInt(const std::wstring& text, int& out);
std::wstring FormatInt(int value);

// ---------------------------------------------------------------------------
// Step metadata / key parsing / summaries
// ---------------------------------------------------------------------------
const wchar_t* StepTypeName(StepType type);
bool IsValidStepType(int value);
bool StepUsesCoords(StepType type);
std::wstring ChooseDefaultKey(int variant = 0);

// Parses "Ctrl+C", "Alt+Tab", "Enter", "F5", "Ctrl++" and similar expressions.
bool ParseKeyCombo(const std::wstring& input, KeyCombo& out, std::wstring* error = nullptr);
std::wstring KeyComboDisplay(const KeyCombo& combo);
std::wstring ParseKeyDisplay(const std::wstring& input);

// Checks one step's parameters (ignores `enabled`). Returns false and fills
// `error` with a short message (no "第 N 步：" prefix) for the first problem.
bool ValidateStepFields(const Step& step, std::wstring* error = nullptr);

// Checks every enabled step. Returns false and fills `error` for the first problem.
bool ValidateSequence(const std::vector<Step>& steps, std::wstring* error = nullptr);

// Text used by the list view / preview card.
std::wstring FormatStepParameter(const Step& step);
std::wstring FormatStepWait(const Step& step);
std::wstring FormatStepPreview(const Step& step);

// ---------------------------------------------------------------------------
// Execution engine
// ---------------------------------------------------------------------------
bool WaitInterruptible(HANDLE stopEvent, int ms);

// Executes one step. `stopEvent` makes holds/delays interruptible.
bool ExecuteStep(const Step& step, HANDLE stopEvent, std::wstring* error = nullptr);

// Runs all steps in order for `settings.loopCount` rounds (0 = until stopped).
// `onProgress` is invoked before each step. `stopEvent` must be a manual-reset event.
ExecResult RunSequence(const std::vector<StepSnapshot>& steps, const LoopSettings& settings, HANDLE stopEvent,
                       const std::function<void(const ProgressInfo&)>& onProgress, std::wstring* error = nullptr);

}  // namespace clickflow
