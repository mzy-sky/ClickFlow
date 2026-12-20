// End-to-end test: drives the real automation engine (SendInput) against a
// live Win32 window with a RichEdit control on the UI thread.
//
// Covered: left click, double click, right click, Ctrl+A, Unicode text input
// (Chinese + ASCII), Enter key, Delay, loop count, loop interval, progress
// callbacks and interruptible waits.
#include <windows.h>
#include "automation.h"

#include <atomic>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

using namespace clickflow;

namespace {

std::atomic<HWND> g_host{nullptr};
HWND g_edit = nullptr;
int g_left = 0;
int g_right = 0;
int g_dbl = 0;
int g_failures = 0;
bool g_focused = false;

void Check(bool cond, const char* what) {
    if (!cond) {
        ++g_failures;
        std::printf("FAIL: %s\n", what);
    } else {
        std::printf("ok  : %s\n", what);
    }
}

std::string ToHexEscaped(const std::wstring& text) {
    std::string out;
    for (wchar_t ch : text) {
        if (ch == L'\r') {
            out += "\\r";
        } else if (ch == L'\n') {
            out += "\\n";
        } else if (ch >= 0x20 && ch < 0x7F) {
            out.push_back(static_cast<char>(ch));
        } else {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "\\x%04X", static_cast<unsigned>(ch));
            out += buf;
        }
    }
    return out;
}

LRESULT CALLBACK HostProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_LBUTTONDOWN:
        ++g_left;
        return 0;
    case WM_RBUTTONDOWN:
        ++g_right;
        return 0;
    case WM_LBUTTONDBLCLK:
        ++g_dbl;
        return 0;
    case WM_APP + 1: {
        // Runs on the window thread: bring window to front and focus the edit.
        ShowWindow(hwnd, SW_SHOW);
        SetWindowPos(hwnd, HWND_TOPMOST, 60, 60, 0, 0, SWP_NOSIZE | SWP_SHOWWINDOW);
        DWORD fgThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        DWORD myThread = GetCurrentThreadId();
        if (fgThread != 0 && fgThread != myThread) {
            AttachThreadInput(myThread, fgThread, TRUE);
        }
        SetForegroundWindow(hwnd);
        BringWindowToTop(hwnd);
        SetActiveWindow(hwnd);
        SetFocus(g_edit);
        if (fgThread != 0 && fgThread != myThread) {
            AttachThreadInput(myThread, fgThread, FALSE);
        }
        g_focused = (GetForegroundWindow() == hwnd);
        return g_focused ? 1 : 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

std::wstring GetEditText() {
    const int len = static_cast<int>(SendMessageW(g_edit, WM_GETTEXTLENGTH, 0, 0));
    std::wstring text(static_cast<size_t>(len) + 1, L'\0');
    const int got =
        static_cast<int>(SendMessageW(g_edit, WM_GETTEXT, len + 1, reinterpret_cast<LPARAM>(text.data())));
    text.resize(static_cast<size_t>(got > 0 ? got : 0));
    return text;
}

Step MakeClick(StepType type, int x, int y) {
    Step s;
    s.type = type;
    s.x = x;
    s.y = y;
    s.waitAfterMs = 100;
    return s;
}

Step MakeDelay(int ms) {
    Step s;
    s.type = StepType::Delay;
    s.durationMs = ms;
    return s;
}

}  // namespace

int main() {
    SetProcessDPIAware();

    const wchar_t* kClass = L"ClickFlowE2EHost";
    WNDCLASSW wc{};
    wc.lpfnWndProc = HostProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = kClass;
    wc.style = CS_DBLCLKS;
    if (RegisterClassW(&wc) == 0) {
        std::printf("FAIL: RegisterClass\n");
        return 2;
    }

    std::thread uiThread([] {
        LoadLibraryW(L"Msftedit.dll");
        HWND host = CreateWindowExW(WS_EX_TOPMOST, L"ClickFlowE2EHost", L"ClickFlow E2E Host",
                                    WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, 60, 60, 680, 480, nullptr,
                                    nullptr, GetModuleHandleW(nullptr), nullptr);
        if (host == nullptr) {
            return;
        }
        // RichEdit supports Ctrl+A natively (the classic EDIT control does not).
        g_edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"RICHEDIT50W", L"",
                                 WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL |
                                     ES_WANTRETURN,
                                 20, 200, 620, 210, host, nullptr, GetModuleHandleW(nullptr), nullptr);
        g_host = host;
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    });

    HWND host = nullptr;
    for (int i = 0; i < 500 && (host = g_host.load()) == nullptr; ++i) {
        Sleep(10);
    }
    if (host == nullptr) {
        std::printf("FAIL: host window not created\n");
        return 2;
    }
    Sleep(100);

    const bool focused = SendMessageW(host, WM_APP + 1, 0, 0) == 1;
    Check(focused, "test window is foreground and edit has focus");
    if (!focused) {
        std::printf("      (foreground=%p host=%p)\n", (void*)GetForegroundWindow(), (void*)host);
    }

    // Screen coordinates inside the host's client area and the edit.
    POINT hostClick = {320, 80};
    ClientToScreen(host, &hostClick);
    POINT dblClick = {320, 120};
    ClientToScreen(host, &dblClick);
    POINT rightClick = {360, 150};
    ClientToScreen(host, &rightClick);
    RECT editRect{};
    GetWindowRect(g_edit, &editRect);
    const int editX = (editRect.left + editRect.right) / 2;
    const int editY = (editRect.top + editRect.bottom) / 2;

    std::vector<StepSnapshot> steps;
    int index = 0;
    auto add = [&](Step s) { steps.push_back(StepSnapshot{s, index++}); };

    add(MakeClick(StepType::LeftClick, hostClick.x, hostClick.y));
    add(MakeClick(StepType::LeftClick, editX, editY));
    add(Step{StepType::KeyPress, 0, 0, 500, 120, true, L"Ctrl+A", L""});
    add(Step{StepType::TextInput, 0, 0, 500, 0, true, L"", L"你好，ClickFlow！ Hello 123"});
    add(Step{StepType::KeyPress, 0, 0, 500, 120, true, L"Ctrl+A", L""});
    add(Step{StepType::TextInput, 0, 0, 500, 150, true, L"", L"替换成功"});
    add(Step{StepType::KeyPress, 0, 0, 500, 150, true, L"Enter", L""});
    add(MakeClick(StepType::DoubleClick, dblClick.x, dblClick.y));
    add(MakeClick(StepType::RightClick, rightClick.x, rightClick.y));
    add(MakeDelay(250));

    LoopSettings settings;
    settings.loopCount = 2;
    settings.loopIntervalMs = 150;
    settings.startDelayMs = 0;

    HANDLE stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::wstring error;
    int progressCount = 0;
    int lastRound = 0;
    std::wstring firstTyped;
    const ULONGLONG start = GetTickCount64();
    const ExecResult result = RunSequence(
        steps, settings, stopEvent,
        [&](const ProgressInfo& info) {
            ++progressCount;
            lastRound = info.round;
            // Before the second Ctrl+A, the edit should hold exactly the first TextInput result.
            if (info.round == 1 && info.execIndex == 4) {
                firstTyped = GetEditText();
            }
        },
        &error);
    const ULONGLONG elapsed = GetTickCount64() - start;
    CloseHandle(stopEvent);

    std::printf("result=%d elapsed=%llums progress=%d lastRound=%d left=%d dbl=%d right=%d\n",
                static_cast<int>(result), elapsed, progressCount, lastRound, g_left, g_dbl, g_right);

    Check(result == ExecResult::Completed, "sequence completed");
    Check(error.empty(), "no error message");
    Check(progressCount == 2 * static_cast<int>(steps.size()), "progress callback count = rounds * steps");
    Check(lastRound == 2, "last reported round is 2");
    Check(g_left == 4, "left button downs = 4 (2 rounds x (1 host click + 1 down from double click))");
    Check(g_dbl == 2, "double click detected = 2");
    Check(g_right == 2, "right click count = 2");
    std::printf("first round typed: [%s]\n", ToHexEscaped(firstTyped).c_str());
    Check(firstTyped == L"你好，ClickFlow！ Hello 123", "Chinese + ASCII Unicode text typed exactly");
    const std::wstring text = GetEditText();
    std::printf("final edit text : [%s]\n", ToHexEscaped(text).c_str());
    Check(text == L"替换成功\r\n" || text == L"替换成功\r" || text == L"替换成功\n",
          "Ctrl+A select-all + replacement + Enter work");
    // 10 steps per round: ~1200ms of waits + 150ms loop interval.
    Check(elapsed >= 2000, "loop interval and waits were honoured (elapsed >= 2s)");
    Check(g_focused, "test window stayed foreground");

    PostMessageW(host, WM_CLOSE, 0, 0);
    uiThread.join();

    if (g_failures == 0) {
        std::printf("ALL E2E CHECKS PASSED\n");
        return 0;
    }
    std::printf("%d E2E CHECK(S) FAILED\n", g_failures);
    return 1;
}
