// UI smoke-test helper process.
// Usage: ClickFlowUiHost.exe <coords_file> <result_file> <lifetime_ms>
// Shows a topmost window with a RichEdit child, writes the screen coordinates
// of the edit center to <coords_file>, pumps messages for <lifetime_ms>, then
// writes the edit's text (UTF-8) to <result_file> and exits.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

HWND g_edit = nullptr;

void WriteTextFile(const std::wstring& path, const std::string& bytes) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    DWORD written = 0;
    WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    CloseHandle(file);
}

std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return std::string();
    }
    const int needed =
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring GetEditText() {
    const int len = static_cast<int>(SendMessageW(g_edit, WM_GETTEXTLENGTH, 0, 0));
    std::wstring text(static_cast<size_t>(len) + 1, L'\0');
    const int got =
        static_cast<int>(SendMessageW(g_edit, WM_GETTEXT, len + 1, reinterpret_cast<LPARAM>(text.data())));
    text.resize(static_cast<size_t>(got > 0 ? got : 0));
    return text;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 4) {
        return 2;
    }
    const std::wstring coordsPath = argv[1];
    const std::wstring resultPath = argv[2];
    const ULONGLONG lifetimeMs = static_cast<ULONGLONG>(_wtoi64(argv[3]));
    SetProcessDPIAware();

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"ClickFlowUiHost";
    if (RegisterClassW(&wc) == 0) {
        return 2;
    }
    LoadLibraryW(L"Msftedit.dll");
    HWND host = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ClickFlowUiHost", L"ClickFlow UI Host",
                                WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, 140, 140, 640, 420, nullptr,
                                nullptr, GetModuleHandleW(nullptr), nullptr);
    if (host == nullptr) {
        return 2;
    }
    g_edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"RICHEDIT50W", L"",
                             WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL, 10, 10, 604, 352,
                             host, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (g_edit == nullptr) {
        return 2;
    }
    ShowWindow(host, SW_SHOW);
    UpdateWindow(host);

    // Take foreground and focus the edit.
    DWORD fgThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    DWORD myThread = GetCurrentThreadId();
    if (fgThread != 0 && fgThread != myThread) {
        AttachThreadInput(myThread, fgThread, TRUE);
    }
    SetForegroundWindow(host);
    BringWindowToTop(host);
    SetActiveWindow(host);
    SetFocus(g_edit);
    if (fgThread != 0 && fgThread != myThread) {
        AttachThreadInput(myThread, fgThread, FALSE);
    }

    RECT rc{};
    GetWindowRect(g_edit, &rc);
    char coords[64];
    std::snprintf(coords, sizeof(coords), "%ld %ld\n", (rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2);
    WriteTextFile(coordsPath, coords);

    const ULONGLONG deadline = GetTickCount64() + lifetimeMs;
    bool running = true;
    while (running && GetTickCount64() < deadline) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (running) {
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 25, QS_ALLINPUT);
        }
    }

    WriteTextFile(resultPath, WideToUtf8(GetEditText()));
    DestroyWindow(host);
    return 0;
}
