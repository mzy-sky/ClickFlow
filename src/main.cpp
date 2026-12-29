#include <windows.h>

#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shellapi.h>

#include <string>

#include "app.h"
#include "i18n.h"
#include "ui_controls.h"

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCmd) {
    // The manifest already declares PerMonitorV2; this covers hosts that ignore it.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    // Command line: [--lang CODE] [file.cfas]
    std::wstring initialPath;
    std::wstring cliLanguage;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv != nullptr) {
        for (int i = 1; i < argc && argv[i] != nullptr; ++i) {
            const std::wstring arg = argv[i];
            if (arg == L"--lang" && i + 1 < argc && argv[i + 1] != nullptr) {
                cliLanguage = argv[++i];
            } else if (initialPath.empty() && !arg.empty() && arg[0] != L'-') {
                initialPath = arg;
            }
        }
        LocalFree(argv);
    }

    // Pick up the UI language (--lang overrides the persisted preference) before
    // any window or message box is shown.
    {
        clickflow::AppPreferences prefs;
        std::wstring prefError;
        if (clickflow::LoadPreferences(prefs, &prefError) && !prefs.language.empty()) {
            clickflow::Language lang = clickflow::Language::EnUS;
            if (clickflow::ParseLanguageCode(prefs.language, lang)) {
                clickflow::SetLanguage(lang);
            }
        }
        clickflow::Language cliLang = clickflow::Language::EnUS;
        if (!cliLanguage.empty() && clickflow::ParseLanguageCode(cliLanguage, cliLang)) {
            clickflow::SetLanguage(cliLang);
        }
    }

    INITCOMMONCONTROLSEX commonControls{sizeof(commonControls), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&commonControls);

    Gdiplus::GdiplusStartupInput gdiplusInput;
    ULONG_PTR gdiplusToken = 0;
    if (Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusInput, nullptr) != Gdiplus::Ok) {
        MessageBoxW(nullptr, clickflow::Tr(L"无法初始化图形组件（GDI+）。"), L"ClickFlow", MB_OK | MB_ICONERROR);
        return 1;
    }

    if (!clickflow::ui::RegisterControlClasses(instance)) {
        Gdiplus::GdiplusShutdown(gdiplusToken);
        MessageBoxW(nullptr, clickflow::Tr(L"无法注册界面控件类。"), L"ClickFlow", MB_OK | MB_ICONERROR);
        return 2;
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
