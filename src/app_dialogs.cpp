#include "app.h"

#include <commdlg.h>
#include <windowsx.h>

#include <algorithm>
#include <cwchar>
#include <functional>

#include "i18n.h"
#include "ui_paint.h"

namespace clickflow {

using namespace paint;

namespace {

constexpr wchar_t kModalClass[] = L"ClickFlowModalDialog";
constexpr wchar_t kAppVersion[] = L"1.2.0";

struct ModalContext {
    std::function<void(HWND)> build;
    std::function<void(HWND, int)> command;
    std::function<bool(HWND)> accept;
    HWND focus = nullptr;
};

LRESULT CALLBACK ModalWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* ctx = reinterpret_cast<ModalContext*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        ctx = reinterpret_cast<ModalContext*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ctx));
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (ctx == nullptr) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    switch (msg) {
        case WM_CREATE:
            if (ctx->build) {
                ctx->build(hwnd);
            }
            return 0;
        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkColor(dc, RGB(255, 255, 255));
            SetTextColor(dc, RGB(0x33, 0x41, 0x55));
            return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
        }
        case WM_CTLCOLOREDIT: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkColor(dc, RGB(255, 255, 255));
            SetTextColor(dc, RGB(0x1E, 0x29, 0x3B));
            return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
        }
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            const int code = HIWORD(wParam);
            if (code == BN_CLICKED) {
                if (id == IDOK) {
                    if (!ctx->accept || ctx->accept(hwnd)) {
                        DestroyWindow(hwnd);
                    }
                } else if (id == IDCANCEL) {
                    DestroyWindow(hwnd);
                } else if (ctx->command) {
                    ctx->command(hwnd, id);
                }
            }
            return 0;
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_NCDESTROY:
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool RegisterModalClass(HINSTANCE instance) {
    static bool registered = false;
    if (registered) {
        return true;
    }
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = ModalWndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
    wc.lpszClassName = kModalClass;
    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }
    registered = true;
    return true;
}

HWND ShowModalPopup(HINSTANCE instance, HWND owner, int dpi, const wchar_t* title, int logicalW, int logicalH,
                    ModalContext& ctx) {
    if (!RegisterModalClass(instance)) {
        return nullptr;
    }
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    const DWORD exStyle = WS_EX_DLGMODALFRAME;
    RECT wr{0, 0, MulDiv(logicalW, dpi, 96), MulDiv(logicalH, dpi, 96)};
    AdjustWindowRectExForDpi(&wr, style, FALSE, exStyle, static_cast<UINT>(dpi));
    const int w = wr.right - wr.left;
    const int h = wr.bottom - wr.top;
    RECT orc{};
    GetWindowRect(owner, &orc);
    const int x = orc.left + ((orc.right - orc.left) - w) / 2;
    const int y = orc.top + ((orc.bottom - orc.top) - h) / 2;
    HWND popup = CreateWindowExW(exStyle, kModalClass, title, style, x, y, w, h, owner, nullptr, instance, &ctx);
    if (popup == nullptr) {
        return nullptr;
    }
    EnableWindow(owner, FALSE);
    ShowWindow(popup, SW_SHOW);
    UpdateWindow(popup);
    SetForegroundWindow(popup);
    if (ctx.focus != nullptr) {
        SetFocus(ctx.focus);
    }
    MSG msg{};
    while (IsWindow(popup) && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(popup, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    return popup;
}

std::wstring FileNameOf(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

bool HasIniExtension(const std::wstring& path) {
    const std::wstring name = FileNameOf(path);
    const size_t dot = name.find_last_of(L'.');
    if (dot == std::wstring::npos) {
        return false;
    }
    std::wstring ext = name.substr(dot);
    for (wchar_t& ch : ext) {
        if (ch >= L'A' && ch <= L'Z') {
            ch = static_cast<wchar_t>(ch - L'A' + L'a');
        }
    }
    return ext == L".ini";
}

std::wstring SanitizeFileName(const std::wstring& name) {
    std::wstring out;
    out.reserve(name.size());
    for (wchar_t ch : name) {
        if (wcschr(L"\\/:*?\"<>|", ch) != nullptr || ch < 0x20) {
            out.push_back(L'_');
        } else {
            out.push_back(ch);
        }
    }
    if (out.empty()) {
        out = Tr(L"未命名");
    }
    return out;
}

}  // namespace

// ===========================================================================
// Navigation bar
// ===========================================================================
int App::HitTestNav(const POINT& logicalPt) const {
    for (int i = 0; i < static_cast<int>(NavItem::Count); ++i) {
        if (PtInRect(&m_.navItem[i], logicalPt) != FALSE) {
            return i;
        }
    }
    return -1;
}

void App::OnNavClick(int item) {
    if (item < 0 || item >= static_cast<int>(NavItem::Count)) {
        return;
    }
    switch (static_cast<NavItem>(item)) {
        case NavItem::Create:
            ShowNavCreateMenu();
            break;
        case NavItem::Open:
            ShowNavOpenMenu();
            break;
        case NavItem::Export:
            ShowNavExportMenu();
            break;
        case NavItem::Prefs:
            OnNavCommand(NavCmd::Preferences);
            break;
        case NavItem::Help: {
            HMENU menu = CreatePopupMenu();
            if (menu == nullptr) {
                return;
            }
            AppendMenuW(menu, MF_STRING, static_cast<UINT_PTR>(NavCmd::HelpGuide), Tr(L"使用帮助\t查看快捷键、蓝图操作与节点说明"));
            AppendMenuW(menu, MF_STRING, static_cast<UINT_PTR>(NavCmd::About), Tr(L"关于 ClickFlow\t版本与项目信息"));
            RECT r = Px(m_.navItem[item]);
            MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&r), 2);
            SetForegroundWindow(hwnd_);
            const int cmd = static_cast<int>(TrackPopupMenuEx(
                menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, r.left,
                r.bottom + S(2), hwnd_, nullptr));
            PostMessageW(hwnd_, WM_NULL, 0, 0);
            DestroyMenu(menu);
            if (cmd != 0) {
                OnNavCommand(static_cast<NavCmd>(cmd));
            }
            break;
        }
        default:
            break;
    }
}

void App::ShowNavCreateMenu() {
    if (running_ || stopping_) {
        SetTransientStatus(Tr(L"运行中无法新建文档，请先停止运行"), StatusKind::Warning, 2000);
        return;
    }
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        return;
    }
    AppendMenuW(menu, MF_STRING, static_cast<UINT_PTR>(NavCmd::NewScript), Tr(L"新建顺序脚本\t空白脚本，按步骤顺序循环执行"));
    AppendMenuW(menu, MF_STRING, static_cast<UINT_PTR>(NavCmd::NewBlueprint), Tr(L"新建规则蓝图\t节点图 + 连线，支持条件与分支"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, static_cast<UINT_PTR>(NavCmd::NewSample), Tr(L"示例蓝图\t包含变量、判断、广播与等待的示例"));
    RECT r = Px(m_.navItem[static_cast<int>(NavItem::Create)]);
    MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&r), 2);
    SetForegroundWindow(hwnd_);
    const int cmd = static_cast<int>(TrackPopupMenuEx(
        menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, r.left, r.bottom + S(2),
        hwnd_, nullptr));
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (cmd != 0) {
        OnNavCommand(static_cast<NavCmd>(cmd));
    }
}

void App::ShowNavOpenMenu() {
    if (running_ || stopping_) {
        SetTransientStatus(Tr(L"运行中无法打开文档，请先停止运行"), StatusKind::Warning, 2000);
        return;
    }
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        return;
    }
    AppendMenuW(menu, MF_STRING, static_cast<UINT_PTR>(NavCmd::OpenFile), Tr(L"打开文件…\t打开 .cfas 脚本或规则蓝图"));
    AppendMenuW(menu, MF_STRING, static_cast<UINT_PTR>(NavCmd::ImportLegacy), Tr(L"导入旧版配置…\t将 v1.0 的 config.ini 导入为顺序脚本"));
    RECT r = Px(m_.navItem[static_cast<int>(NavItem::Open)]);
    MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&r), 2);
    SetForegroundWindow(hwnd_);
    const int cmd = static_cast<int>(TrackPopupMenuEx(
        menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, r.left, r.bottom + S(2),
        hwnd_, nullptr));
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (cmd != 0) {
        OnNavCommand(static_cast<NavCmd>(cmd));
    }
}

void App::ShowNavExportMenu() {
    if (running_ || stopping_) {
        SetTransientStatus(Tr(L"运行中无法导出文档，请先停止运行"), StatusKind::Warning, 2000);
        return;
    }
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        return;
    }
    AppendMenuW(menu, MF_STRING, static_cast<UINT_PTR>(NavCmd::ExportCfas), Tr(L"导出为 .cfas…\t保存当前顺序脚本或规则蓝图"));
    const UINT legacyFlags = MF_STRING | (IsBlueprintMode() ? MF_GRAYED : 0);
    AppendMenuW(menu, legacyFlags, static_cast<UINT_PTR>(NavCmd::ExportLegacy),
                Tr(L"导出为旧版 .ini…\t仅顺序脚本可用，兼容 v1.0"));
    RECT r = Px(m_.navItem[static_cast<int>(NavItem::Export)]);
    MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&r), 2);
    SetForegroundWindow(hwnd_);
    const int cmd = static_cast<int>(TrackPopupMenuEx(
        menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, r.left, r.bottom + S(2),
        hwnd_, nullptr));
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (cmd != 0) {
        OnNavCommand(static_cast<NavCmd>(cmd));
    }
}

void App::OnNavCommand(NavCmd cmd) {
    switch (cmd) {
        case NavCmd::NewScript:
            OnNewDocument(ScriptKind::Script, false);
            break;
        case NavCmd::NewBlueprint:
            OnNewDocument(ScriptKind::Blueprint, false);
            break;
        case NavCmd::NewSample:
            OnNewDocument(ScriptKind::Blueprint, true);
            break;
        case NavCmd::OpenFile:
            OnOpenDocumentDialog();
            break;
        case NavCmd::ImportLegacy: {
            if (running_ || stopping_) {
                return;
            }
            wchar_t file[4096] = L"";
            OPENFILENAMEW ofn{};
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = hwnd_;
            ofn.lpstrFilter = Tr(L"旧版配置文件 (*.ini)\0*.ini\0所有文件 (*.*)\0*.*\0");
            ofn.lpstrFile = file;
            ofn.nMaxFile = 4096;
            ofn.lpstrTitle = Tr(L"导入旧版配置");
            ofn.lpstrDefExt = L"ini";
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_EXPLORER;
            if (GetOpenFileNameW(&ofn)) {
                OpenDocumentFromPath(file, true);
            }
            break;
        }
        case NavCmd::ExportCfas:
            OnExportDocumentDialog(false);
            break;
        case NavCmd::ExportLegacy:
            OnExportDocumentDialog(true);
            break;
        case NavCmd::Preferences:
            ShowPreferencesDialog();
            break;
        case NavCmd::HelpGuide:
            ShowHelpDialog();
            break;
        case NavCmd::About:
            ShowAboutDialog();
            break;
        default:
            break;
    }
}

// ===========================================================================
// Document lifecycle
// ===========================================================================
void App::OnNewDocument(ScriptKind kind, bool sample) {
    if (running_ || stopping_) {
        return;
    }
    CancelTransientState();
    if (sample) {
        doc_ = MakeSampleBlueprint(prefs_);
    } else {
        doc_ = MakeDefaultDocument(kind, prefs_);
    }
    docPath_ = defaultDocPath_;
    ResetCanvasViewState();
    ApplyDocumentToUi();
    if (IsBlueprintMode()) {
        FitCanvasView();
    }
    SaveDocument(false);
    std::wstring message;
    if (sample) {
        message = Tr(L"已创建示例蓝图");
    } else if (kind == ScriptKind::Blueprint) {
        message = Tr(L"已新建规则蓝图");
    } else {
        message = Tr(L"已新建顺序脚本");
    }
    SetTransientStatus(message, StatusKind::Success, 2000);
}

void App::OnOpenDocumentDialog() {
    if (running_ || stopping_) {
        return;
    }
    wchar_t file[4096] = L"";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter = Tr(L"ClickFlow 脚本与蓝图 (*.cfas)\0*.cfas\0旧版配置文件 (*.ini)\0*.ini\0所有文件 (*.*)\0*.*\0");
    ofn.lpstrFile = file;
    ofn.nMaxFile = 4096;
    ofn.lpstrTitle = Tr(L"打开脚本或蓝图");
    ofn.lpstrDefExt = L"cfas";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_EXPLORER;
    if (GetOpenFileNameW(&ofn)) {
        OpenDocumentFromPath(file, false);
    }
}

void App::OnExportDocumentDialog(bool legacyIni) {
    if (running_ || stopping_) {
        return;
    }
    CollectDocument();
    if (legacyIni && doc_.kind == ScriptKind::Blueprint) {
        MessageBoxW(hwnd_, Tr(L"规则蓝图由节点与分支组成，无法导出为旧版 .ini。\n请使用「导出为 .cfas」保存蓝图。"),
                    Tr(L"无法导出"), MB_OK | MB_ICONINFORMATION);
        return;
    }
    wchar_t file[4096] = L"";
    const std::wstring suggested = SanitizeFileName(DocumentDisplayName()) + (legacyIni ? L".ini" : L".cfas");
    wcsncpy_s(file, suggested.c_str(), _TRUNCATE);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter = legacyIni ? Tr(L"旧版配置文件 (*.ini)\0*.ini\0所有文件 (*.*)\0*.*\0")
                                : Tr(L"ClickFlow 脚本与蓝图 (*.cfas)\0*.cfas\0所有文件 (*.*)\0*.*\0");
    ofn.lpstrFile = file;
    ofn.nMaxFile = 4096;
    ofn.lpstrTitle = legacyIni ? Tr(L"导出为旧版 .ini") : Tr(L"导出为 .cfas");
    ofn.lpstrDefExt = legacyIni ? L"ini" : L"cfas";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_EXPLORER;
    if (!GetSaveFileNameW(&ofn)) {
        return;
    }
    std::wstring error;
    const bool ok = legacyIni ? ExportLegacyIni(file, doc_, &error) : SaveDocumentFile(file, doc_, &error);
    if (!ok) {
        SetStatus(Tr(L"导出失败"), StatusKind::Error);
        MessageBoxW(hwnd_, error.c_str(), Tr(L"导出失败"), MB_OK | MB_ICONWARNING);
        UpdateIdleStatus(true);
        return;
    }
    SetTransientStatus(FormatTr(L"已导出到 %ls", FileNameOf(file).c_str()), StatusKind::Success, 2200);
}

bool App::OpenDocumentFromPath(const std::wstring& path, bool legacyOnly) {
    if (running_ || stopping_) {
        return false;
    }
    CancelTransientState();
    ScriptDocument loaded;
    std::wstring error;
    const bool ok = legacyOnly ? LoadLegacyIniAsDocument(path, loaded, &error) : LoadDocumentFile(path, loaded, &error);
    if (!ok) {
        SetStatus(Tr(L"无法打开文件"), StatusKind::Error);
        MessageBoxW(hwnd_, error.c_str(), Tr(L"无法打开文件"), MB_OK | MB_ICONWARNING);
        UpdateIdleStatus(true);
        return false;
    }
    ClampDocument(loaded);
    doc_ = std::move(loaded);
    const bool legacy = legacyOnly || HasIniExtension(path);
    docPath_ = legacy ? defaultDocPath_ : path;
    ResetCanvasViewState();
    ApplyDocumentToUi();
    if (IsBlueprintMode()) {
        FitCanvasView();
    }
    if (legacy) {
        SaveDocument(false);
        SetTransientStatus(Tr(L"已导入旧版配置并转换为 CFAS 文档"), StatusKind::Success, 2600);
    } else {
        SetTransientStatus(FormatTr(L"已打开 %ls", FileNameOf(path).c_str()), StatusKind::Success, 2200);
    }
    return true;
}

void App::LoadStartupDocument() {
    prefs_ = MakeDefaultPreferences();
    AppPreferences loadedPrefs;
    std::wstring prefError;
    if (LoadPreferences(loadedPrefs, &prefError)) {
        prefs_ = loadedPrefs;
    }
    defaultDocPath_ = DefaultDocumentPath();
    configWarning_.clear();
    doc_ = MakeDefaultDocument(ScriptKind::Script, prefs_);
    docPath_ = defaultDocPath_;

    bool loaded = false;
    if (!startupPath_.empty()) {
        ScriptDocument startup;
        std::wstring error;
        if (LoadDocumentFile(startupPath_, startup, &error)) {
            ClampDocument(startup);
            doc_ = std::move(startup);
            docPath_ = HasIniExtension(startupPath_) ? defaultDocPath_ : startupPath_;
            loaded = true;
        } else {
            configWarning_ = error;
        }
    }
    if (!loaded && startupPath_.empty() &&
        GetFileAttributesW(defaultDocPath_.c_str()) != INVALID_FILE_ATTRIBUTES) {
        ScriptDocument existing;
        std::wstring error;
        if (LoadDocumentFile(defaultDocPath_, existing, &error)) {
            ClampDocument(existing);
            doc_ = std::move(existing);
        } else {
            configWarning_ = error;
        }
    }
    ResetCanvasViewState();
    ApplyDocumentToUi();
}

void App::ApplyDocumentToUi() {
    suppressEditor_ = true;
    SetWindowTextW(editLoopCount_, std::to_wstring(doc_.loopCount).c_str());
    SetWindowTextW(editLoopInterval_, std::to_wstring(doc_.loopIntervalMs).c_str());
    SetWindowTextW(editStartDelay_, std::to_wstring(doc_.startDelaySec).c_str());
    ui::SetCheck(chkMinimize_, doc_.minimizeOnStart);
    suppressEditor_ = false;

    if (IsBlueprintMode()) {
        selectedIndex_ = -1;
        if (selectedNodeId_ >= 0 && FindNode(doc_.graph, selectedNodeId_) == nullptr) {
            selectedNodeId_ = -1;
        }
        if (selectedLink_ < 0 || selectedLink_ >= static_cast<int>(doc_.graph.links.size())) {
            selectedLink_ = -1;
        }
        RebuildInspector();
        if (canvas_ != nullptr) {
            InvalidateRect(canvas_, nullptr, FALSE);
        }
    } else {
        selectedNodeId_ = -1;
        selectedLink_ = -1;
        selectedIndex_ = doc_.steps.empty() ? -1 : 0;
        RebuildList();
        LoadEditorFromStep();
        RebuildInspector();
    }
    SetWindowTextW(hwnd_, WindowTitleText().c_str());
    UpdateLayoutMetrics();
    UpdateControlStates();
    UpdateIdleStatus(true);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void App::CollectDocument() {
    if (editLoopCount_ != nullptr && IsWindow(editLoopCount_) != FALSE) {
        doc_.loopCount = GetEditIntClamped(editLoopCount_, 0, kMaxRounds);
        doc_.loopIntervalMs = GetEditIntClamped(editLoopInterval_, 0, kMaxWaitMs);
        doc_.startDelaySec = GetEditIntClamped(editStartDelay_, 0, kMaxStartDelaySec);
        doc_.minimizeOnStart = ui::GetCheck(chkMinimize_);
    }
    ClampDocument(doc_);
}

void App::SaveDocument(bool showError) {
    if (docPath_.empty()) {
        return;
    }
    CollectDocument();
    std::wstring error;
    if (!SaveDocumentFile(docPath_, doc_, &error)) {
        if (showError && !running_ && !stopping_) {
            SetTransientStatus(FormatTr(L"自动保存失败：%ls", error.c_str()), StatusKind::Error, 3500);
        }
    }
}

void App::ScheduleSave() {
    if (hwnd_ != nullptr) {
        SetTimer(hwnd_, kTimerSave, 600, nullptr);
    }
}

void App::ResetCanvasViewState() {
    selectedNodeId_ = -1;
    selectedLink_ = -1;
    canvasZoom_ = 1.0f;
    canvasPanX_ = 0.0f;
    canvasPanY_ = 0.0f;
    canvasPanning_ = false;
    canvasDraggingNode_ = false;
    canvasDragNodeId_ = -1;
    canvasNodeMoved_ = false;
    canvasLinking_ = false;
    canvasLinkFromId_ = -1;
    canvasLinkFromPort_ = 0;
    canvasLinkToId_ = -1;
    canvasHoverPinNode_ = -1;
    canvasHoverPinIsOutput_ = false;
    canvasHoverPinPort_ = 0;
    canvasHoverToolbar_ = 0;
    runningNodeId_ = -1;
}

std::wstring App::DocumentDisplayName() const {
    const std::wstring trimmed = TrimWhitespace(doc_.name);
    if (!trimmed.empty()) {
        return trimmed;
    }
    return IsBlueprintMode() ? Tr(L"未命名蓝图") : Tr(L"未命名脚本");
}

std::wstring App::DocumentSubtitle() const {
    if (IsBlueprintMode()) {
        return std::wstring(ScriptKindHint(doc_.kind)) + L" · " + FormatBlueprintStats(doc_.graph);
    }
    return std::wstring(ScriptKindHint(doc_.kind)) + L" · " + CountLabelText();
}

std::wstring App::WindowTitleText() const {
    return FormatTr(L"%ls - ClickFlow 连点器", DocumentDisplayName().c_str());
}

// ===========================================================================
// Dialogs
// ===========================================================================
void App::ApplyLanguage() {
    if (hwnd_ == nullptr) {
        return;
    }
    SetWindowTextW(hwnd_, WindowTitleText().c_str());
    if (list_ != nullptr) {
        const wchar_t* headers[] = {L"#", Tr(L"类型"), Tr(L"参数"), Tr(L"完成后等待"), Tr(L"状态")};
        for (int i = 0; i < 5; ++i) {
            LVCOLUMNW column{};
            column.mask = LVCF_TEXT;
            column.pszText = const_cast<wchar_t*>(headers[i]);
            ListView_SetColumn(list_, i, &column);
        }
    }
    if (btnAdd_ != nullptr) {
        SetWindowTextW(btnAdd_, Tr(L"添加步骤"));
    }
    if (btnCopy_ != nullptr) {
        SetWindowTextW(btnCopy_, Tr(L"复制"));
    }
    if (btnDelete_ != nullptr) {
        SetWindowTextW(btnDelete_, Tr(L"删除"));
    }
    if (btnUp_ != nullptr) {
        SetWindowTextW(btnUp_, Tr(L"上移"));
    }
    if (btnDown_ != nullptr) {
        SetWindowTextW(btnDown_, Tr(L"下移"));
    }
    if (btnPick_ != nullptr) {
        SetWindowTextW(btnPick_, Tr(L"拾取坐标"));
    }
    if (chkEnabled_ != nullptr) {
        SetWindowTextW(chkEnabled_, Tr(L"启用此步骤"));
    }
    if (chkMinimize_ != nullptr) {
        SetWindowTextW(chkMinimize_, Tr(L"开始时最小化本窗口"));
    }
    if (btnRun_ != nullptr) {
        SetWindowTextW(btnRun_, (running_ || stopping_) ? Tr(L"停止运行") : Tr(L"开始运行"));
    }
    if (inspCheck_ != nullptr) {
        SetWindowTextW(inspCheck_, Tr(L"之前已广播过则直接通过"));
    }
    if (inspPick_ != nullptr) {
        SetWindowTextW(inspPick_, Tr(L"拾取当前鼠标坐标"));
    }
    RebuildList();
    if (IsBlueprintMode()) {
        RebuildInspector();
        if (canvas_ != nullptr && IsWindow(canvas_)) {
            InvalidateRect(canvas_, nullptr, FALSE);
        }
    } else {
        LoadEditorFromStep();
    }
    UpdateControlStates();
    UpdateIdleStatus(true);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void App::ShowPreferencesDialog() {
    if (running_ || stopping_) {
        SetTransientStatus(Tr(L"运行中无法修改偏好设置"), StatusKind::Warning, 1800);
        return;
    }
    ModalContext ctx;
    HWND edits[4]{};
    HWND chkMin = nullptr;
    HWND chkSnap = nullptr;
    HWND langBtn = nullptr;
    Language chosenLang = CurrentLanguage();

    ctx.build = [this, &ctx, &edits, &chkMin, &chkSnap, &langBtn, &chosenLang](HWND popup) {
        auto px = [this](int l, int t, int r, int b) -> RECT {
            return RECT{S(l), S(t), S(r), S(b)};
        };
        auto makeLabel = [&](const wchar_t* text, int l, int t, int r, int b, HFONT font) -> HWND {
            const RECT rc = px(l, t, r, b);
            HWND label = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, rc.left,
                                         rc.top, rc.right - rc.left, rc.bottom - rc.top, popup, nullptr, instance_,
                                         nullptr);
            if (label != nullptr) {
                SendMessageW(label, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
            }
            return label;
        };
        auto makeEdit = [&](int id, const std::wstring& text, int l, int t, int r, int b, int limit) -> HWND {
            const RECT rc = px(l, t, r, b);
            HWND edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", text.c_str(),
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, rc.left, rc.top,
                                        rc.right - rc.left, rc.bottom - rc.top, popup,
                                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
            if (edit != nullptr) {
                SendMessageW(edit, EM_SETLIMITTEXT, static_cast<WPARAM>(limit), 0);
                SendMessageW(edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(0, 0));
                SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(gdiBody_), TRUE);
            }
            return edit;
        };

        makeLabel(Tr(L"新建文档的默认设置"), 20, 14, 440, 38, gdiBold_);
        struct Row {
            const wchar_t* label;
            std::wstring value;
            int limit;
        };
        const Row rows[4] = {
            {Tr(L"默认循环次数（0 = 无限）"), std::to_wstring(prefs_.defaultLoopCount), 7},
            {Tr(L"默认循环间隔（毫秒）"), std::to_wstring(prefs_.defaultLoopIntervalMs), 7},
            {Tr(L"默认启动延时（秒）"), std::to_wstring(prefs_.defaultStartDelaySec), 4},
            {Tr(L"坐标拾取倒计时（秒，1–10）"), std::to_wstring(prefs_.pickCountdownSec), 2},
        };
        for (int i = 0; i < 4; ++i) {
            const int y = 48 + i * 46;
            makeLabel(rows[i].label, 20, y + 4, 286, y + 26, gdiBody_);
            edits[i] = makeEdit(2000 + i, rows[i].value, 296, y, 404, y + 26, rows[i].limit);
        }
        chkMin = ui::CreateCheck(popup, 2100, Tr(L"新文档默认最小化本窗口"), px(20, 236, 440, 260),
                                 prefs_.defaultMinimizeOnStart, gdiBody_);
        chkSnap = ui::CreateCheck(popup, 2101, Tr(L"编辑蓝图时节点吸附到网格"), px(20, 268, 440, 292),
                                  prefs_.blueprintGridSnap, gdiBody_);

        makeLabel(Tr(L"界面语言"), 20, 310, 150, 334, gdiBody_);
        langBtn = ui::CreateButton(popup, 2200, LanguageNativeName(chosenLang), px(156, 304, 356, 334),
                                   ui::ButtonKind::Secondary, ui::ButtonIcon::ChevronDown, gdiBody_);
        makeLabel(Tr(L"更改语言后立即生效"), 156, 338, 448, 360, gdiBody_);

        makeLabel(Tr(L"偏好设置只影响之后新建的文档；当前文档的循环与延时请在窗口底部设置中调整。"), 20, 368, 448, 412,
                  gdiBody_);
        ui::CreateButton(popup, IDCANCEL, Tr(L"取消"), px(244, 424, 326, 452), ui::ButtonKind::Secondary,
                         ui::ButtonIcon::None, gdiBold_);
        ui::CreateButton(popup, IDOK, Tr(L"保存"), px(336, 424, 448, 452), ui::ButtonKind::Primary, ui::ButtonIcon::None,
                         gdiBold_);
        ctx.focus = edits[0];
    };

    ctx.command = [this, &langBtn, &chosenLang](HWND popup, int id) {
        if (id != 2200 || langBtn == nullptr) {
            return;
        }
        HMENU menu = CreatePopupMenu();
        if (menu == nullptr) {
            return;
        }
        const Language current = CurrentLanguage();
        for (int i = 0; i < kLanguageCount; ++i) {
            const Language lang = static_cast<Language>(i);
            AppendMenuW(menu, MF_STRING | (lang == current ? MF_CHECKED : 0), static_cast<UINT_PTR>(i + 1),
                        LanguageNativeName(lang));
        }
        RECT br{};
        GetWindowRect(langBtn, &br);
        SetForegroundWindow(popup);
        const int cmd = static_cast<int>(TrackPopupMenuEx(
            menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, br.left, br.bottom + 2,
            popup, nullptr));
        PostMessageW(popup, WM_NULL, 0, 0);
        DestroyMenu(menu);
        if (cmd >= 1 && cmd <= kLanguageCount) {
            chosenLang = static_cast<Language>(cmd - 1);
            SetWindowTextW(langBtn, LanguageNativeName(chosenLang));
        }
    };

    ctx.accept = [this, &edits, &chkMin, &chkSnap, &chosenLang](HWND popup) -> bool {
        AppPreferences updated = prefs_;
        updated.defaultLoopCount = GetEditIntClamped(edits[0], 0, kMaxRounds);
        updated.defaultLoopIntervalMs = GetEditIntClamped(edits[1], 0, kMaxWaitMs);
        updated.defaultStartDelaySec = GetEditIntClamped(edits[2], 0, kMaxStartDelaySec);
        updated.pickCountdownSec = GetEditIntClamped(edits[3], 1, 10);
        updated.defaultMinimizeOnStart = ui::GetCheck(chkMin);
        updated.blueprintGridSnap = ui::GetCheck(chkSnap);
        updated.language = LanguageCode(chosenLang);
        std::wstring error;
        if (!SavePreferences(updated, &error)) {
            MessageBoxW(popup, error.c_str(), Tr(L"保存偏好设置失败"), MB_OK | MB_ICONWARNING);
            return false;
        }
        prefs_ = updated;
        if (CurrentLanguage() != chosenLang) {
            SetLanguage(chosenLang);
            ApplyLanguage();
            SetWindowTextW(popup, Tr(L"偏好设置"));
        }
        SetTransientStatus(Tr(L"偏好设置已保存"), StatusKind::Success, 1800);
        return true;
    };

    ShowModalPopup(instance_, hwnd_, dpi_, Tr(L"偏好设置"), 460, 476, ctx);
}

void App::ShowHelpDialog() {
    ModalContext ctx;
    ctx.build = [this](HWND popup) {
        auto px = [this](int l, int t, int r, int b) -> RECT {
            return RECT{S(l), S(t), S(r), S(b)};
        };
        const wchar_t* text = Tr(
            L"【顶部导航】\r\n"
            L"· 创建：新建顺序脚本、新建规则蓝图，或打开示例蓝图\r\n"
            L"· 打开：打开 .cfas 脚本 / 蓝图，或导入 v1.0 的 config.ini\r\n"
            L"· 导出：保存为 .cfas，或导出为旧版 .ini（仅顺序脚本）\r\n"
            L"· 偏好设置：新文档的默认循环参数、取点倒计时、网格吸附\r\n"
            L"· 帮助：本说明与关于信息\r\n"
            L"\r\n"
            L"【蓝图编辑】\r\n"
            L"· 左键拖动节点；从节点右侧端口拖到另一节点即可连线\r\n"
            L"· 右键空白处添加节点；右键节点或连线可删除\r\n"
            L"· 滚轮缩放；拖动空白处平移；工具栏「适应视图」自动居中\r\n"
            L"· Delete 删除选中项；F7 或「拾取坐标」为选中节点拾取屏幕坐标\r\n"
            L"\r\n"
            L"【节点类型】\r\n"
            L"· 开始：每轮执行的起点（只能有一个）\r\n"
            L"· 动作：左键 / 右键 / 双击 / 移动 / 按键 / 文本 / 延时\r\n"
            L"· 判断：变量比较、时间范围、已收到广播、按键按下、鼠标在矩形内\r\n"
            L"· 状态检测：像素颜色、前台窗口标题、窗口是否存在、进程是否运行\r\n"
            L"· 广播 / 等待广播：发布与等待命名信号，可设置超时与「已广播即通过」\r\n"
            L"· 设置变量：赋值、加、减；结束：结束本轮执行\r\n"
            L"· 未连接的输出端口表示本轮在此结束\r\n"
            L"\r\n"
            L"【文件格式】\r\n"
            L"· .cfas 同时保存顺序脚本与规则蓝图，编辑后自动保存到当前文件\r\n"
            L"\r\n"
            L"【快捷键】\r\n"
            L"· F1 使用帮助    F6 开始 / 停止    F7 拾取坐标    F8 立即停止\r\n");
        const RECT rc = px(22, 14, 642, 654);
        HWND label = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, rc.left,
                                     rc.top, rc.right - rc.left, rc.bottom - rc.top, popup, nullptr, instance_,
                                     nullptr);
        if (label != nullptr) {
            SendMessageW(label, WM_SETFONT, reinterpret_cast<WPARAM>(gdiBody_), TRUE);
        }
        ui::CreateButton(popup, IDOK, Tr(L"关闭"), px(550, 668, 642, 696), ui::ButtonKind::Primary, ui::ButtonIcon::None,
                         gdiBold_);
    };
    ShowModalPopup(instance_, hwnd_, dpi_, Tr(L"使用帮助"), 664, 722, ctx);
}

void App::ShowAboutDialog() {
    ModalContext ctx;
    ctx.build = [this](HWND popup) {
        auto px = [this](int l, int t, int r, int b) -> RECT {
            return RECT{S(l), S(t), S(r), S(b)};
        };
        auto makeLabel = [&](const wchar_t* text, int l, int t, int r, int b, HFONT font) {
            const RECT rc = px(l, t, r, b);
            HWND label = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, rc.left,
                                         rc.top, rc.right - rc.left, rc.bottom - rc.top, popup, nullptr, instance_,
                                         nullptr);
            if (label != nullptr) {
                SendMessageW(label, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
            }
        };
        makeLabel(Tr(L"ClickFlow 连点器"), 24, 20, 380, 48, gdiRun_);
        const std::wstring versionText = FormatTr(L"版本 %ls", kAppVersion);
        makeLabel(versionText.c_str(), 24, 52, 380, 74, gdiBody_);
        makeLabel(Tr(L"多步骤顺序自动化 + 规则化节点蓝图"), 24, 84, 380, 106, gdiBody_);
        makeLabel(Tr(L"文件格式：.cfas（CFAS/1）"), 24, 110, 380, 132, gdiBody_);
        makeLabel(L"MIT License · github.com/mzy-sky/ClickFlow", 24, 136, 380, 158, gdiBody_);
        ui::CreateButton(popup, IDOK, Tr(L"关闭"), px(300, 180, 392, 208), ui::ButtonKind::Primary, ui::ButtonIcon::None,
                         gdiBold_);
    };
    ShowModalPopup(instance_, hwnd_, dpi_, Tr(L"关于 ClickFlow"), 420, 232, ctx);
}

}  // namespace clickflow
