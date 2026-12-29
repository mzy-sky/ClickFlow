#include <windows.h>

#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shellapi.h>

#include <string>

#include "app.h"
#include "ui_controls.h"

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCmd) {
    // The manifest already declares PerMonitorV2; this covers hosts that ignore it.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    INITCOMMONCONTROLSEX commonControls{sizeof(commonControls), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&commonControls);

    Gdiplus::GdiplusStartupInput gdiplusInput;
    ULONG_PTR gdiplusToken = 0;
    if (Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusInput, nullptr) != Gdiplus::Ok) {
        MessageBoxW(nullptr, L"无法初始化图形组件（GDI+）。", L"ClickFlow", MB_OK | MB_ICONERROR);
        return 1;
    }

    if (!clickflow::ui::RegisterControlClasses(instance)) {
        Gdiplus::GdiplusShutdown(gdiplusToken);
        MessageBoxW(nullptr, L"无法注册界面控件类。", L"ClickFlow", MB_OK | MB_ICONERROR);
        return 2;
    }

    // Optional first command line argument: a .cfas (or legacy .ini) file to open.
    std::wstring initialPath;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv != nullptr) {
        if (argc > 1 && argv[1] != nullptr) {
            initialPath = argv[1];
        }
        LocalFree(argv);
    }

    int exitCode = 0;
    {
        clickflow::App app;
        if (!app.Create(instance, showCmd, initialPath)) {
            exitCode = 3;
        } else {
            exitCode = app.RunMessageLoop();
        }
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    return exitCode;
}
