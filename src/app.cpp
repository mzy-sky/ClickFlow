#include "app.h"

#include <commdlg.h>
#include <windowsx.h>
#include <uxtheme.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "i18n.h"
#include "resource.h"
#include "ui_paint.h"

namespace clickflow {

using namespace paint;

namespace {

constexpr wchar_t kMainClass[] = L"ClickFlowMainWindow";
constexpr int kDefaultWidth = 1040;
constexpr int kDefaultHeight = 760;
constexpr int kMinWidth = 920;
constexpr int kMinHeight = 660;

constexpr int kNavHeight = 46;
constexpr int kSubHeaderHeight = 62;
constexpr int kInspectorWidth = 300;

enum HotkeyId : int {
    HOTKEY_F6 = 1,
    HOTKEY_F7 = 2,
    HOTKEY_F8 = 3,
};

const wchar_t* const kNavLabels[5] = {L"创建", L"打开", L"导出", L"偏好设置", L"帮助"};
const bool kNavHasMenu[5] = {true, true, true, false, true};

}  // namespace

// ===========================================================================
// Construction
// ===========================================================================
App::App() = default;

App::~App() {
    if (stopEvent_ != nullptr) {
        SetEvent(stopEvent_);
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    if (stopEvent_ != nullptr) {
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
    }
    DestroyResources();
}

bool App::Create(HINSTANCE instance, int showCmd, const std::wstring& initialPath) {
    instance_ = instance;
    startupPath_ = initialPath;
    UINT systemDpi = GetDpiForSystem();
    dpi_ = systemDpi > 0 ? static_cast<int>(systemDpi) : 96;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.hIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
                                             GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
    wc.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                               LR_DEFAULTCOLOR));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kMainClass;
    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    const DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    RECT wr{0, 0, MulDiv(kDefaultWidth, dpi_, 96), MulDiv(kDefaultHeight, dpi_, 96)};
    AdjustWindowRectExForDpi(&wr, style, FALSE, 0, static_cast<UINT>(dpi_));
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int winW = wr.right - wr.left;
    const int winH = wr.bottom - wr.top;
    const int posX = work.left + std::max(0, static_cast<int>((work.right - work.left) - winW) / 2);
    const int posY = work.top + std::max(0, static_cast<int>((work.bottom - work.top) - winH) / 2);

    hwnd_ = CreateWindowExW(0, kMainClass, Tr(L"ClickFlow 连点器"), style, posX, posY, winW, winH, nullptr, nullptr,
                            instance, this);
    if (hwnd_ == nullptr) {
        return false;
    }

    const UINT windowDpi = GetDpiForWindow(hwnd_);
    if (windowDpi > 0) {
        dpi_ = static_cast<int>(windowDpi);
    }

    CreateFonts();
    UpdateLayoutMetrics(); // Computes m_ before any child exists.
    CreateChildControls();
    CreateBlueprintControls();
    ApplyFontsToControls();
    RebuildRowImageList();

    LoadStartupDocument();
    RegisterHotkeys();

    UpdateLayoutMetrics(); // Positions and shows/hides children.
    if (IsBlueprintMode()) {
        FitCanvasView();
    }

    if (!configWarning_.empty()) {
        SetTransientStatus(Tr(L"配置读取失败，已使用默认设置"), StatusKind::Warning, 3500);
    } else {
        UpdateIdleStatus(true);
    }

    InvalidateRect(hwnd_, nullptr, TRUE);
    ShowWindow(hwnd_, showCmd);
    UpdateWindow(hwnd_);
    return true;
}

int App::RunMessageLoop() {
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (hwnd_ != nullptr && IsWindow(hwnd_) && IsDialogMessageW(hwnd_, &msg)) {
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

void App::DestroyResources() {
    DestroyFonts();
    if (rowImageList_ != nullptr) {
        ImageList_Destroy(rowImageList_);
        rowImageList_ = nullptr;
    }
    resourcesReady_ = false;
    hwnd_ = nullptr;
}

// ===========================================================================
// Fonts & brushes
// ===========================================================================
void App::CreateFonts() {
    DestroyFonts();

    const wchar_t* candidates[] = {L"Microsoft YaHei UI", L"Microsoft YaHei", L"Segoe UI"};
    fontFace_ = L"Segoe UI";
    for (const wchar_t* name : candidates) {
        Gdiplus::FontFamily probe(name);
        if (probe.GetLastStatus() == Gdiplus::Ok && probe.IsAvailable()) {
            fontFace_ = name;
            break;
        }
    }

    fontFamily_ = std::make_unique<Gdiplus::FontFamily>(fontFace_.c_str());

    auto makeGdiFont = [this](int px, int weight) -> HFONT {
        return CreateFontW(-S(px), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, fontFace_.c_str());
    };
    gdiBody_ = makeGdiFont(13, FW_NORMAL);
    gdiBold_ = makeGdiFont(12, FW_BOLD);
    gdiHeader_ = makeGdiFont(11, FW_BOLD);
    gdiRun_ = makeGdiFont(14, FW_BOLD);
    brushWhite_ = CreateSolidBrush(RGB(255, 255, 255));
    brushDisabled_ = CreateSolidBrush(RGB(0xF8, 0xFA, 0xFC));

    auto makeFont = [this](float px, int style) -> std::unique_ptr<Gdiplus::Font> {
        return std::make_unique<Gdiplus::Font>(fontFamily_.get(), px * static_cast<float>(dpi_) / 96.0f, style,
                                               Gdiplus::UnitPixel);
    };
    fTitle_ = makeFont(22.0f, Gdiplus::FontStyleBold);
    fSubtitle_ = makeFont(12.0f, Gdiplus::FontStyleRegular);
    fCardTitle_ = makeFont(15.0f, Gdiplus::FontStyleBold);
    fBody_ = makeFont(13.0f, Gdiplus::FontStyleRegular);
    fBold_ = makeFont(13.0f, Gdiplus::FontStyleBold);
    fSmall_ = makeFont(11.5f, Gdiplus::FontStyleRegular);
    fSmallBold_ = makeFont(11.5f, Gdiplus::FontStyleBold);
    fPreview_ = makeFont(12.5f, Gdiplus::FontStyleRegular);
    fNav_ = makeFont(13.0f, Gdiplus::FontStyleRegular);
    fNavBold_ = makeFont(13.0f, Gdiplus::FontStyleBold);
    fDocTitle_ = makeFont(16.5f, Gdiplus::FontStyleBold);
    fNodeTitle_ = makeFont(11.0f, Gdiplus::FontStyleBold);
    fNodeBody_ = makeFont(11.0f, Gdiplus::FontStyleRegular);
    fNodeSmall_ = makeFont(10.0f, Gdiplus::FontStyleRegular);
    resourcesReady_ = true;
}

void App::DestroyFonts() {
    fNodeSmall_.reset();
    fNodeBody_.reset();
    fNodeTitle_.reset();
    fDocTitle_.reset();
    fNavBold_.reset();
    fNav_.reset();
    fPreview_.reset();
    fSmallBold_.reset();
    fSmall_.reset();
    fBold_.reset();
    fBody_.reset();
    fCardTitle_.reset();
    fSubtitle_.reset();
    fTitle_.reset();
    fontFamily_.reset();

    if (gdiBody_ != nullptr) {
        DeleteObject(gdiBody_);
        gdiBody_ = nullptr;
    }
    if (gdiBold_ != nullptr) {
        DeleteObject(gdiBold_);
        gdiBold_ = nullptr;
    }
    if (gdiHeader_ != nullptr) {
        DeleteObject(gdiHeader_);
        gdiHeader_ = nullptr;
    }
    if (gdiRun_ != nullptr) {
        DeleteObject(gdiRun_);
        gdiRun_ = nullptr;
    }
    if (brushWhite_ != nullptr) {
        DeleteObject(brushWhite_);
        brushWhite_ = nullptr;
    }
    if (brushDisabled_ != nullptr) {
        DeleteObject(brushDisabled_);
        brushDisabled_ = nullptr;
    }
}

void App::ApplyFontsToControls() {
    const HWND edits[] = {editX_, editY_, editKey_, editText_, editDuration_, editWait_,
                          editLoopCount_, editLoopInterval_, editStartDelay_};
    for (HWND edit : edits) {
        if (edit != nullptr) {
            SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(gdiBody_), TRUE);
        }
    }
    for (HWND edit : inspEdits_) {
        if (edit != nullptr) {
            SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(gdiBody_), TRUE);
        }
    }
    for (HWND choice : inspChoices_) {
        ui::SetControlFont(choice, gdiBody_);
    }
    ui::SetControlFont(inspCheck_, gdiBody_);
    ui::SetControlFont(inspPick_, gdiBold_);
    if (list_ != nullptr) {
        SendMessageW(list_, WM_SETFONT, reinterpret_cast<WPARAM>(gdiBody_), TRUE);
        const HWND header = ListView_GetHeader(list_);
        if (header != nullptr) {
            SendMessageW(header, WM_SETFONT, reinterpret_cast<WPARAM>(gdiHeader_), TRUE);
        }
    }
    const HWND smallButtons[] = {btnAdd_, btnCopy_, btnDelete_, btnUp_, btnDown_, btnPick_};
    for (HWND button : smallButtons) {
        ui::SetControlFont(button, gdiBold_);
    }
    ui::SetControlFont(btnType_, gdiBody_);
    ui::SetControlFont(btnRun_, gdiRun_);
    ui::SetControlFont(chkEnabled_, gdiBody_);
    ui::SetControlFont(chkMinimize_, gdiBody_);
}

void App::RebuildRowImageList() {
    if (list_ == nullptr) {
        return;
    }
    const int rowHeight = S(34);
    HDC screen = GetDC(nullptr);
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, 1, rowHeight);
    HGDIOBJ oldBitmap = SelectObject(memory, bitmap);
    RECT fillRect{0, 0, 1, rowHeight};
    FillRect(memory, &fillRect, brushWhite_ != nullptr ? brushWhite_ : static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
    SelectObject(memory, oldBitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);

    HIMAGELIST newList = ImageList_Create(1, rowHeight, ILC_COLOR32, 1, 1);
    if (newList != nullptr) {
        ImageList_Add(newList, bitmap, nullptr);
    }
    DeleteObject(bitmap);
    if (newList == nullptr) {
        return;
    }
    HIMAGELIST previous = rowImageList_;
    rowImageList_ = newList;
    ListView_SetImageList(list_, rowImageList_, LVSIL_SMALL);
    if (previous != nullptr) {
        ImageList_Destroy(previous);
    }
}

// ===========================================================================
// Layout
// ===========================================================================
RECT App::Px(const RECT& base) const {
    return RECT{MulDiv(base.left, dpi_, 96), MulDiv(base.top, dpi_, 96), MulDiv(base.right, dpi_, 96),
                MulDiv(base.bottom, dpi_, 96)};
}

int App::S(int value) const {
    return MulDiv(value, dpi_, 96);
}

float App::Sf(float value) const {
    return value * static_cast<float>(dpi_) / 96.0f;
}

bool App::IsBlueprintMode() const {
    return doc_.kind == ScriptKind::Blueprint;
}

bool App::IsInspectorControl(HWND hwnd) const {
    if (hwnd == nullptr) {
        return false;
    }
    for (HWND edit : inspEdits_) {
        if (edit == hwnd) {
            return true;
        }
    }
    for (HWND choice : inspChoices_) {
        if (choice == hwnd) {
            return true;
        }
    }
    return hwnd == inspCheck_ || hwnd == inspPick_;
}

void App::UpdateLayoutMetrics() {
    if (hwnd_ == nullptr) {
        return;
    }
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int physW = client.right - client.left;
    const int physH = client.bottom - client.top;
    if (physW <= 0 || physH <= 0) {
        return;
    }

    const int W = MulDiv(physW, 96, dpi_);
    const int H = MulDiv(physH, 96, dpi_);

    LayoutMetrics m{};

    // ---- Top navigation bar ---------------------------------------------
    m.navBar = RECT{0, 0, W, kNavHeight};
    m.navBrand = RECT{16, 8, 150, kNavHeight - 8};
    {
        const int widths[5] = {80, 80, 80, 118, 86};
        int x = 158;
        for (int i = 0; i < 5; ++i) {
            m.navItem[i] = RECT{x, 7, x + widths[i], kNavHeight - 7};
            x += widths[i] + 4;
        }
    }

    // ---- Document header -------------------------------------------------
    m.subHeader = RECT{0, kNavHeight, W, kNavHeight + kSubHeaderHeight};
    const int headerTop = kNavHeight;
    m.docTitle = RECT{20, headerTop + 8, std::max(220, W - 360), headerTop + 36};
    m.docSubtitle = RECT{21, headerTop + 36, std::max(220, W - 360), headerTop + 56};
    m.docChip = RECT{0, 0, 0, 0};
    m.statusArea = RECT{std::max(260, W - 340), headerTop + 6, W - 20, headerTop + 56};

    // ---- Content area ----------------------------------------------------
    const int margin = 16;
    const int gap = 12;
    const int contentTop = kNavHeight + kSubHeaderHeight;
    const int bottomH = 90;
    const int bottomTop = H - margin - bottomH;
    const int contentBottom = bottomTop - gap;
    const int totalW = W - 2 * margin;

    // Linear script view
    const int leftW = ((totalW - gap) * 57) / 100;
    const int rightW = totalW - gap - leftW;
    m.leftCard = RECT{margin, contentTop, margin + leftW, contentBottom};
    m.rightCard = RECT{margin + leftW + gap, contentTop, W - margin, contentBottom};
    m.bottomCard = RECT{margin, bottomTop, W - margin, H - margin};

    {
        const int lx = m.leftCard.left + 16;
        const int lw = leftW - 32;
        m.leftTitle = RECT{lx, contentTop + 12, lx + lw / 2, contentTop + 35};
        m.leftCount = RECT{lx + lw / 2, contentTop + 12, lx + lw, contentTop + 35};
        const int tbH = 32;
        const int tbY = m.leftCard.bottom - 14 - tbH;
        m.btnAdd = RECT{lx, tbY, lx + 108, tbY + tbH};
        m.btnCopy = RECT{m.btnAdd.right + 8, tbY, m.btnAdd.right + 8 + 76, tbY + tbH};
        m.btnDelete = RECT{m.btnCopy.right + 8, tbY, m.btnCopy.right + 8 + 76, tbY + tbH};
        m.btnDown = RECT{lx + lw - 70, tbY, lx + lw, tbY + tbH};
        m.btnUp = RECT{m.btnDown.left - 6 - 70, tbY, m.btnDown.left - 6, tbY + tbH};
        m.list = RECT{lx, contentTop + 46, lx + lw, tbY - 10};
    }

    {
        const int rx = m.rightCard.left + 18;
        const int rw = rightW - 36;
        const int rTop = contentTop;
        m.rightTitle = RECT{rx, rTop + 12, rx + rw / 2, rTop + 35};
        m.editorHint = RECT{rx, rTop + 38, rx + rw, rTop + 57};
        m.typeLabel = RECT{rx, rTop + 64, rx + rw, rTop + 82};
        m.btnType = RECT{rx, rTop + 84, rx + rw, rTop + 116};
        const int baseY = rTop + 132;
        m.lblParam = RECT{rx, baseY, rx + rw, baseY + 18};
        const int pickW = 92;
        const int fieldGap = 10;
        int xw = (rw - 2 * fieldGap - pickW) / 2;
        if (xw < 80) {
            xw = 80;
        }
        m.lblX = RECT{rx, baseY, rx + xw, baseY + 18};
        m.lblY = RECT{rx + xw + fieldGap, baseY, rx + xw + fieldGap + xw, baseY + 18};
        const int fy = baseY + 20;
        m.fX = RECT{rx, fy, rx + xw, fy + 32};
        m.fY = RECT{rx + xw + fieldGap, fy, rx + xw + fieldGap + xw, fy + 32};
        m.btnPick = RECT{rx + rw - pickW, fy, rx + rw, fy + 32};
        m.fKey = RECT{rx, fy, rx + rw, fy + 32};
        m.fText = m.fKey;
        m.fDuration = RECT{rx, fy, rx + 150, fy + 32};
        m.hint1 = RECT{rx, baseY + 60, rx + rw, baseY + 78};
        m.hint2 = RECT{rx, baseY + 78, rx + rw, baseY + 96};
        m.lblWait = RECT{rx, baseY + 100, rx + rw, baseY + 118};
        m.fWait = RECT{rx, baseY + 120, rx + 150, baseY + 152};
        m.chkEnabled = RECT{rx, baseY + 164, rx + 156, baseY + 188};
        m.previewBox = RECT{rx, m.rightCard.bottom - 16 - 74, rx + rw, m.rightCard.bottom - 16};
        m.previewTitle = RECT{rx + 12, m.previewBox.top + 9, rx + rw - 12, m.previewBox.top + 25};
        m.previewText = RECT{rx + 12, m.previewBox.top + 27, rx + rw - 12, m.previewBox.bottom - 8};
    }

    // Blueprint view
    m.inspectorCard = RECT{W - margin - kInspectorWidth, contentTop, W - margin, contentBottom};
    m.canvasCard = RECT{margin, contentTop, m.inspectorCard.left - gap, contentBottom};
    {
        const int ix = m.inspectorCard.left + 16;
        const int iw = kInspectorWidth - 32;
        const int top = contentTop;
        m.inspectorTitle = RECT{ix, top + 12, ix + iw, top + 36};
        m.inspectorHint = RECT{ix, top + 38, ix + iw, top + 56};
        m.inspectorType = RECT{ix, top + 64, ix + iw, top + 88};
        m.inspectorDesc = RECT{ix, top + 90, ix + iw, top + 134};
        m.inspectorEmpty1 = RECT{ix, top + 150, ix + iw, top + 178};
        m.inspectorEmpty2 = RECT{ix, top + 178, ix + iw, top + 200};
        m.inspectorStats = RECT{ix, contentBottom - 32, ix + iw, contentBottom - 14};
    }

    // Bottom card (shared)
    {
        const int bx = m.bottomCard.left + 18;
        const int bTop = bottomTop;
        m.lblLoopCount = RECT{bx, bTop + 12, bx + 100, bTop + 30};
        m.fLoopCount = RECT{bx, bTop + 36, bx + 68, bTop + 68};
        m.lblInfinite = RECT{bx + 74, bTop + 36, bx + 140, bTop + 68};
        const int col2 = bx + 152;
        m.lblLoopInterval = RECT{col2, bTop + 12, col2 + 150, bTop + 30};
        m.fLoopInterval = RECT{col2, bTop + 36, col2 + 86, bTop + 68};
        const int col3 = bx + 272;
        m.lblStartDelay = RECT{col3, bTop + 12, col3 + 130, bTop + 30};
        m.fStartDelay = RECT{col3, bTop + 36, col3 + 62, bTop + 68};
        const int col4 = bx + 376;
        m.chkMinimize = RECT{col4, bTop + 40, col4 + 172, bTop + 64};
        m.btnRun = RECT{m.bottomCard.right - 18 - 168, bTop + 23, m.bottomCard.right - 18, bTop + 67};
    }

    m_ = m;

    // ---- Move child windows ---------------------------------------------
    auto moveWindowTo = [this](HWND child, const RECT& base) {
        if (child == nullptr) {
            return;
        }
        const RECT r = Px(base);
        MoveWindow(child, r.left, r.top, std::max(1, static_cast<int>(r.right - r.left)),
                   std::max(1, static_cast<int>(r.bottom - r.top)), TRUE);
    };
    auto placeEdit = [this](HWND edit, const RECT& frameBase) {
        if (edit == nullptr) {
            return;
        }
        const RECT f = Px(frameBase);
        const int ix = S(10);
        const int iy = S(5);
        MoveWindow(edit, f.left + ix, f.top + iy, std::max(8, static_cast<int>(f.right - f.left) - 2 * ix),
                   std::max(8, static_cast<int>(f.bottom - f.top) - 2 * iy), TRUE);
    };

    moveWindowTo(list_, m_.list);
    moveWindowTo(btnAdd_, m_.btnAdd);
    moveWindowTo(btnCopy_, m_.btnCopy);
    moveWindowTo(btnDelete_, m_.btnDelete);
    moveWindowTo(btnUp_, m_.btnUp);
    moveWindowTo(btnDown_, m_.btnDown);
    moveWindowTo(btnType_, m_.btnType);
    moveWindowTo(btnPick_, m_.btnPick);
    moveWindowTo(btnRun_, m_.btnRun);
    moveWindowTo(chkEnabled_, m_.chkEnabled);
    moveWindowTo(chkMinimize_, m_.chkMinimize);
    placeEdit(editX_, m_.fX);
    placeEdit(editY_, m_.fY);
    placeEdit(editKey_, m_.fKey);
    placeEdit(editText_, m_.fText);
    placeEdit(editDuration_, m_.fDuration);
    placeEdit(editWait_, m_.fWait);
    placeEdit(editLoopCount_, m_.fLoopCount);
    placeEdit(editLoopInterval_, m_.fLoopInterval);
    placeEdit(editStartDelay_, m_.fStartDelay);

    UpdateListColumns();
    UpdateEditorVisibility();
    LayoutBlueprintView();
    UpdateControlStates();
}

void App::UpdateListColumns() {
    if (list_ == nullptr) {
        return;
    }
    const RECT lr = Px(m_.list);
    const int total = std::max(100, static_cast<int>(lr.right - lr.left));
    const int c0 = S(42);
    const int c1 = S(104);
    const int c3 = S(86);
    const int c4 = S(84);
    const int flex = std::max(S(110), total - c0 - c1 - c3 - c4);
    const int widths[5] = {c0, c1, flex, c3, c4};
    for (int i = 0; i < 5; ++i) {
        ListView_SetColumnWidth(list_, i, widths[i]);
    }
}

void App::UpdateEditorVisibility() {
    const bool script = !IsBlueprintMode();
    const bool active = script && selectedIndex_ >= 0 && selectedIndex_ < static_cast<int>(doc_.steps.size());
    const StepType type = active ? doc_.steps[static_cast<size_t>(selectedIndex_)].type : StepType::LeftClick;
    const bool coords = active && StepUsesCoords(type);
    const bool key = active && type == StepType::KeyPress;
    const bool text = active && type == StepType::TextInput;
    const bool delay = active && type == StepType::Delay;
    const bool wait = active && !delay;

    auto show = [](HWND child, bool visible) {
        if (child != nullptr) {
            ShowWindow(child, visible ? SW_SHOWNA : SW_HIDE);
        }
    };
    show(list_, script);
    show(btnAdd_, script);
    show(btnCopy_, script);
    show(btnDelete_, script);
    show(btnUp_, script);
    show(btnDown_, script);
    show(btnType_, script);
    show(editX_, coords);
    show(editY_, coords);
    show(btnPick_, coords);
    show(editKey_, key);
    show(editText_, text);
    show(editDuration_, delay);
    show(editWait_, wait);
    show(chkEnabled_, active);
    show(canvas_, !script);
}

void App::UpdateControlStates() {
    const bool idle = !running_ && !stopping_;
    const bool script = !IsBlueprintMode();
    const int count = static_cast<int>(doc_.steps.size());
    const bool hasSelection = script && selectedIndex_ >= 0 && selectedIndex_ < count;
    const StepType type = hasSelection ? doc_.steps[static_cast<size_t>(selectedIndex_)].type : StepType::LeftClick;

    auto enable = [](HWND child, bool enabled) {
        if (child != nullptr) {
            EnableWindow(child, enabled ? TRUE : FALSE);
        }
    };

    enable(btnAdd_, idle);
    enable(btnCopy_, idle && hasSelection);
    enable(btnDelete_, idle && hasSelection);
    enable(btnUp_, idle && hasSelection && selectedIndex_ > 0);
    enable(btnDown_, idle && hasSelection && selectedIndex_ + 1 < count);
    enable(list_, idle);
    enable(btnType_, idle && hasSelection);

    const bool editor = idle && hasSelection;
    const bool coords = editor && StepUsesCoords(type);
    enable(editX_, coords);
    enable(editY_, coords);
    enable(btnPick_, coords);
    enable(editKey_, editor && type == StepType::KeyPress);
    enable(editText_, editor && type == StepType::TextInput);
    enable(editDuration_, editor && type == StepType::Delay);
    enable(editWait_, editor && type != StepType::Delay);
    enable(chkEnabled_, editor);

    // Blueprint controls
    enable(canvas_, idle);
    for (HWND edit : inspEdits_) {
        enable(edit, idle);
    }
    for (HWND choice : inspChoices_) {
        enable(choice, idle);
    }
    enable(inspCheck_, idle);
    enable(inspPick_, idle);

    enable(editLoopCount_, idle);
    enable(editLoopInterval_, idle);
    enable(editStartDelay_, idle);
    enable(chkMinimize_, idle);
    enable(btnRun_, !stopping_);
}

bool App::IsEditControl(HWND hwnd) const {
    if (hwnd == nullptr) {
        return false;
    }
    const HWND edits[] = {editX_, editY_, editKey_, editText_, editDuration_, editWait_,
                          editLoopCount_, editLoopInterval_, editStartDelay_};
    for (HWND edit : edits) {
        if (edit == hwnd) {
            return true;
        }
    }
    return false;
}

// ===========================================================================
// Child controls
// ===========================================================================
HWND App::CreateEditControl(int id, bool digitsOnly, int limit) {
    DWORD style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL;
    if (digitsOnly) {
        style |= ES_NUMBER;
    }
    HWND edit = CreateWindowExW(0, L"EDIT", L"", style, 0, 0, 10, 10, hwnd_,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
    if (edit != nullptr) {
        SendMessageW(edit, EM_SETLIMITTEXT, static_cast<WPARAM>(limit), 0);
        SendMessageW(edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(0, 0));
    }
    return edit;
}

void App::CreateChildControls() {
    // ---- List view -------------------------------------------------------
    {
        const RECT lr = Px(m_.list);
        list_ = CreateWindowExW(0, WC_LISTVIEWW, L"",
                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS |
                                    LVS_NOSORTHEADER,
                                lr.left, lr.top, std::max(1, static_cast<int>(lr.right - lr.left)),
                                std::max(1, static_cast<int>(lr.bottom - lr.top)), hwnd_,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LIST)), instance_, nullptr);
        if (list_ != nullptr) {
            ListView_SetExtendedListViewStyle(list_, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
            SetWindowTheme(list_, L"Explorer", nullptr);
            const wchar_t* headers[] = {L"#", Tr(L"类型"), Tr(L"参数"), Tr(L"完成后等待"), Tr(L"状态")};
            for (int i = 0; i < 5; ++i) {
                LVCOLUMNW column{};
                column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
                column.fmt = LVCFMT_LEFT;
                column.cx = S(80);
                column.pszText = const_cast<wchar_t*>(headers[i]);
                ListView_InsertColumn(list_, i, &column);
            }
            SetWindowSubclass(list_, ListSubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));
        }
    }

    auto makeButton = [this](int id, const wchar_t* text, const RECT& base, ui::ButtonKind kind, ui::ButtonIcon icon,
                             HFONT font) -> HWND {
        return ui::CreateButton(hwnd_, id, text, Px(base), kind, icon, font);
    };

    btnAdd_ = makeButton(ID_BTN_ADD, Tr(L"添加步骤"), m_.btnAdd, ui::ButtonKind::Secondary, ui::ButtonIcon::Plus, gdiBold_);
    btnCopy_ = makeButton(ID_BTN_COPY, Tr(L"复制"), m_.btnCopy, ui::ButtonKind::Secondary, ui::ButtonIcon::None, gdiBold_);
    btnDelete_ =
        makeButton(ID_BTN_DELETE, Tr(L"删除"), m_.btnDelete, ui::ButtonKind::Secondary, ui::ButtonIcon::None, gdiBold_);
    btnUp_ = makeButton(ID_BTN_UP, Tr(L"上移"), m_.btnUp, ui::ButtonKind::Secondary, ui::ButtonIcon::ArrowUp, gdiBold_);
    btnDown_ =
        makeButton(ID_BTN_DOWN, Tr(L"下移"), m_.btnDown, ui::ButtonKind::Secondary, ui::ButtonIcon::ArrowDown, gdiBold_);
    btnType_ = makeButton(ID_BTN_TYPE, Tr(L"未选择步骤"), m_.btnType, ui::ButtonKind::Secondary, ui::ButtonIcon::ChevronDown,
                          gdiBody_);

    editX_ = CreateEditControl(ID_EDIT_X, false, 8);
    editY_ = CreateEditControl(ID_EDIT_Y, false, 8);
    btnPick_ =
        makeButton(ID_BTN_PICK, Tr(L"拾取坐标"), m_.btnPick, ui::ButtonKind::Secondary, ui::ButtonIcon::None, gdiBold_);
    editKey_ = CreateEditControl(ID_EDIT_KEY, false, kMaxKeyLen);
    editText_ = CreateEditControl(ID_EDIT_TEXT, false, kMaxTextLen);
    editDuration_ = CreateEditControl(ID_EDIT_DURATION, true, 7);
    editWait_ = CreateEditControl(ID_EDIT_WAIT, true, 7);
    chkEnabled_ = ui::CreateCheck(hwnd_, ID_CHK_ENABLED, Tr(L"启用此步骤"), Px(m_.chkEnabled), true, gdiBody_);

    editLoopCount_ = CreateEditControl(ID_EDIT_LOOP_COUNT, true, 7);
    editLoopInterval_ = CreateEditControl(ID_EDIT_LOOP_INTERVAL, true, 7);
    editStartDelay_ = CreateEditControl(ID_EDIT_START_DELAY, true, 4);
    chkMinimize_ =
        ui::CreateCheck(hwnd_, ID_CHK_MINIMIZE, Tr(L"开始时最小化本窗口"), Px(m_.chkMinimize), true, gdiBody_);
    btnRun_ =
        makeButton(ID_BTN_RUN, Tr(L"开始运行"), m_.btnRun, ui::ButtonKind::Primary, ui::ButtonIcon::Play, gdiRun_);

    auto placeEdit = [this](HWND edit, const RECT& frameBase) {
        if (edit == nullptr) {
            return;
        }
        const RECT f = Px(frameBase);
        const int ix = S(10);
        const int iy = S(5);
        MoveWindow(edit, f.left + ix, f.top + iy, std::max(8, static_cast<int>(f.right - f.left) - 2 * ix),
                   std::max(8, static_cast<int>(f.bottom - f.top) - 2 * iy), FALSE);
    };
    placeEdit(editX_, m_.fX);
    placeEdit(editY_, m_.fY);
    placeEdit(editKey_, m_.fKey);
    placeEdit(editText_, m_.fText);
    placeEdit(editDuration_, m_.fDuration);
    placeEdit(editWait_, m_.fWait);
    placeEdit(editLoopCount_, m_.fLoopCount);
    placeEdit(editLoopInterval_, m_.fLoopInterval);
    placeEdit(editStartDelay_, m_.fStartDelay);
}

// ===========================================================================
// Linear editor
// ===========================================================================
void App::LoadEditorFromStep() {
    suppressEditor_ = true;
    const bool active = selectedIndex_ >= 0 && selectedIndex_ < static_cast<int>(doc_.steps.size());
    if (!active) {
        SetWindowTextW(editX_, L"");
        SetWindowTextW(editY_, L"");
        SetWindowTextW(editKey_, L"");
        SetWindowTextW(editText_, L"");
        SetWindowTextW(editDuration_, L"");
        SetWindowTextW(editWait_, L"");
        ui::SetCheck(chkEnabled_, false);
        SetWindowTextW(btnType_, Tr(L"未选择步骤"));
    } else {
        const Step& step = doc_.steps[static_cast<size_t>(selectedIndex_)];
        SetWindowTextW(editX_, std::to_wstring(step.x).c_str());
        SetWindowTextW(editY_, std::to_wstring(step.y).c_str());
        SetWindowTextW(editKey_, step.key.c_str());
        SetWindowTextW(editText_, step.text.c_str());
        SetWindowTextW(editDuration_, std::to_wstring(step.durationMs).c_str());
        SetWindowTextW(editWait_, std::to_wstring(step.waitAfterMs).c_str());
        ui::SetCheck(chkEnabled_, step.enabled);
        SetWindowTextW(btnType_, StepTypeName(step.type));
    }
    suppressEditor_ = false;

    UpdateEditorVisibility();
    UpdateControlStates();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void App::OnEditorChanged() {
    if (suppressEditor_ || running_ || stopping_ || IsBlueprintMode()) {
        return;
    }
    if (selectedIndex_ < 0 || selectedIndex_ >= static_cast<int>(doc_.steps.size())) {
        return;
    }
    Step& step = doc_.steps[static_cast<size_t>(selectedIndex_)];
    if (StepUsesCoords(step.type)) {
        step.x = GetEditIntClamped(editX_, -kMaxCoordAbs, kMaxCoordAbs);
        step.y = GetEditIntClamped(editY_, -kMaxCoordAbs, kMaxCoordAbs);
    }
    if (step.type == StepType::Delay) {
        step.durationMs = GetEditIntClamped(editDuration_, 0, kMaxWaitMs);
    } else {
        step.waitAfterMs = GetEditIntClamped(editWait_, 0, kMaxWaitMs);
    }
    if (step.type == StepType::KeyPress) {
        std::wstring key = TrimWhitespace(GetEditText(editKey_));
        if (key.size() > static_cast<size_t>(kMaxKeyLen)) {
            key.resize(kMaxKeyLen);
        }
        step.key = std::move(key);
    }
    if (step.type == StepType::TextInput) {
        std::wstring text = GetEditText(editText_);
        if (text.size() > static_cast<size_t>(kMaxTextLen)) {
            text.resize(kMaxTextLen);
        }
        step.text = std::move(text);
    }
    step.enabled = ui::GetCheck(chkEnabled_);

    RefreshListRow(selectedIndex_);
    RECT right = Px(m_.rightCard);
    InvalidateRect(hwnd_, &right, FALSE);
    ScheduleSave();
}

void App::OnSettingsChanged() {
    if (suppressEditor_ || running_ || stopping_) {
        return;
    }
    doc_.loopCount = GetEditIntClamped(editLoopCount_, 0, kMaxRounds);
    doc_.loopIntervalMs = GetEditIntClamped(editLoopInterval_, 0, kMaxWaitMs);
    doc_.startDelaySec = GetEditIntClamped(editStartDelay_, 0, kMaxStartDelaySec);
    ScheduleSave();
}

void App::NormalizeField(HWND edit, int lo, int hi) {
    if (edit == nullptr) {
        return;
    }
    const int value = GetEditIntClamped(edit, lo, hi);
    const std::wstring canonical = std::to_wstring(value);
    if (GetEditText(edit) != canonical) {
        const bool previous = suppressEditor_;
        suppressEditor_ = true;
        SetWindowTextW(edit, canonical.c_str());
        suppressEditor_ = previous;
    }
}

void App::OnTypeButton() {
    if (running_ || stopping_ || selectedIndex_ < 0 || selectedIndex_ >= static_cast<int>(doc_.steps.size())) {
        return;
    }
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        return;
    }
    const StepType currentType = doc_.steps[static_cast<size_t>(selectedIndex_)].type;
    struct Item {
        StepType type;
        const wchar_t* label;
    };
    const Item items[kStepTypeCount] = {
        {StepType::LeftClick, Tr(L"左键单击\t单击鼠标左键一次")},
        {StepType::DoubleClick, Tr(L"左键双击\t快速连续单击左键两次")},
        {StepType::RightClick, Tr(L"右键单击\t单击鼠标右键一次")},
        {StepType::Move, Tr(L"移动鼠标\t只移动指针，不点击")},
        {StepType::KeyPress, Tr(L"键盘按键\t按下单键或组合键")},
        {StepType::TextInput, Tr(L"输入文本\t逐字符输入文字，支持中文")},
        {StepType::Delay, Tr(L"延时\t暂停指定的毫秒数")},
    };
    for (int i = 0; i < kStepTypeCount; ++i) {
        const UINT flags = MF_STRING | (items[i].type == currentType ? MF_CHECKED : 0);
        AppendMenuW(menu, flags, static_cast<UINT_PTR>(i + 1), items[i].label);
    }
    RECT br = Px(m_.btnType);
    MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&br), 2);
    SetForegroundWindow(hwnd_);
    const int command = static_cast<int>(TrackPopupMenuEx(
        menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, br.left, br.bottom + S(2),
        hwnd_, nullptr));
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (command >= 1 && command <= kStepTypeCount) {
        const StepType chosen = static_cast<StepType>(command - 1);
        if (chosen != currentType) {
            OnTypePicked(chosen);
        }
    }
}

void App::OnTypePicked(StepType type) {
    if (running_ || stopping_ || selectedIndex_ < 0 || selectedIndex_ >= static_cast<int>(doc_.steps.size())) {
        return;
    }
    Step& step = doc_.steps[static_cast<size_t>(selectedIndex_)];
    if (step.type == type) {
        return;
    }
    CancelTransientState();
    step.type = type;
    if (type == StepType::KeyPress && TrimWhitespace(step.key).empty()) {
        step.key = L"Enter";
    }
    if (type == StepType::Delay && step.durationMs <= 0) {
        step.durationMs = 500;
    }
    if (StepUsesCoords(type)) {
        step.x = ClampInt(step.x, -kMaxCoordAbs, kMaxCoordAbs);
        step.y = ClampInt(step.y, -kMaxCoordAbs, kMaxCoordAbs);
    }
    LoadEditorFromStep();
    RefreshListRow(selectedIndex_);
    UpdateIdleStatus(false);
    InvalidateRect(hwnd_, nullptr, FALSE);
    ScheduleSave();
}

// ===========================================================================
// List view
// ===========================================================================
std::wstring App::CountLabelText() const {
    const int total = static_cast<int>(doc_.steps.size());
    if (total == 0) {
        return Tr(L"暂无步骤");
    }
    int enabled = 0;
    for (const Step& step : doc_.steps) {
        if (step.enabled) {
            ++enabled;
        }
    }
    return FormatTr(L"共 %d 步 · 启用 %d", total, enabled);
}

void App::RefreshListRow(int index) {
    if (list_ == nullptr || index < 0 || index >= static_cast<int>(doc_.steps.size()) ||
        index >= ListView_GetItemCount(list_)) {
        return;
    }
    const Step& step = doc_.steps[static_cast<size_t>(index)];
    std::wstring typeName = StepTypeName(step.type);
    std::wstring parameter = FormatStepParameter(step);
    std::wstring wait = FormatStepWait(step);
    std::wstring state = step.enabled ? Tr(L"启用") : Tr(L"停用");
    ListView_SetItemText(list_, index, 1, typeName.data());
    ListView_SetItemText(list_, index, 2, parameter.data());
    ListView_SetItemText(list_, index, 3, wait.data());
    ListView_SetItemText(list_, index, 4, state.data());
}

void App::RebuildList() {
    if (list_ == nullptr) {
        return;
    }
    updatingList_ = true;
    SendMessageW(list_, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(list_);
    const int count = static_cast<int>(doc_.steps.size());
    for (int i = 0; i < count; ++i) {
        const Step& step = doc_.steps[static_cast<size_t>(i)];
        std::wstring number = std::to_wstring(i + 1);
        LVITEMW item{};
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.iSubItem = 0;
        item.pszText = number.data();
        const int row = ListView_InsertItem(list_, &item);
        if (row < 0) {
            continue;
        }
        std::wstring typeName = StepTypeName(step.type);
        std::wstring parameter = FormatStepParameter(step);
        std::wstring wait = FormatStepWait(step);
        std::wstring state = step.enabled ? Tr(L"启用") : Tr(L"停用");
        ListView_SetItemText(list_, row, 1, typeName.data());
        ListView_SetItemText(list_, row, 2, parameter.data());
        ListView_SetItemText(list_, row, 3, wait.data());
        ListView_SetItemText(list_, row, 4, state.data());
    }
    if (selectedIndex_ >= 0 && selectedIndex_ < count) {
        ListView_SetItemState(list_, selectedIndex_, LVIS_SELECTED | LVIS_FOCUSED,
                              LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(list_, selectedIndex_, FALSE);
    }
    SendMessageW(list_, WM_SETREDRAW, TRUE, 0);
    updatingList_ = false;
    InvalidateRect(list_, nullptr, FALSE);
}

void App::OnListSelectionChanged() {
    if (updatingList_ || running_ || stopping_ || list_ == nullptr || IsBlueprintMode()) {
        return;
    }
    int newSelection = -1;
    const int count = ListView_GetItemCount(list_);
    for (int i = 0; i < count; ++i) {
        if ((ListView_GetItemState(list_, i, LVIS_SELECTED) & LVIS_SELECTED) != 0) {
            newSelection = i;
            break;
        }
    }
    if (newSelection == selectedIndex_) {
        return;
    }
    CancelTransientState();
    selectedIndex_ = newSelection;
    LoadEditorFromStep();
    UpdateIdleStatus(false);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// ===========================================================================
// Step actions
// ===========================================================================
void App::FinishStructuralChange() {
    CancelTransientState();
    RebuildList();
    LoadEditorFromStep();
    UpdateControlStates();
    UpdateIdleStatus(false);
    ScheduleSave();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void App::OnAddStep() {
    if (running_ || stopping_ || IsBlueprintMode()) {
        return;
    }
    if (static_cast<int>(doc_.steps.size()) >= kMaxSteps) {
        SetTransientStatus(FormatTr(L"最多支持 %d 个步骤", kMaxSteps), StatusKind::Warning, 2200);
        return;
    }
    Step step;
    step.type = StepType::LeftClick;
    POINT cursor{};
    GetCursorPos(&cursor);
    step.x = ClampInt(cursor.x, -kMaxCoordAbs, kMaxCoordAbs);
    step.y = ClampInt(cursor.y, -kMaxCoordAbs, kMaxCoordAbs);
    step.durationMs = 500;
    step.waitAfterMs = 200;
    step.enabled = true;
    const int insertAt = (selectedIndex_ >= 0 && selectedIndex_ < static_cast<int>(doc_.steps.size()))
                             ? selectedIndex_ + 1
                             : static_cast<int>(doc_.steps.size());
    doc_.steps.insert(doc_.steps.begin() + insertAt, step);
    selectedIndex_ = insertAt;
    FinishStructuralChange();
}

void App::OnCopyStep() {
    if (running_ || stopping_ || selectedIndex_ < 0 || selectedIndex_ >= static_cast<int>(doc_.steps.size())) {
        return;
    }
    if (static_cast<int>(doc_.steps.size()) >= kMaxSteps) {
        SetTransientStatus(FormatTr(L"最多支持 %d 个步骤", kMaxSteps), StatusKind::Warning, 2200);
        return;
    }
    const Step copied = doc_.steps[static_cast<size_t>(selectedIndex_)];
    const int insertAt = selectedIndex_ + 1;
    doc_.steps.insert(doc_.steps.begin() + insertAt, copied);
    selectedIndex_ = insertAt;
    FinishStructuralChange();
}

void App::OnDeleteStep() {
    if (running_ || stopping_ || selectedIndex_ < 0 || selectedIndex_ >= static_cast<int>(doc_.steps.size())) {
        return;
    }
    doc_.steps.erase(doc_.steps.begin() + selectedIndex_);
    if (doc_.steps.empty()) {
        selectedIndex_ = -1;
    } else if (selectedIndex_ >= static_cast<int>(doc_.steps.size())) {
        selectedIndex_ = static_cast<int>(doc_.steps.size()) - 1;
    }
    FinishStructuralChange();
}

void App::OnMoveStep(int delta) {
    if (running_ || stopping_ || selectedIndex_ < 0 || selectedIndex_ >= static_cast<int>(doc_.steps.size())) {
        return;
    }
    const int target = selectedIndex_ + delta;
    if (target < 0 || target >= static_cast<int>(doc_.steps.size())) {
        return;
    }
    std::swap(doc_.steps[static_cast<size_t>(selectedIndex_)], doc_.steps[static_cast<size_t>(target)]);
    selectedIndex_ = target;
    FinishStructuralChange();
}

void App::OnEnabledToggled() {
    if (suppressEditor_ || running_ || stopping_ || selectedIndex_ < 0 ||
        selectedIndex_ >= static_cast<int>(doc_.steps.size())) {
        return;
    }
    doc_.steps[static_cast<size_t>(selectedIndex_)].enabled = ui::GetCheck(chkEnabled_);
    CancelTransientState();
    RefreshListRow(selectedIndex_);
    UpdateIdleStatus(false);
    InvalidateRect(hwnd_, nullptr, FALSE);
    ScheduleSave();
}

void App::OnMinimizeToggled() {
    if (suppressEditor_ || running_ || stopping_) {
        return;
    }
    doc_.minimizeOnStart = ui::GetCheck(chkMinimize_);
    ScheduleSave();
}

// ===========================================================================
// Coordinate picking & status
// ===========================================================================
void App::SetStatus(const std::wstring& text, StatusKind kind) {
    if (statusText_ == text && statusKind_ == kind) {
        return;
    }
    statusText_ = text;
    statusKind_ = kind;
    if (hwnd_ != nullptr) {
        RECT area = Px(m_.statusArea);
        if (area.right > area.left) {
            InvalidateRect(hwnd_, &area, FALSE);
        } else {
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }
}

void App::CancelTransientState() {
    if (picking_) {
        KillTimer(hwnd_, kTimerPick);
        picking_ = false;
    }
    if (transientActive_) {
        KillTimer(hwnd_, kTimerTransient);
        transientActive_ = false;
    }
}

void App::UpdateIdleStatus(bool cancelTransient) {
    if (cancelTransient) {
        CancelTransientState();
    }
    if (running_ || stopping_ || transientActive_ || picking_) {
        return;
    }
    if (IsBlueprintMode()) {
        const int nodeCount = static_cast<int>(doc_.graph.nodes.size());
        const int linkCount = static_cast<int>(doc_.graph.links.size());
        if (CountNodesOfType(doc_.graph, NodeType::Action) == 0 &&
            CountNodesOfType(doc_.graph, NodeType::Condition) == 0 &&
            CountNodesOfType(doc_.graph, NodeType::StateDetect) == 0) {
            SetStatus(Tr(L"就绪 · 从开始节点连线，或右键画布添加节点"), StatusKind::Neutral);
        } else {
            SetStatus(FormatTr(L"就绪 · 规则蓝图：%d 个节点 · %d 条连线", nodeCount, linkCount), StatusKind::Idle);
        }
        return;
    }
    const int total = static_cast<int>(doc_.steps.size());
    int enabled = 0;
    for (const Step& step : doc_.steps) {
        if (step.enabled) {
            ++enabled;
        }
    }
    if (total == 0) {
        SetStatus(Tr(L"就绪 · 还没有步骤"), StatusKind::Neutral);
    } else if (enabled == 0) {
        SetStatus(Tr(L"就绪 · 还没有启用的步骤"), StatusKind::Neutral);
    } else {
        SetStatus(FormatTr(L"就绪 · 已启用 %d / %d 个步骤", enabled, total), StatusKind::Idle);
    }
}

void App::SetTransientStatus(const std::wstring& text, StatusKind kind, UINT ms) {
    if (running_ || stopping_) {
        return;
    }
    transientActive_ = true;
    KillTimer(hwnd_, kTimerTransient);
    SetStatus(text, kind);
    SetTimer(hwnd_, kTimerTransient, ms, nullptr);
}

void App::OnTransientTimer() {
    KillTimer(hwnd_, kTimerTransient);
    transientActive_ = false;
    if (!running_ && !stopping_ && !picking_) {
        UpdateIdleStatus(false);
    }
}

void App::OnPickButton() {
    if (running_ || stopping_ || selectedIndex_ < 0 || selectedIndex_ >= static_cast<int>(doc_.steps.size())) {
        return;
    }
    if (!StepUsesCoords(doc_.steps[static_cast<size_t>(selectedIndex_)].type)) {
        return;
    }
    if (picking_) {
        // Clicking the button again cancels the countdown.
        CancelTransientState();
        UpdateIdleStatus(false);
        return;
    }
    StartPickCountdown();
}

void App::StartPickCountdown() {
    if (running_ || stopping_ || selectedIndex_ < 0 || selectedIndex_ >= static_cast<int>(doc_.steps.size())) {
        return;
    }
    if (!StepUsesCoords(doc_.steps[static_cast<size_t>(selectedIndex_)].type)) {
        return;
    }
    CancelTransientState();
    transientActive_ = true; // Return to the idle message after the capture message expires.
    picking_ = true;
    pickRemaining_ = ClampInt(prefs_.pickCountdownSec, 1, 10);
    SetStatus(FormatTr(L"取点倒计时 %d 秒 · 请将鼠标移到目标位置", pickRemaining_), StatusKind::Warning);
    SetTimer(hwnd_, kTimerPick, 1000, nullptr);
}

void App::OnPickTimer() {
    if (!picking_) {
        return;
    }
    --pickRemaining_;
    if (pickRemaining_ > 0) {
        SetStatus(FormatTr(L"取点倒计时 %d 秒 · 请将鼠标移到目标位置", pickRemaining_), StatusKind::Warning);
        return;
    }
    KillTimer(hwnd_, kTimerPick);
    picking_ = false;
    CaptureCursorToSelectedStep();
}

void App::OnHotkeyPick() {
    if (running_ || stopping_) {
        return;
    }
    if (IsBlueprintMode()) {
        PickCursorForSelectedNode();
        return;
    }
    if (selectedIndex_ < 0 || selectedIndex_ >= static_cast<int>(doc_.steps.size()) ||
        !StepUsesCoords(doc_.steps[static_cast<size_t>(selectedIndex_)].type)) {
        SetTransientStatus(Tr(L"请先选中一个点击或移动步骤，再按 F7 拾取坐标"), StatusKind::Warning, 2400);
        return;
    }
    if (picking_) {
        KillTimer(hwnd_, kTimerPick);
        picking_ = false;
    }
    CaptureCursorToSelectedStep();
}

void App::CaptureCursorToSelectedStep() {
    if (selectedIndex_ < 0 || selectedIndex_ >= static_cast<int>(doc_.steps.size())) {
        return;
    }
    Step& step = doc_.steps[static_cast<size_t>(selectedIndex_)];
    if (!StepUsesCoords(step.type)) {
        return;
    }
    POINT cursor{};
    GetCursorPos(&cursor);
    step.x = ClampInt(cursor.x, -kMaxCoordAbs, kMaxCoordAbs);
    step.y = ClampInt(cursor.y, -kMaxCoordAbs, kMaxCoordAbs);

    const bool previous = suppressEditor_;
    suppressEditor_ = true;
    SetWindowTextW(editX_, std::to_wstring(step.x).c_str());
    SetWindowTextW(editY_, std::to_wstring(step.y).c_str());
    suppressEditor_ = previous;

    RefreshListRow(selectedIndex_);
    ScheduleSave();
    SetTransientStatus(FormatTr(L"已拾取坐标 (%d, %d)", step.x, step.y), StatusKind::Success, 1800);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// ===========================================================================
// Hotkeys
// ===========================================================================
void App::RegisterHotkeys() {
    hkF6_ = RegisterHotKey(hwnd_, HOTKEY_F6, MOD_NOREPEAT, VK_F6) != FALSE;
    hkF7_ = RegisterHotKey(hwnd_, HOTKEY_F7, MOD_NOREPEAT, VK_F7) != FALSE;
    hkF8_ = RegisterHotKey(hwnd_, HOTKEY_F8, MOD_NOREPEAT, VK_F8) != FALSE;

    struct Entry {
        bool registered;
        const wchar_t* label;
    };
    const Entry entries[] = {
        {hkF6_, Tr(L"F6 开始 / 停止")},
        {hkF7_, Tr(L"F7 拾取坐标")},
        {hkF8_, Tr(L"F8 立即停止")},
    };
    hotkeyHint_.clear();
    bool anyMissing = false;
    for (const Entry& entry : entries) {
        if (!entry.registered) {
            anyMissing = true;
            continue;
        }
        if (!hotkeyHint_.empty()) {
            hotkeyHint_ += L"   ·   ";
        }
        hotkeyHint_ += entry.label;
    }
    if (hotkeyHint_.empty()) {
        hotkeyHint_ = Tr(L"全局热键不可用，请使用界面按钮");
    } else if (anyMissing) {
        hotkeyHint_ += Tr(L"（部分热键被占用）");
    }
}

void App::UnregisterHotkeys() {
    if (hkF6_) {
        UnregisterHotKey(hwnd_, HOTKEY_F6);
    }
    if (hkF7_) {
        UnregisterHotKey(hwnd_, HOTKEY_F7);
    }
    if (hkF8_) {
        UnregisterHotKey(hwnd_, HOTKEY_F8);
    }
    hkF6_ = hkF7_ = hkF8_ = false;
}

// ===========================================================================
// Run control
// ===========================================================================
void App::OnRunButton() {
    if (running_) {
        RequestStop();
    } else {
        StartRun();
    }
}

void App::StartRun() {
    if (running_ || stopping_) {
        return;
    }
    CancelTransientState();

    doc_.loopCount = GetEditIntClamped(editLoopCount_, 0, kMaxRounds);
    doc_.loopIntervalMs = GetEditIntClamped(editLoopInterval_, 0, kMaxWaitMs);
    doc_.startDelaySec = GetEditIntClamped(editStartDelay_, 0, kMaxStartDelaySec);
    doc_.minimizeOnStart = ui::GetCheck(chkMinimize_);
    suppressEditor_ = true;
    SetWindowTextW(editLoopCount_, std::to_wstring(doc_.loopCount).c_str());
    SetWindowTextW(editLoopInterval_, std::to_wstring(doc_.loopIntervalMs).c_str());
    SetWindowTextW(editStartDelay_, std::to_wstring(doc_.startDelaySec).c_str());
    suppressEditor_ = false;

    const bool blueprint = IsBlueprintMode();
    std::wstring error;
    if (blueprint) {
        if (!ValidateBlueprint(doc_.graph, &error)) {
            SetStatus(Tr(L"无法开始运行，请检查蓝图设置"), StatusKind::Error);
            MessageBeep(MB_ICONWARNING);
            MessageBoxW(hwnd_, error.c_str(), Tr(L"无法开始运行"), MB_OK | MB_ICONWARNING);
            UpdateIdleStatus(true);
            return;
        }
        activeGraph_ = doc_.graph;
    } else {
        if (!ValidateSequence(doc_.steps, &error)) {
            SetStatus(Tr(L"无法开始运行，请检查步骤设置"), StatusKind::Error);
            MessageBeep(MB_ICONWARNING);
            MessageBoxW(hwnd_, error.c_str(), Tr(L"无法开始运行"), MB_OK | MB_ICONWARNING);
            UpdateIdleStatus(true);
            return;
        }
        snapshot_.clear();
        snapshot_.reserve(doc_.steps.size());
        for (size_t i = 0; i < doc_.steps.size(); ++i) {
            if (doc_.steps[i].enabled) {
                snapshot_.push_back(StepSnapshot{doc_.steps[i], static_cast<int>(i)});
            }
        }
    }
    activeSettings_.loopCount = doc_.loopCount;
    activeSettings_.loopIntervalMs = doc_.loopIntervalMs;
    activeSettings_.startDelayMs = doc_.startDelaySec * 1000;

    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (stopEvent_ == nullptr) {
        SetStatus(Tr(L"无法启动运行（系统资源不足）"), StatusKind::Error);
        MessageBoxW(hwnd_, Tr(L"系统资源不足，无法创建运行控制事件。"), Tr(L"无法开始运行"), MB_OK | MB_ICONERROR);
        UpdateIdleStatus(true);
        return;
    }

    runError_.clear();
    running_ = true;
    stopping_ = false;
    minimizedByRun_ = false;
    countdownActive_ = false;
    runningNodeId_ = -1;

    ui::SetButtonKind(btnRun_, ui::ButtonKind::Danger, ui::ButtonIcon::Stop);
    SetWindowTextW(btnRun_, Tr(L"停止运行"));
    UpdateControlStates();
    ScheduleSave();

    if (doc_.minimizeOnStart) {
        minimizedByRun_ = true;
        ShowWindow(hwnd_, SW_MINIMIZE);
    }

    if (activeSettings_.startDelayMs > 0) {
        countdownActive_ = true;
        countdownStart_ = GetTickCount64();
        countdownTotalMs_ = activeSettings_.startDelayMs;
        OnCountdownTimer();
        SetTimer(hwnd_, kTimerCountdown, 100, nullptr);
    } else {
        SetStatus(Tr(L"正在运行…"), StatusKind::Running);
    }

    worker_ = std::thread([this, blueprint]() {
        std::wstring localError;
        ExecResult result = ExecResult::Failed;
        try {
            if (blueprint) {
                result = RunBlueprint(
                    activeGraph_, activeSettings_, stopEvent_,
                    [this](const BlueprintProgress& info) {
                        PostMessageW(hwnd_, WM_APP_BP_PROGRESS, static_cast<WPARAM>(info.round),
                                     static_cast<LPARAM>(info.nodeId));
                    },
                    &localError, nullptr);
            } else {
                result = RunSequence(
                    snapshot_, activeSettings_, stopEvent_,
                    [this](const ProgressInfo& info) {
                        const int packed = (info.originalIndex & 0xFFFF) | ((info.execIndex & 0xFF) << 16) |
                                           ((info.execCount & 0xFF) << 24);
                        PostMessageW(hwnd_, WM_APP_PROGRESS, static_cast<WPARAM>(info.round),
                                     static_cast<LPARAM>(packed));
                    },
                    &localError);
            }
        } catch (...) {
            localError = Tr(L"运行时发生未预期的错误");
            result = ExecResult::Failed;
        }
        if (result == ExecResult::Failed) {
            runError_ = localError;
        }
        PostMessageW(hwnd_, WM_APP_DONE, static_cast<WPARAM>(result), 0);
    });
}

void App::RequestStop() {
    if (!running_ || stopping_) {
        return;
    }
    stopping_ = true;
    if (stopEvent_ != nullptr) {
        SetEvent(stopEvent_);
    }
    SetStatus(Tr(L"正在停止…"), StatusKind::Warning);
    UpdateControlStates();
}

void App::OnCountdownTimer() {
    if (!running_ || !countdownActive_) {
        return;
    }
    const ULONGLONG elapsed = GetTickCount64() - countdownStart_;
    const long long remaining = static_cast<long long>(countdownTotalMs_) - static_cast<long long>(elapsed);
    if (remaining > 0) {
        const std::wstring text =
            FormatTr(L"启动倒计时 · %.1f 秒后开始运行", static_cast<double>(remaining) / 1000.0);
        SetStatus(text, StatusKind::Running);
    } else {
        SetStatus(Tr(L"正在运行…"), StatusKind::Running);
    }
}

void App::OnProgressMessage(int round, int packed) {
    if (!running_ || stopping_) {
        return;
    }
    if (countdownActive_) {
        KillTimer(hwnd_, kTimerCountdown);
        countdownActive_ = false;
    }
    const int originalIndex = packed & 0xFFFF;
    const int execIndex = (packed >> 16) & 0xFF;
    const int execCount = (packed >> 24) & 0xFF;
    const wchar_t* typeName = (originalIndex >= 0 && originalIndex < static_cast<int>(doc_.steps.size()))
                                  ? StepTypeName(doc_.steps[static_cast<size_t>(originalIndex)].type)
                                  : Tr(L"步骤");
    const std::wstring text =
        activeSettings_.loopCount > 0
            ? FormatTr(L"第 %d/%d 轮 · 步骤 %d/%d：%ls", round, activeSettings_.loopCount, execIndex + 1, execCount,
                       typeName)
            : FormatTr(L"第 %d 轮 · 步骤 %d/%d：%ls", round, execIndex + 1, execCount, typeName);
    SetStatus(text, StatusKind::Running);
}

void App::OnBlueprintProgressMessage(int round, int nodeId) {
    if (!running_ || stopping_) {
        return;
    }
    if (countdownActive_) {
        KillTimer(hwnd_, kTimerCountdown);
        countdownActive_ = false;
    }
    if (runningNodeId_ != nodeId) {
        runningNodeId_ = nodeId;
        if (canvas_ != nullptr && IsWindow(canvas_)) {
            InvalidateRect(canvas_, nullptr, FALSE);
        }
    }
    const BlueprintNode* node = FindNode(activeGraph_, nodeId);
    const std::wstring title = node != nullptr ? NodeDisplayTitle(*node) : Tr(L"节点");
    const std::wstring text =
        activeSettings_.loopCount > 0
            ? FormatTr(L"第 %d/%d 轮 · 节点 #%d：%ls", round, activeSettings_.loopCount, nodeId, title.c_str())
            : FormatTr(L"第 %d 轮 · 节点 #%d：%ls", round, nodeId, title.c_str());
    SetStatus(text, StatusKind::Running);
}

void App::OnRunDone(ExecResult result) {
    KillTimer(hwnd_, kTimerCountdown);
    countdownActive_ = false;
    if (worker_.joinable()) {
        worker_.join();
    }
    if (stopEvent_ != nullptr) {
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
    }
    running_ = false;
    stopping_ = false;
    runningNodeId_ = -1;
    if (canvas_ != nullptr && IsWindow(canvas_)) {
        InvalidateRect(canvas_, nullptr, FALSE);
    }

    const int totalLoops = activeSettings_.loopCount;
    const bool wasMinimized = minimizedByRun_;
    minimizedByRun_ = false;

    ui::SetButtonKind(btnRun_, ui::ButtonKind::Primary, ui::ButtonIcon::Play);
    SetWindowTextW(btnRun_, Tr(L"开始运行"));
    UpdateControlStates();

    if (wasMinimized) {
        if (IsIconic(hwnd_)) {
            ShowWindow(hwnd_, SW_RESTORE);
        }
        SetForegroundWindow(hwnd_);
    }

    switch (result) {
        case ExecResult::Completed:
            SetStatus(FormatTr(L"运行完成 · 共 %d 轮", totalLoops), StatusKind::Success);
            break;
        case ExecResult::Stopped:
            SetStatus(Tr(L"已停止运行"), StatusKind::Neutral);
            break;
        case ExecResult::Failed:
        default:
            SetStatus(Tr(L"运行出错，已停止"), StatusKind::Error);
            MessageBoxW(hwnd_, runError_.empty() ? Tr(L"执行过程中发生未知错误。") : runError_.c_str(), Tr(L"运行出错"),
                        MB_OK | MB_ICONERROR);
            break;
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// ===========================================================================
// Painting
// ===========================================================================
void App::Paint() {
    PAINTSTRUCT ps{};
    HDC hdc = BeginPaint(hwnd_, &ps);
    if (hdc == nullptr) {
        return;
    }
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    if (width <= 0 || height <= 0) {
        EndPaint(hwnd_, &ps);
        return;
    }

    Gdiplus::Bitmap buffer(width, height, PixelFormat32bppPARGB);
    if (buffer.GetLastStatus() != Gdiplus::Ok) {
        FillRect(hdc, &client, brushWhite_);
        EndPaint(hwnd_, &ps);
        return;
    }

    {
        Gdiplus::Graphics g(&buffer);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        g.Clear(kColorBg);
        PaintNavBar(g, width);
        PaintHeader(g, width);
        if (IsBlueprintMode()) {
            PaintBlueprintCards(g);
            PaintInspector(g);
        } else {
            PaintCards(g);
            PaintFieldFrames(g);
            PaintPreview(g);
        }
    }

    {
        Gdiplus::Graphics screen(hdc);
        screen.DrawImage(&buffer, 0, 0);
    }
    EndPaint(hwnd_, &ps);
}

void App::PaintNavBar(Gdiplus::Graphics& g, int width) {
    (void)width;
    const RECT bar = Px(m_.navBar);
    Gdiplus::SolidBrush white(kColorCard);
    g.FillRectangle(&white, static_cast<INT>(bar.left), static_cast<INT>(bar.top),
                    static_cast<INT>(bar.right - bar.left), static_cast<INT>(bar.bottom - bar.top));
    {
        Gdiplus::Pen line(kColorCardBorder, 1.0f);
        g.DrawLine(&line, static_cast<Gdiplus::REAL>(bar.left), static_cast<Gdiplus::REAL>(bar.bottom - 1),
                   static_cast<Gdiplus::REAL>(bar.right), static_cast<Gdiplus::REAL>(bar.bottom - 1));
    }

    // Brand tile with the mouse cursor glyph.
    const float lx = static_cast<float>(S(16));
    const float ly = static_cast<float>(S(10));
    const float ls = static_cast<float>(S(26));
    {
        Gdiplus::LinearGradientBrush gradient(Gdiplus::PointF(lx, ly), Gdiplus::PointF(lx + ls, ly + ls),
                                              Gdiplus::Color(0x3B, 0x82, 0xF6), Gdiplus::Color(0x1D, 0x4E, 0xD8));
        Gdiplus::GraphicsPath tile;
        AddRoundPath(tile, lx, ly, ls, ls, Sf(7.0f));
        g.FillPath(&gradient, &tile);

        static const float kCursor[7][2] = {
            {0.295f, 0.205f}, {0.295f, 0.715f}, {0.405f, 0.610f}, {0.500f, 0.825f},
            {0.592f, 0.783f}, {0.497f, 0.570f}, {0.655f, 0.548f},
        };
        Gdiplus::PointF points[7];
        for (int i = 0; i < 7; ++i) {
            points[i] = Gdiplus::PointF(lx + kCursor[i][0] * ls, ly + kCursor[i][1] * ls);
        }
        Gdiplus::SolidBrush cursorBrush(Gdiplus::Color(255, 255, 255, 255));
        g.FillPolygon(&cursorBrush, points, 7);
    }

    Gdiplus::StringFormat measureFormat;
    measureFormat.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    measureFormat.SetHotkeyPrefix(Gdiplus::HotkeyPrefixNone);
    Gdiplus::RectF brandBounds{};
    g.MeasureString(L"ClickFlow", 9, fNavBold_.get(), Gdiplus::PointF(0, 0), &measureFormat, &brandBounds);
    const int brandX = S(50);
    const RECT brandRect{brandX, S(9), brandX + S(96), S(37)};
    DrawGpText(g, L"ClickFlow", *fNavBold_, brandRect, Gdiplus::Color(0x0F, 0x17, 0x2A), Gdiplus::StringAlignmentNear,
               Gdiplus::StringAlignmentCenter);
    const int subLeft = brandX + static_cast<int>(brandBounds.Width) + S(3);
    const RECT cnRect{subLeft, S(11), S(154), S(37)};
    DrawGpText(g, Tr(L"连点器"), *fSmall_, cnRect, kColorSecondary, Gdiplus::StringAlignmentNear,
               Gdiplus::StringAlignmentCenter);

    // Navigation items.
    for (int i = 0; i < static_cast<int>(NavItem::Count); ++i) {
        const RECT item = Px(m_.navItem[i]);
        const bool hovered = navHover_ == i;
        if (hovered) {
            FillRoundRect(g, item, Sf(7.0f), Gdiplus::Color(0xEF, 0xF6, 0xFF));
        }
        const Gdiplus::Color color = hovered ? kColorAccent : kColorTextSoft;
        const Gdiplus::Font& font = hovered ? *fNavBold_ : *fNav_;
        RECT textRect = item;
        if (kNavHasMenu[i]) {
            textRect.right -= S(14);
        }
        DrawGpText(g, Tr(kNavLabels[i]), font, textRect, color, Gdiplus::StringAlignmentCenter,
                   Gdiplus::StringAlignmentCenter);
        if (kNavHasMenu[i]) {
            const float cx = static_cast<float>(item.right) - Sf(14.0f);
            const float cy = static_cast<float>((item.top + item.bottom) / 2) + Sf(1.0f);
            const float hw = Sf(3.6f);
            const float hh = Sf(2.2f);
            Gdiplus::PointF tri[3] = {
                Gdiplus::PointF(cx - hw, cy - hh),
                Gdiplus::PointF(cx + hw, cy - hh),
                Gdiplus::PointF(cx, cy + hh),
            };
            Gdiplus::SolidBrush triBrush(color);
            g.FillPolygon(&triBrush, tri, 3);
        }
    }
}

void App::PaintHeader(Gdiplus::Graphics& g, int width) {
    (void)width;
    const RECT titleRect = Px(m_.docTitle);
    const std::wstring title = DocumentDisplayName();
    DrawGpText(g, title, *fDocTitle_, titleRect, Gdiplus::Color(0x0F, 0x17, 0x2A), Gdiplus::StringAlignmentNear,
               Gdiplus::StringAlignmentCenter);

    // Document type badge right after the title.
    Gdiplus::StringFormat measureFormat;
    measureFormat.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    measureFormat.SetHotkeyPrefix(Gdiplus::HotkeyPrefixNone);
    Gdiplus::RectF titleBounds{};
    g.MeasureString(title.c_str(), static_cast<INT>(title.size()), fDocTitle_.get(), Gdiplus::PointF(0, 0),
                    &measureFormat, &titleBounds);
    const std::wstring badge = ScriptKindName(doc_.kind);
    Gdiplus::RectF badgeBounds{};
    g.MeasureString(badge.c_str(), static_cast<INT>(badge.size()), fSmallBold_.get(), Gdiplus::PointF(0, 0),
                    &measureFormat, &badgeBounds);
    const int badgeH = S(20);
    const int badgeW = static_cast<int>(badgeBounds.Width) + S(16);
    const int badgeX = std::min(titleRect.left + static_cast<int>(titleBounds.Width) + S(10),
                                titleRect.right - badgeW);
    const int badgeY = titleRect.top + (static_cast<int>(titleRect.bottom - titleRect.top) - badgeH) / 2;
    const RECT badgeRect{badgeX, badgeY, badgeX + badgeW, badgeY + badgeH};
    const bool blueprint = IsBlueprintMode();
    FillRoundRect(g, badgeRect, Sf(6.0f), blueprint ? Gdiplus::Color(0xEC, 0xFD, 0xF5) : Gdiplus::Color(0xEE, 0xF2, 0xFF));
    DrawGpText(g, badge, *fSmallBold_, badgeRect, blueprint ? Gdiplus::Color(0x04, 0x78, 0x57) : Gdiplus::Color(0x43, 0x38, 0xCA),
               Gdiplus::StringAlignmentCenter, Gdiplus::StringAlignmentCenter);

    DrawGpText(g, DocumentSubtitle(), *fSubtitle_, Px(m_.docSubtitle), kColorSecondary, Gdiplus::StringAlignmentNear,
               Gdiplus::StringAlignmentCenter);

    // Status indicator on the right side of the header.
    Gdiplus::Color dotColor;
    switch (statusKind_) {
        case StatusKind::Idle:
        case StatusKind::Success:
            dotColor = Gdiplus::Color(16, 185, 129);
            break;
        case StatusKind::Running:
            dotColor = Gdiplus::Color(37, 99, 235);
            break;
        case StatusKind::Warning:
            dotColor = Gdiplus::Color(217, 119, 6);
            break;
        case StatusKind::Error:
            dotColor = Gdiplus::Color(220, 38, 38);
            break;
        case StatusKind::Neutral:
        default:
            dotColor = Gdiplus::Color(100, 116, 139);
            break;
    }

    const RECT area = Px(m_.statusArea);
    const int maxRight = area.right;
    const int minLeft = area.left;
    Gdiplus::RectF bounds{};
    if (!statusText_.empty()) {
        g.MeasureString(statusText_.c_str(), static_cast<INT>(statusText_.size()), fBold_.get(), Gdiplus::PointF(0, 0),
                        &measureFormat, &bounds);
    }
    const float dotCx = std::max(static_cast<float>(minLeft), static_cast<float>(maxRight) - bounds.Width - Sf(11.0f));
    const float dotCy = static_cast<float>(area.top) + Sf(12.0f);
    {
        Gdiplus::SolidBrush halo(Gdiplus::Color(42, dotColor.GetR(), dotColor.GetG(), dotColor.GetB()));
        g.FillEllipse(&halo, dotCx - Sf(7.0f), dotCy - Sf(7.0f), Sf(14.0f), Sf(14.0f));
        Gdiplus::SolidBrush dot(dotColor);
        g.FillEllipse(&dot, dotCx - Sf(4.0f), dotCy - Sf(4.0f), Sf(8.0f), Sf(8.0f));
    }

    const RECT statusRect{minLeft, area.top, maxRight, area.top + S(25)};
    DrawGpText(g, statusText_, *fBold_, statusRect, kColorText, Gdiplus::StringAlignmentFar,
               Gdiplus::StringAlignmentCenter);
    const RECT hotkeyRect{minLeft, area.top + S(25), maxRight, area.top + S(45)};
    DrawGpText(g, hotkeyHint_, *fSmall_, hotkeyRect, Gdiplus::Color(0x76, 0x86, 0x9C), Gdiplus::StringAlignmentFar,
               Gdiplus::StringAlignmentCenter);
}

void App::PaintCards(Gdiplus::Graphics& g) {
    RECT leftCard = Px(m_.leftCard);
    RECT rightCard = Px(m_.rightCard);
    RECT bottomCard = Px(m_.bottomCard);
    const float radius = Sf(10.0f);
    DrawCard(g, leftCard, radius, S(1));
    DrawCard(g, rightCard, radius, S(1));
    DrawCard(g, bottomCard, radius, S(1));

    // ---- Left card titles ------------------------------------------------
    DrawGpText(g, Tr(L"步骤序列"), *fCardTitle_, Px(m_.leftTitle), kColorText);
    DrawGpText(g, CountLabelText(), *fSmall_, Px(m_.leftCount), kColorSecondary, Gdiplus::StringAlignmentFar);

    // ---- Right card text -------------------------------------------------
    const bool active = selectedIndex_ >= 0 && selectedIndex_ < static_cast<int>(doc_.steps.size());
    const StepType type = active ? doc_.steps[static_cast<size_t>(selectedIndex_)].type : StepType::LeftClick;

    DrawGpText(g, Tr(L"步骤设置"), *fCardTitle_, Px(m_.rightTitle), kColorText);
    DrawGpText(g, active ? Tr(L"修改会立即生效，并自动保存") : Tr(L"添加或选择步骤后，可在此编辑参数"), *fSmall_,
               Px(m_.editorHint), kColorMuted);
    DrawGpText(g, Tr(L"步骤类型"), *fSmall_, Px(m_.typeLabel), active ? kColorSecondary : kColorMuted);

    if (active) {
        switch (type) {
            case StepType::LeftClick:
            case StepType::DoubleClick:
            case StepType::RightClick:
            case StepType::Move: {
                DrawGpText(g, Tr(L"X 坐标"), *fSmall_, Px(m_.lblX), kColorSecondary);
                DrawGpText(g, Tr(L"Y 坐标"), *fSmall_, Px(m_.lblY), kColorSecondary);
                DrawGpText(g, Tr(L"提示：按 F7 或点击「拾取坐标」记录鼠标位置"), *fSmall_, Px(m_.hint1), kColorMuted);
                break;
            }
            case StepType::KeyPress: {
                DrawGpText(g, Tr(L"按键 / 组合键"), *fSmall_, Px(m_.lblParam), kColorSecondary);
                DrawGpText(g, Tr(L"示例：Enter、Space、A、Ctrl+C、Alt+Tab、F5"), *fSmall_, Px(m_.hint1), kColorMuted);
                DrawGpText(g, Tr(L"支持 Ctrl / Alt / Shift / Win 组合与 F1–F24 功能键"), *fSmall_, Px(m_.hint2),
                           kColorMuted);
                break;
            }
            case StepType::TextInput: {
                DrawGpText(g, Tr(L"文本内容"), *fSmall_, Px(m_.lblParam), kColorSecondary);
                DrawGpText(g, Tr(L"支持中文、符号与 Emoji，将逐字符输入到当前焦点窗口"), *fSmall_, Px(m_.hint1),
                           kColorMuted);
                DrawGpText(g, Tr(L"最多 512 个字符，空格会按原样输入"), *fSmall_, Px(m_.hint2), kColorMuted);
                break;
            }
            case StepType::Delay: {
                DrawGpText(g, Tr(L"等待时长（毫秒）"), *fSmall_, Px(m_.lblParam), kColorSecondary);
                DrawGpText(g, Tr(L"执行到此步骤时会暂停指定时长"), *fSmall_, Px(m_.hint1), kColorMuted);
                DrawGpText(g, Tr(L"到时后继续下一步，可按 F6 或 F8 立即停止"), *fSmall_, Px(m_.hint2), kColorMuted);
                break;
            }
            default:
                break;
        }
        if (type != StepType::Delay) {
            DrawGpText(g, Tr(L"完成后再等待（毫秒）"), *fSmall_, Px(m_.lblWait), kColorSecondary);
        }
    }

    // ---- Bottom card labels ---------------------------------------------
    DrawGpText(g, Tr(L"循环次数"), *fSmall_, Px(m_.lblLoopCount), kColorSecondary);
    DrawGpText(g, Tr(L"0 = 无限"), *fSmall_, Px(m_.lblInfinite), kColorMuted);
    DrawGpText(g, Tr(L"循环间隔 (ms)"), *fSmall_, Px(m_.lblLoopInterval), kColorSecondary);
    DrawGpText(g, Tr(L"启动延时 (s)"), *fSmall_, Px(m_.lblStartDelay), kColorSecondary);
}

void App::PaintFieldFrames(Gdiplus::Graphics& g) {
    auto drawFrame = [&g, this](HWND edit, const RECT& base) {
        if (edit == nullptr || !IsWindowVisible(edit)) {
            return;
        }
        const bool enabled = IsWindowEnabled(edit) != FALSE;
        const bool focused = GetFocus() == edit;
        const RECT frame = Px(base);
        const float radius = Sf(6.0f);

        const Gdiplus::Color background = enabled ? kColorCard : kColorFieldBgDisabled;
        Gdiplus::Color border = enabled ? kColorFieldBorder : kColorFieldBorderDisabled;
        if (enabled && focused) {
            border = kColorAccent;
        }
        if (enabled && focused) {
            RECT halo{frame.left - S(2), frame.top - S(2), frame.right + S(1), frame.bottom + S(1)};
            StrokeRoundRect(g, halo, Sf(8.0f), Gdiplus::Color(46, 37, 99, 235), Sf(1.5f));
        }
        FillRoundRect(g, frame, radius, background);
        RECT borderRect{frame.left, frame.top, frame.right - 1, frame.bottom - 1};
        StrokeRoundRect(g, borderRect, radius, border, focused && enabled ? Sf(1.6f) : 1.0f);
    };

    drawFrame(editX_, m_.fX);
    drawFrame(editY_, m_.fY);
    drawFrame(editKey_, m_.fKey);
    drawFrame(editText_, m_.fText);
    drawFrame(editDuration_, m_.fDuration);
    drawFrame(editWait_, m_.fWait);
    drawFrame(editLoopCount_, m_.fLoopCount);
    drawFrame(editLoopInterval_, m_.fLoopInterval);
    drawFrame(editStartDelay_, m_.fStartDelay);
}

void App::PaintPreview(Gdiplus::Graphics& g) {
    const RECT box = Px(m_.previewBox);
    FillRoundRect(g, box, Sf(8.0f), kColorPreviewBg);
    RECT borderRect{box.left, box.top, box.right - 1, box.bottom - 1};
    StrokeRoundRect(g, borderRect, Sf(8.0f), kColorPreviewBorder, 1.0f);

    DrawGpText(g, Tr(L"执行预览"), *fSmallBold_, Px(m_.previewTitle), kColorSecondary);

    const bool active = selectedIndex_ >= 0 && selectedIndex_ < static_cast<int>(doc_.steps.size());
    std::wstring preview;
    if (active) {
        preview = FormatStepPreview(doc_.steps[static_cast<size_t>(selectedIndex_)]);
    } else {
        preview = Tr(L"添加步骤后，这里会显示该步骤的执行说明。");
    }
    DrawGpText(g, preview, *fPreview_, Px(m_.previewText), kColorTextSoft, Gdiplus::StringAlignmentNear,
               Gdiplus::StringAlignmentNear, true, 2);
}

void App::PaintEmptyList(HWND list) {
    RECT rc{};
    GetClientRect(list, &rc);
    const HWND header = ListView_GetHeader(list);
    int headerHeight = 0;
    if (header != nullptr) {
        RECT hr{};
        GetWindowRect(header, &hr);
        headerHeight = hr.bottom - hr.top;
    }
    const int contentTop = std::min(static_cast<int>(rc.bottom), headerHeight);

    HDC dc = GetDC(list);
    if (dc == nullptr) {
        return;
    }

    // Repaint the unused area below the last row; this also hides the column
    // divider guides that the themed list control leaves in its empty space.
    const int itemCount = ListView_GetItemCount(list);
    int emptyTop = contentTop;
    if (itemCount > 0) {
        RECT last{};
        if (ListView_GetItemRect(list, itemCount - 1, &last, LVIR_BOUNDS)) {
            emptyTop = std::min(static_cast<int>(rc.bottom), static_cast<int>(last.bottom));
        }
    }
    if (rc.bottom > emptyTop) {
        RECT fillRect{rc.left, emptyTop, rc.right, rc.bottom};
        FillRect(dc, &fillRect, brushWhite_ != nullptr ? brushWhite_ : static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
    }
    if (itemCount > 0 || rc.bottom <= contentTop) {
        ReleaseDC(list, dc);
        return;
    }

    rc.top = contentTop;
    const int centerY = rc.top + (rc.bottom - rc.top) / 2;
    const int oldBkMode = SetBkMode(dc, TRANSPARENT);

    HFONT oldFont = static_cast<HFONT>(SelectObject(dc, gdiBold_));
    SetTextColor(dc, RGB(0x64, 0x74, 0x8B));
    RECT line1{rc.left + S(16), centerY - S(40), rc.right - S(16), centerY - S(16)};
    DrawTextW(dc, Tr(L"还没有步骤"), -1, &line1, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(dc, gdiBody_);
    SetTextColor(dc, RGB(0x8A, 0x98, 0xAD));
    RECT line2{rc.left + S(16), centerY - S(12), rc.right - S(16), centerY + S(10)};
    DrawTextW(dc, Tr(L"点击下方「添加步骤」创建第一步"), -1, &line2, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(dc, RGB(0xA0, 0xAE, 0xC0));
    RECT line3{rc.left + S(16), centerY + S(14), rc.right - S(16), centerY + S(36)};
    DrawTextW(dc, Tr(L"支持点击、移动、按键、文本与延时，可按顺序循环执行"), -1, &line3,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SelectObject(dc, oldFont);
    SetBkMode(dc, oldBkMode);
    ReleaseDC(list, dc);
}

LRESULT App::OnHeaderCustomDraw(NMCUSTOMDRAW* cd) {
    if (cd == nullptr) {
        return CDRF_DODEFAULT;
    }
    switch (cd->dwDrawStage) {
        case CDDS_PREPAINT:
            return CDRF_NOTIFYITEMDRAW;
        case CDDS_ITEMPREPAINT: {
            HDC dc = cd->hdc;
            RECT rc = cd->rc;
            HBRUSH background = CreateSolidBrush(RGB(0xF8, 0xFA, 0xFC));
            FillRect(dc, &rc, background);
            DeleteObject(background);
            RECT line{rc.left, rc.bottom - 1, rc.right, rc.bottom};
            HBRUSH lineBrush = CreateSolidBrush(RGB(0xE6, 0xEC, 0xF4));
            FillRect(dc, &line, lineBrush);
            DeleteObject(lineBrush);

            wchar_t text[64]{};
            HDITEMW headerItem{};
            headerItem.mask = HDI_TEXT;
            headerItem.pszText = text;
            headerItem.cchTextMax = 63;
            SendMessageW(cd->hdr.hwndFrom, HDM_GETITEMW, static_cast<WPARAM>(cd->dwItemSpec),
                         reinterpret_cast<LPARAM>(&headerItem));
            HFONT oldFont = static_cast<HFONT>(SelectObject(dc, gdiHeader_));
            const int oldMode = SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(0x64, 0x74, 0x8B));
            RECT textRect = rc;
            textRect.left += S(10);
            textRect.right -= S(6);
            DrawTextW(dc, text, -1, &textRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            SetBkMode(dc, oldMode);
            SelectObject(dc, oldFont);
            return CDRF_SKIPDEFAULT;
        }
        default:
            return CDRF_DODEFAULT;
    }
}

LRESULT App::OnListCustomDraw(NMLVCUSTOMDRAW* cd) {
    if (cd == nullptr) {
        return CDRF_DODEFAULT;
    }
    switch (cd->nmcd.dwDrawStage) {
        case CDDS_PREPAINT:
            return CDRF_NOTIFYITEMDRAW;
        case CDDS_ITEMPREPAINT: {
            const int index = static_cast<int>(cd->nmcd.dwItemSpec);
            if (index < 0 || index >= static_cast<int>(doc_.steps.size())) {
                return CDRF_DODEFAULT;
            }
            HDC dc = cd->nmcd.hdc;
            RECT row = cd->nmcd.rc;
            const bool selected = (ListView_GetItemState(list_, index, LVIS_SELECTED) & LVIS_SELECTED) != 0;
            const bool enabled = doc_.steps[static_cast<size_t>(index)].enabled;
            const bool focused = GetFocus() == list_;

            const COLORREF rowBg = selected ? RGB(0xE8, 0xF1, 0xFF)
                                            : (index % 2 == 0 ? RGB(0xFF, 0xFF, 0xFF) : RGB(0xFA, 0xFC, 0xFF));
            HBRUSH bgBrush = CreateSolidBrush(rowBg);
            FillRect(dc, &row, bgBrush);
            DeleteObject(bgBrush);

            if (selected) {
                RECT bar{row.left, row.top + S(5), row.left + std::max(2, S(3)), row.bottom - S(5)};
                HBRUSH barBrush = CreateSolidBrush(focused ? RGB(0x25, 0x63, 0xEB) : RGB(0x93, 0xC5, 0xFD));
                FillRect(dc, &bar, barBrush);
                DeleteObject(barBrush);
            }

            const int columnCount = 5;
            for (int col = 0; col < columnCount; ++col) {
                RECT cell{};
                if (col == 0) {
                    cell = row;
                    cell.right = cell.left + ListView_GetColumnWidth(list_, 0);
                } else {
                    if (!ListView_GetSubItemRect(list_, index, col, LVIR_BOUNDS, &cell)) {
                        continue;
                    }
                }
                wchar_t text[512]{};
                ListView_GetItemText(list_, index, col, text, 511);
                if (text[0] == L'\0') {
                    continue;
                }

                COLORREF color = enabled ? RGB(0x33, 0x41, 0x55) : RGB(0x9A, 0xA7, 0xB8);
                if (selected) {
                    color = enabled ? RGB(0x1E, 0x3A, 0x8A) : RGB(0x64, 0x74, 0x8B);
                }
                HFONT font = gdiBody_;
                if (col == 0) {
                    color = selected ? RGB(0x3B, 0x5B, 0xDB) : RGB(0x94, 0xA3, 0xB8);
                } else if (col == 1) {
                    font = gdiBold_;
                    color = enabled ? (selected ? RGB(0x1E, 0x3A, 0x8A) : RGB(0x0F, 0x17, 0x2A)) : RGB(0x94, 0xA3, 0xB8);
                } else if (col == 3) {
                    color = enabled ? (selected ? RGB(0x33, 0x41, 0x55) : RGB(0x64, 0x74, 0x8B)) : RGB(0x9A, 0xA7, 0xB8);
                } else if (col == 4) {
                    color = enabled ? (selected ? RGB(0x04, 0x78, 0x57) : RGB(0x05, 0x96, 0x69)) : RGB(0x94, 0xA3, 0xB8);
                    const int dotRadius = std::max(2, S(3));
                    const int cx = cell.left + S(10) + dotRadius;
                    const int cy = (cell.top + cell.bottom) / 2;
                    HBRUSH dotBrush = CreateSolidBrush(color);
                    HPEN dotPen = CreatePen(PS_SOLID, 1, color);
                    HGDIOBJ oldPen = SelectObject(dc, dotPen);
                    HGDIOBJ oldBrush = SelectObject(dc, dotBrush);
                    Ellipse(dc, cx - dotRadius, cy - dotRadius, cx + dotRadius, cy + dotRadius);
                    SelectObject(dc, oldPen);
                    SelectObject(dc, oldBrush);
                    DeleteObject(dotPen);
                    DeleteObject(dotBrush);
                }

                HFONT oldFont = static_cast<HFONT>(SelectObject(dc, font));
                const int oldMode = SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, color);
                RECT textRect = cell;
                if (col == 4) {
                    textRect.left = cell.left + S(10) + std::max(2, S(3)) * 2 + S(5);
                } else {
                    textRect.left += S(10);
                }
                textRect.right -= S(8);
                DrawTextW(dc, text, -1, &textRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                SetBkMode(dc, oldMode);
                SelectObject(dc, oldFont);
            }
            return CDRF_SKIPDEFAULT;
        }
        default:
            return CDRF_DODEFAULT;
    }
}

// ===========================================================================
// Message handling
// ===========================================================================
LRESULT CALLBACK App::ListSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR subclassId,
                                       DWORD_PTR refData) {
    (void)subclassId;
    App* self = reinterpret_cast<App*>(refData);
    if (self != nullptr) {
        if (msg == WM_NOTIFY) {
            auto* header = reinterpret_cast<NMHDR*>(lParam);
            if (header != nullptr && header->code == NM_CUSTOMDRAW) {
                const HWND listHeader = ListView_GetHeader(hwnd);
                if (header->hwndFrom == listHeader) {
                    return self->OnHeaderCustomDraw(reinterpret_cast<NMCUSTOMDRAW*>(lParam));
                }
            }
        } else if (msg == WM_PAINT) {
            const LRESULT result = DefSubclassProc(hwnd, msg, wParam, lParam);
            self->PaintEmptyList(hwnd);
            return result;
        } else if (msg == WM_NCDESTROY) {
            RemoveWindowSubclass(hwnd, ListSubclassProc, 1);
        }
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

LRESULT App::OnCommand(WPARAM wParam, LPARAM lParam) {
    const int id = LOWORD(wParam);
    const int code = HIWORD(wParam);
    const HWND control = reinterpret_cast<HWND>(lParam);

    if (code == EN_CHANGE) {
        if (suppressEditor_ || suppressInspector_) {
            return 0;
        }
        if (IsInspectorControl(control)) {
            OnInspectorEditChanged(control);
        } else if (id == ID_EDIT_LOOP_COUNT || id == ID_EDIT_LOOP_INTERVAL || id == ID_EDIT_START_DELAY) {
            OnSettingsChanged();
        } else if (IsEditControl(control)) {
            OnEditorChanged();
        }
        return 0;
    }

    if (code == EN_SETFOCUS) {
        if (IsInspectorControl(control)) {
            if (picking_) {
                CancelTransientState();
                UpdateIdleStatus(false);
            }
            RECT insp = Px(m_.inspectorCard);
            InvalidateRect(hwnd_, &insp, FALSE);
            return 0;
        }
        if (!IsEditControl(control)) {
            return 0;
        }
        if (picking_) {
            CancelTransientState();
            UpdateIdleStatus(false);
        }
        switch (id) {
            case ID_EDIT_X:
            case ID_EDIT_Y:
            case ID_EDIT_DURATION:
            case ID_EDIT_WAIT:
            case ID_EDIT_LOOP_COUNT:
            case ID_EDIT_LOOP_INTERVAL:
            case ID_EDIT_START_DELAY:
                SendMessageW(control, EM_SETSEL, 0, -1);
                break;
            default:
                break;
        }
        RECT right = Px(m_.rightCard);
        RECT bottom = Px(m_.bottomCard);
        InvalidateRect(hwnd_, &right, FALSE);
        InvalidateRect(hwnd_, &bottom, FALSE);
        return 0;
    }

    if (code == EN_KILLFOCUS) {
        if (IsInspectorControl(control)) {
            if (!suppressInspector_ && !running_ && !stopping_) {
                const InspectorField* field = FindInspectorFieldByControl(control);
                if (field != nullptr && field->kind == InspKind::Edit) {
                    ApplyInspectorField(field->field, true);
                }
            }
            RECT insp = Px(m_.inspectorCard);
            InvalidateRect(hwnd_, &insp, FALSE);
            return 0;
        }
        if (!IsEditControl(control)) {
            return 0;
        }
        bool stepEdit = false;
        switch (id) {
            case ID_EDIT_X:
                NormalizeField(control, -kMaxCoordAbs, kMaxCoordAbs);
                stepEdit = true;
                break;
            case ID_EDIT_Y:
                NormalizeField(control, -kMaxCoordAbs, kMaxCoordAbs);
                stepEdit = true;
                break;
            case ID_EDIT_DURATION:
                NormalizeField(control, 0, kMaxWaitMs);
                stepEdit = true;
                break;
            case ID_EDIT_WAIT:
                NormalizeField(control, 0, kMaxWaitMs);
                stepEdit = true;
                break;
            case ID_EDIT_LOOP_COUNT:
                NormalizeField(control, 0, kMaxRounds);
                break;
            case ID_EDIT_LOOP_INTERVAL:
                NormalizeField(control, 0, kMaxWaitMs);
                break;
            case ID_EDIT_START_DELAY:
                NormalizeField(control, 0, kMaxStartDelaySec);
                break;
            default:
                return 0;
        }
        if (!suppressEditor_ && !running_ && !stopping_) {
            if (stepEdit) {
                OnEditorChanged();
            } else {
                OnSettingsChanged();
            }
        }
        RECT right = Px(m_.rightCard);
        RECT bottom = Px(m_.bottomCard);
        InvalidateRect(hwnd_, &right, FALSE);
        InvalidateRect(hwnd_, &bottom, FALSE);
        return 0;
    }

    if (code == BN_CLICKED) {
        switch (id) {
            case ID_BTN_ADD:
                OnAddStep();
                break;
            case ID_BTN_COPY:
                OnCopyStep();
                break;
            case ID_BTN_DELETE:
                OnDeleteStep();
                break;
            case ID_BTN_UP:
                OnMoveStep(-1);
                break;
            case ID_BTN_DOWN:
                OnMoveStep(1);
                break;
            case ID_BTN_TYPE:
                OnTypeButton();
                break;
            case ID_BTN_PICK:
                OnPickButton();
                break;
            case ID_BTN_RUN:
                OnRunButton();
                break;
            case ID_CHK_ENABLED:
                OnEnabledToggled();
                break;
            case ID_CHK_MINIMIZE:
                OnMinimizeToggled();
                break;
            case ID_INSP_CHOICE_BASE:
            case ID_INSP_CHOICE_BASE + 1:
                OnInspectorChoiceClicked(control);
                break;
            case ID_INSP_CHECK:
                OnInspectorCheckToggled();
                break;
            case ID_INSP_PICK:
                OnInspectorPickClicked();
                break;
            default:
                break;
        }
        return 0;
    }

    return 0;
}

LRESULT App::OnNotify(LPARAM lParam) {
    auto* header = reinterpret_cast<NMHDR*>(lParam);
    if (header == nullptr) {
        return 0;
    }
    if (header->idFrom == ID_LIST) {
        if (header->code == LVN_ITEMCHANGED) {
            OnListSelectionChanged();
            return 0;
        }
        if (header->code == NM_CUSTOMDRAW) {
            return OnListCustomDraw(reinterpret_cast<NMLVCUSTOMDRAW*>(lParam));
        }
    }
    return 0;
}

LRESULT App::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;

        case WM_SIZE:
            if (wParam != SIZE_MINIMIZED) {
                UpdateLayoutMetrics();
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;

        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
            RECT rc{0, 0, S(kMinWidth), S(kMinHeight)};
            AdjustWindowRectExForDpi(&rc, static_cast<DWORD>(GetWindowLongW(hwnd_, GWL_STYLE)), FALSE,
                                     static_cast<DWORD>(GetWindowLongW(hwnd_, GWL_EXSTYLE)), static_cast<UINT>(dpi_));
            info->ptMinTrackSize.x = rc.right - rc.left;
            info->ptMinTrackSize.y = rc.bottom - rc.top;
            return 0;
        }

        case WM_DPICHANGED: {
            const int newDpi = static_cast<int>(HIWORD(wParam));
            if (newDpi > 0) {
                dpi_ = newDpi;
                if (resourcesReady_) {
                    CreateFonts();
                    ApplyFontsToControls();
                    RebuildRowImageList();
                }
                const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
                if (suggested != nullptr) {
                    SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                                 suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
                }
                UpdateLayoutMetrics();
                InvalidateRect(hwnd_, nullptr, TRUE);
            }
            return 0;
        }

        case WM_LBUTTONUP: {
            const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const POINT logical{MulDiv(pt.x, 96, dpi_), MulDiv(pt.y, 96, dpi_)};
            const int item = HitTestNav(logical);
            if (item >= 0) {
                OnNavClick(item);
                return 0;
            }
            break;
        }

        case WM_MOUSEMOVE: {
            if (running_ || stopping_) {
                break;
            }
            const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const POINT logical{MulDiv(pt.x, 96, dpi_), MulDiv(pt.y, 96, dpi_)};
            const int item = HitTestNav(logical);
            if (item != navHover_) {
                navHover_ = item;
                RECT bar = Px(m_.navBar);
                InvalidateRect(hwnd_, &bar, FALSE);
            }
            if (!navTracking_) {
                TRACKMOUSEEVENT tme{};
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = hwnd_;
                TrackMouseEvent(&tme);
                navTracking_ = true;
            }
            return 0;
        }

        case WM_MOUSELEAVE:
            navTracking_ = false;
            if (navHover_ != -1) {
                navHover_ = -1;
                RECT bar = Px(m_.navBar);
                InvalidateRect(hwnd_, &bar, FALSE);
            }
            return 0;

        case WM_PAINT:
            Paint();
            return 0;

        case WM_CTLCOLOREDIT: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            HWND control = reinterpret_cast<HWND>(lParam);
            if ((IsEditControl(control) || IsInspectorControl(control)) && brushWhite_ != nullptr) {
                SetTextColor(dc, RGB(0x1E, 0x29, 0x3B));
                SetBkColor(dc, RGB(255, 255, 255));
                return reinterpret_cast<LRESULT>(brushWhite_);
            }
            break;
        }

        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            HWND control = reinterpret_cast<HWND>(lParam);
            if (IsEditControl(control) && brushDisabled_ != nullptr) {
                SetTextColor(dc, RGB(0x94, 0xA3, 0xB8));
                SetBkColor(dc, RGB(0xF8, 0xFA, 0xFC));
                return reinterpret_cast<LRESULT>(brushDisabled_);
            }
            break;
        }

        case WM_KEYDOWN:
            if (wParam == VK_F1 && !running_ && !stopping_) {
                ShowHelpDialog();
                return 0;
            }
            break;

        case WM_COMMAND:
            return OnCommand(wParam, lParam);

        case WM_NOTIFY:
            return OnNotify(lParam);

        case WM_HOTKEY: {
            const int id = static_cast<int>(wParam);
            if (id == HOTKEY_F6) {
                if (running_) {
                    RequestStop();
                } else {
                    StartRun();
                }
            } else if (id == HOTKEY_F7) {
                OnHotkeyPick();
            } else if (id == HOTKEY_F8) {
                if (running_) {
                    RequestStop();
                }
            }
            return 0;
        }

        case WM_TIMER:
            switch (static_cast<UINT_PTR>(wParam)) {
                case kTimerPick:
                    OnPickTimer();
                    return 0;
                case kTimerTransient:
                    OnTransientTimer();
                    return 0;
                case kTimerSave:
                    KillTimer(hwnd_, kTimerSave);
                    SaveDocument(true);
                    return 0;
                case kTimerCountdown:
                    OnCountdownTimer();
                    return 0;
                default:
                    break;
            }
            break;

        case WM_APP_PROGRESS:
            OnProgressMessage(static_cast<int>(wParam), static_cast<int>(lParam));
            return 0;

        case WM_APP_BP_PROGRESS:
            OnBlueprintProgressMessage(static_cast<int>(wParam), static_cast<int>(lParam));
            return 0;

        case WM_APP_DONE:
            OnRunDone(static_cast<ExecResult>(static_cast<int>(wParam)));
            return 0;

        case WM_CLOSE:
            DestroyWindow(hwnd_);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd_, kTimerPick);
            KillTimer(hwnd_, kTimerTransient);
            KillTimer(hwnd_, kTimerSave);
            KillTimer(hwnd_, kTimerCountdown);
            UnregisterHotkeys();
            if (stopEvent_ != nullptr) {
                SetEvent(stopEvent_);
            }
            if (worker_.joinable()) {
                worker_.join();
            }
            if (stopEvent_ != nullptr) {
                CloseHandle(stopEvent_);
                stopEvent_ = nullptr;
            }
            running_ = false;
            stopping_ = false;
            SaveDocument(false);
            PostQuitMessage(0);
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

LRESULT CALLBACK App::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    App* self = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<App*>(create->lpCreateParams);
        if (self != nullptr) {
            self->hwnd_ = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (self == nullptr) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        const LRESULT result = DefWindowProcW(hwnd, msg, wParam, lParam);
        self->DestroyResources();
        return result;
    }
    return self->HandleMessage(msg, wParam, lParam);
}

}  // namespace clickflow
