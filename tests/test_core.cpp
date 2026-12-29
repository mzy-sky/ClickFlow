#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "automation.h"
#include "i18n.h"
#include "config.h"

using namespace clickflow;

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(condition)                                                           \
    do {                                                                           \
        ++g_checks;                                                                \
        if (!(condition)) {                                                        \
            ++g_failures;                                                          \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);       \
        }                                                                          \
    } while (false)

#define CHECK_MSG(condition, message)                                              \
    do {                                                                           \
        ++g_checks;                                                                \
        if (!(condition)) {                                                        \
            ++g_failures;                                                          \
            std::printf("FAIL %s:%d: %s (%s)\n", __FILE__, __LINE__, #condition, message); \
        }                                                                          \
    } while (false)

bool Contains(const std::wstring& text, const wchar_t* needle) {
    return text.find(needle) != std::wstring::npos;
}

bool SameStep(const Step& a, const Step& b) {
    return a.type == b.type && a.x == b.x && a.y == b.y && a.durationMs == b.durationMs &&
           a.waitAfterMs == b.waitAfterMs && a.enabled == b.enabled && a.key == b.key && a.text == b.text;
}

std::wstring TempFilePath(const wchar_t* name) {
    wchar_t directory[MAX_PATH]{};
    GetTempPathW(MAX_PATH, directory);
    return std::wstring(directory) + name;
}

void TestUtilities() {
    CHECK(ClampInt(5, 0, 10) == 5);
    CHECK(ClampInt(-5, 0, 10) == 0);
    CHECK(ClampInt(50, 0, 10) == 10);
    CHECK(ClampInt(5000000000LL, 0, 10) == 10);
    CHECK(TrimWhitespace(L"  \t hello  \r\n") == L"hello");
    CHECK(TrimWhitespace(L"　中文　") == L"中文");
    CHECK(TrimWhitespace(L"   ").empty());

    int value = 0;
    CHECK(TryParseInt(L"123", value) && value == 123);
    CHECK(TryParseInt(L"  -45 ", value) && value == -45);
    CHECK(TryParseInt(L"+8", value) && value == 8);
    CHECK(!TryParseInt(L"", value));
    CHECK(!TryParseInt(L"12a", value));
    CHECK(!TryParseInt(L"-", value));
    CHECK(TryParseInt(L"99999999999999999999", value) && value == 2147483647);
    CHECK(TryParseInt(L"-99999999999999999999", value) && value == (-2147483647 - 1));
}

void TestKeyParsing() {
    KeyCombo combo{};
    std::wstring error;

    CHECK(ParseKeyCombo(L"Ctrl+C", combo, &error));
    CHECK(combo.ctrl && !combo.alt && !combo.shift && !combo.win);
    CHECK(combo.vk == 'C');
    CHECK(combo.keyName == L"C");
    CHECK(KeyComboDisplay(combo) == L"Ctrl + C");

    CHECK(ParseKeyCombo(L"  ctrl + SHIFT + esc ", combo, &error));
    CHECK(combo.ctrl && combo.shift && !combo.alt);
    CHECK(combo.vk == VK_ESCAPE);
    CHECK(KeyComboDisplay(combo) == L"Ctrl + Shift + Esc");

    CHECK(ParseKeyCombo(L"Alt+Tab", combo, &error));
    CHECK(combo.alt && combo.vk == VK_TAB);
    CHECK(KeyComboDisplay(combo) == L"Alt + Tab");

    CHECK(ParseKeyCombo(L"Win+R", combo, &error));
    CHECK(combo.win && combo.vk == 'R');
    CHECK(KeyComboDisplay(combo) == L"Win + R");

    CHECK(ParseKeyCombo(L"Enter", combo, &error) && combo.vk == VK_RETURN && combo.keyName == L"Enter");
    CHECK(ParseKeyCombo(L"回车", combo, &error) && combo.vk == VK_RETURN);
    CHECK(ParseKeyCombo(L"空格键", combo, &error) && combo.vk == VK_SPACE);
    CHECK(ParseKeyCombo(L"backspace", combo, &error) && combo.vk == VK_BACK);
    CHECK(ParseKeyCombo(L"Del", combo, &error) && combo.vk == VK_DELETE && combo.extended);
    CHECK(ParseKeyCombo(L"PageDown", combo, &error) && combo.vk == VK_NEXT && combo.extended);
    CHECK(ParseKeyCombo(L"Up", combo, &error) && combo.vk == VK_UP && combo.extended);
    CHECK(ParseKeyCombo(L"Num5", combo, &error) && combo.vk == VK_NUMPAD5);

    CHECK(ParseKeyCombo(L"F1", combo, &error) && combo.vk == VK_F1);
    CHECK(ParseKeyCombo(L"f12", combo, &error) && combo.vk == VK_F12 && combo.keyName == L"F12");
    CHECK(ParseKeyCombo(L"F24", combo, &error) && combo.vk == VK_F24);
    CHECK(!ParseKeyCombo(L"F25", combo, &error));
    CHECK(!ParseKeyCombo(L"F0", combo, &error));

    CHECK(ParseKeyCombo(L"a", combo, &error) && combo.vk == 'A' && !combo.shift && combo.keyName == L"A");
    CHECK(ParseKeyCombo(L"A", combo, &error) && combo.vk == 'A');
    CHECK(ParseKeyCombo(L"7", combo, &error) && combo.vk == '7');
    CHECK(ParseKeyCombo(L"Ctrl+Alt+Delete", combo, &error));
    CHECK(combo.ctrl && combo.alt && combo.vk == VK_DELETE && combo.extended);
    CHECK(KeyComboDisplay(combo) == L"Ctrl + Alt + Delete");

    // Symbols are resolved against the active keyboard layout.
    const SHORT semicolon = VkKeyScanW(L';');
    if (semicolon != -1) {
        CHECK(ParseKeyCombo(L";", combo, &error));
        CHECK(combo.vk == static_cast<WORD>(LOBYTE(semicolon)));
        CHECK(combo.keyName == L";");
    }
    const SHORT plus = VkKeyScanW(L'+');
    if (plus != -1) {
        CHECK(ParseKeyCombo(L"Ctrl++", combo, &error));
        CHECK(combo.ctrl);
        CHECK(combo.vk == static_cast<WORD>(LOBYTE(plus)));
        CHECK(combo.keyName == L"Plus");
        CHECK(combo.shift == ((HIBYTE(plus) & 1) != 0));
        CHECK(ParseKeyCombo(L"+", combo, &error));
        CHECK(combo.vk == static_cast<WORD>(LOBYTE(plus)));
        CHECK(ParseKeyCombo(L"Ctrl+Plus", combo, &error));
        CHECK(combo.ctrl && combo.vk == static_cast<WORD>(LOBYTE(plus)));
        CHECK(ParseKeyCombo(L"Shift++", combo, &error));
        CHECK(combo.shift && combo.keyName == L"Plus");
    }

    CHECK(!ParseKeyCombo(L"", combo, &error));
    CHECK(!error.empty());
    CHECK(!ParseKeyCombo(L"   ", combo, &error));
    CHECK(!ParseKeyCombo(L"Ctrl", combo, &error));
    CHECK(Contains(error, L"缺少主键"));
    CHECK(!ParseKeyCombo(L"Ctrl+Alt", combo, &error));
    CHECK(ParseKeyCombo(L"Ctrl+", combo, &error) && combo.ctrl && combo.keyName == L"Plus");
    CHECK(!ParseKeyCombo(L"Foo", combo, &error));
    CHECK(!ParseKeyCombo(L"Ctrl+Banana", combo, &error));
    CHECK(!ParseKeyCombo(L"Hyper+C", combo, &error));
    CHECK(Contains(error, L"修饰键"));
    CHECK(!ParseKeyCombo(L"Ctrl+中文", combo, &error));
    CHECK(!ParseKeyCombo(L"++", combo, &error));

    // Display fallback keeps the raw text when parsing fails.
    CHECK(ParseKeyDisplay(L"Ctrl+C") == L"Ctrl + C");
    CHECK(ParseKeyDisplay(L"  Foo  ") == L"Foo");
    CHECK(ParseKeyDisplay(L"   ") == L"未填写");
}

Step MakeStep(StepType type) {
    Step step;
    step.type = type;
    switch (type) {
        case StepType::LeftClick:
        case StepType::DoubleClick:
        case StepType::RightClick:
        case StepType::Move:
            step.x = 100;
            step.y = 200;
            step.waitAfterMs = 150;
            break;
        case StepType::KeyPress:
            step.key = L"Ctrl+C";
            step.waitAfterMs = 120;
            break;
        case StepType::TextInput:
            step.text = L"你好 ClickFlow";
            step.waitAfterMs = 80;
            break;
        case StepType::Delay:
            step.durationMs = 500;
            break;
        default:
            break;
    }
    return step;
}

void TestStepFormattingAndValidation() {
    CHECK(std::wstring(StepTypeName(StepType::LeftClick)) == L"左键单击");
    CHECK(std::wstring(StepTypeName(StepType::Delay)) == L"延时");
    CHECK(StepUsesCoords(StepType::LeftClick));
    CHECK(StepUsesCoords(StepType::Move));
    CHECK(!StepUsesCoords(StepType::KeyPress));
    CHECK(IsValidStepType(0) && IsValidStepType(kStepTypeCount - 1));
    CHECK(!IsValidStepType(-1) && !IsValidStepType(kStepTypeCount));

    Step click = MakeStep(StepType::LeftClick);
    CHECK(FormatStepParameter(click) == L"(100, 200)");
    CHECK(FormatStepWait(click) == L"150 ms");
    CHECK(Contains(FormatStepPreview(click), L"单击鼠标左键"));
    CHECK(Contains(FormatStepPreview(click), L"完成后等待 150 ms"));

    Step key = MakeStep(StepType::KeyPress);
    CHECK(FormatStepParameter(key) == L"Ctrl + C");
    CHECK(Contains(FormatStepPreview(key), L"Ctrl + C"));

    Step text = MakeStep(StepType::TextInput);
    CHECK(Contains(FormatStepParameter(text), L"你好 ClickFlow"));
    CHECK(Contains(FormatStepPreview(text), L"输入文本"));

    Step delay = MakeStep(StepType::Delay);
    CHECK(FormatStepParameter(delay) == L"等待 500 ms");
    CHECK(FormatStepWait(delay) == L"—");
    CHECK(Contains(FormatStepPreview(delay), L"等待 500 ms"));

    // Long text is truncated for list display without crashing.
    Step longText = MakeStep(StepType::TextInput);
    longText.text = std::wstring(600, L'字');
    CHECK(FormatStepParameter(longText).size() < 60);

    std::wstring error;
    std::vector<Step> steps;
    CHECK(!ValidateSequence(steps, &error));
    CHECK(Contains(error, L"至少需要启用一个步骤"));

    steps.push_back(click);
    CHECK(ValidateSequence(steps, &error));

    steps[0].enabled = false;
    CHECK(!ValidateSequence(steps, &error));

    steps.push_back(MakeStep(StepType::KeyPress));
    steps[1].key = L"Bad+Key";
    steps[0].enabled = true;
    CHECK(!ValidateSequence(steps, &error));
    CHECK(Contains(error, L"第 2 步"));

    steps[1].key = L"Ctrl+Shift+Esc";
    CHECK(ValidateSequence(steps, &error));

    steps[0].x = kMaxCoordAbs + 1;
    CHECK(!ValidateSequence(steps, &error));

    // A key step with an empty key fails cleanly without calling SendInput.
    Step badKey = MakeStep(StepType::KeyPress);
    badKey.key = L"";
    std::wstring execError;
    CHECK(!ExecuteStep(badKey, nullptr, &execError));
    CHECK(Contains(execError, L"按键格式无效"));
}

void TestEmptyTextAndDelay() {
    Step text;
    text.type = StepType::TextInput;
    CHECK(ExecuteStep(text, nullptr, nullptr));

    Step delay;
    delay.type = StepType::Delay;
    delay.durationMs = 15;
    const auto start = std::chrono::steady_clock::now();
    CHECK(ExecuteStep(delay, nullptr, nullptr));
    const auto elapsed =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    CHECK(elapsed >= 10);
    CHECK(elapsed < 500);
}

void TestRunSequenceTiming() {
    std::vector<StepSnapshot> steps;
    Step delay;
    delay.type = StepType::Delay;
    delay.durationMs = 4;
    steps.push_back(StepSnapshot{delay, 0});
    Step delay2 = delay;
    delay2.durationMs = 4;
    steps.push_back(StepSnapshot{delay2, 1});

    LoopSettings settings;
    settings.loopCount = 2;
    settings.loopIntervalMs = 3;
    settings.startDelayMs = 2;

    HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(stop != nullptr);
    std::vector<ProgressInfo> progress;
    std::wstring error;
    const ExecResult result = RunSequence(
        steps, settings, stop, [&progress](const ProgressInfo& info) { progress.push_back(info); }, &error);
    CHECK(result == ExecResult::Completed);
    CHECK(progress.size() == 4);
    if (progress.size() == 4) {
        CHECK(progress[0].round == 1 && progress[0].execIndex == 0 && progress[0].originalIndex == 0);
        CHECK(progress[1].round == 1 && progress[1].execIndex == 1 && progress[1].originalIndex == 1);
        CHECK(progress[2].round == 2 && progress[2].execIndex == 0);
        CHECK(progress[3].round == 2 && progress[3].execIndex == 1);
    }

    // Infinite loop stops promptly when the manual-reset event is signalled.
    Step longDelay;
    longDelay.type = StepType::Delay;
    longDelay.durationMs = 200;
    std::vector<StepSnapshot> infinite{StepSnapshot{longDelay, 0}};
    settings.loopCount = 0;
    settings.loopIntervalMs = 200;
    settings.startDelayMs = 0;
    ResetEvent(stop);
    std::atomic<int> callCount{0};
    std::thread stopper([stop]() {
        Sleep(30);
        SetEvent(stop);
    });
    const auto begin = std::chrono::steady_clock::now();
    const ExecResult stopped =
        RunSequence(infinite, settings, stop, [&callCount](const ProgressInfo&) { ++callCount; }, nullptr);
    const auto stopMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count();
    stopper.join();
    CloseHandle(stop);
    CHECK(stopped == ExecResult::Stopped);
    CHECK(callCount.load() == 1);
    CHECK(stopMs < 600);

    // Empty sequence is a failure, start delay is interruptible.
    std::vector<StepSnapshot> empty;
    settings.loopCount = 1;
    std::wstring emptyError;
    CHECK(RunSequence(empty, settings, nullptr, nullptr, &emptyError) == ExecResult::Failed);
    CHECK(Contains(emptyError, L"没有可执行的步骤"));
}

void TestConfigRoundTrip() {
    const std::wstring path = TempFilePath(L"clickflow_unit_roundtrip.ini");
    DeleteFileW(path.c_str());

    AppConfig original;
    original.loopCount = 12;
    original.loopIntervalMs = 750;
    original.startDelaySec = 4;
    original.minimizeOnStart = false;

    Step click;
    click.type = StepType::LeftClick;
    click.x = 1920;
    click.y = 1080;
    click.waitAfterMs = 250;
    click.enabled = true;
    click.key = L"";
    click.text = L"";
    original.steps.push_back(click);

    Step key;
    key.type = StepType::KeyPress;
    key.key = L"Ctrl+Shift+Esc";
    key.waitAfterMs = 0;
    key.enabled = false;
    original.steps.push_back(key);

    Step text;
    text.type = StepType::TextInput;
    text.text = L"你好，世界 = test\\path with  two spaces";
    text.waitAfterMs = 300;
    text.enabled = true;
    original.steps.push_back(text);

    Step delay;
    delay.type = StepType::Delay;
    delay.durationMs = 1234;
    original.steps.push_back(delay);

    std::wstring error;
    CHECK(SaveConfigFile(path, original, &error));
    CHECK(error.empty());

    // The file starts with a UTF-8 BOM.
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(file != INVALID_HANDLE_VALUE);
    if (file != INVALID_HANDLE_VALUE) {
        unsigned char bom[3]{};
        DWORD read = 0;
        ReadFile(file, bom, 3, &read, nullptr);
        CloseHandle(file);
        CHECK(read == 3 && bom[0] == 0xEF && bom[1] == 0xBB && bom[2] == 0xBF);
    }

    AppConfig loaded;
    loaded.loopCount = 99;
    loaded.steps.push_back(MakeStep(StepType::RightClick));
    CHECK(LoadConfigFile(path, loaded, &error));
    CHECK(loaded.loopCount == original.loopCount);
    CHECK(loaded.loopIntervalMs == original.loopIntervalMs);
    CHECK(loaded.startDelaySec == original.startDelaySec);
    CHECK(loaded.minimizeOnStart == original.minimizeOnStart);
    CHECK(loaded.steps.size() == original.steps.size());
    if (loaded.steps.size() == original.steps.size()) {
        for (size_t i = 0; i < original.steps.size(); ++i) {
            CHECK(SameStep(loaded.steps[i], original.steps[i]));
        }
    }

    // Saving again replaces the existing file.
    original.loopCount = 1;
    original.steps.pop_back();
    CHECK(SaveConfigFile(path, original, &error));
    AppConfig reloaded;
    CHECK(LoadConfigFile(path, reloaded, &error));
    CHECK(reloaded.loopCount == 1);
    CHECK(reloaded.steps.size() == 3);

    DeleteFileW(path.c_str());
}

void TestConfigEdgeCases() {
    std::wstring error;
    AppConfig config;

    const std::wstring missing = TempFilePath(L"clickflow_unit_missing_12345.ini");
    DeleteFileW(missing.c_str());
    CHECK(!LoadConfigFile(missing, config, &error));
    CHECK(Contains(error, L"尚未创建"));

    const std::wstring path = TempFilePath(L"clickflow_unit_edges.ini");
    auto writeFile = [&path](const char* content, DWORD size) {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD written = 0;
        if (file != INVALID_HANDLE_VALUE) {
            WriteFile(file, content, size, &written, nullptr);
            CloseHandle(file);
        }
    };

    const char badVersion[] = "version=2\r\nstep_count=0\r\n";
    writeFile(badVersion, static_cast<DWORD>(sizeof(badVersion) - 1));
    CHECK(!LoadConfigFile(path, config, &error));
    CHECK(Contains(error, L"版本"));

    const char emptyFile[] = "";
    writeFile(emptyFile, 0);
    CHECK(!LoadConfigFile(path, config, &error));

    // Unknown keys are ignored; out-of-range values are clamped; unknown step types fall back.
    const char tolerant[] =
        "version=1\r\n"
        "# comment\r\n"
        "loop_count=99999999\r\n"
        "loop_interval_ms=-5\r\n"
        "start_delay_sec=999999\r\n"
        "step_count=2\r\n"
        "step.0.type=99\r\n"
        "step.0.x=9999999\r\n"
        "step.0.y=-9999999\r\n"
        "step.0.wait=99999999\r\n"
        "step.0.key=plain+key\r\n"
        "step.0.enabled=0\r\n"
        "unknown=value\r\n"
        "step.1.type=6\r\n"
        "step.1.duration=-50\r\n"
        "step.2.type=0\r\n";
    writeFile(tolerant, static_cast<DWORD>(sizeof(tolerant) - 1));
    CHECK(LoadConfigFile(path, config, &error));
    CHECK(config.loopCount == kMaxRounds);
    CHECK(config.loopIntervalMs == 0);
    CHECK(config.startDelaySec == kMaxStartDelaySec);
    CHECK(config.steps.size() == 2); // step 2 is beyond step_count
    if (config.steps.size() == 2) {
        CHECK(config.steps[0].type == StepType::LeftClick);
        CHECK(config.steps[0].x == kMaxCoordAbs);
        CHECK(config.steps[0].y == -kMaxCoordAbs);
        CHECK(config.steps[0].waitAfterMs == kMaxWaitMs);
        CHECK(config.steps[0].key == L"plain+key");
        CHECK(!config.steps[0].enabled);
        CHECK(config.steps[1].type == StepType::Delay);
        CHECK(config.steps[1].durationMs == 0);
    }

    // Truncated step list: declared count larger than actual entries.
    const char truncated[] = "version=1\r\nstep_count=5\r\nstep.0.type=6\r\nstep.0.duration=10\r\n";
    writeFile(truncated, static_cast<DWORD>(sizeof(truncated) - 1));
    CHECK(LoadConfigFile(path, config, &error));
    CHECK(config.steps.size() == 1);
    if (!config.steps.empty()) {
        CHECK(config.steps[0].type == StepType::Delay && config.steps[0].durationMs == 10);
    }

    DeleteFileW(path.c_str());
}

}  // namespace

int main() {
    SetLanguage(Language::ZhCN);
    TestUtilities();
    TestKeyParsing();
    TestStepFormattingAndValidation();
    TestEmptyTextAndDelay();
    TestRunSequenceTiming();
    TestConfigRoundTrip();
    TestConfigEdgeCases();

    std::printf("\n%d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
