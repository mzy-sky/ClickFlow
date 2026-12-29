#pragma once

#include <windows.h>

#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>

#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "automation.h"
#include "blueprint.h"
#include "cfas.h"
#include "config.h"
#include "script.h"
#include "ui_controls.h"

namespace clickflow {

enum ControlId : int {
    ID_LIST = 100,
    ID_EDIT_X,
    ID_EDIT_Y,
    ID_EDIT_KEY,
    ID_EDIT_TEXT,
    ID_EDIT_DURATION,
    ID_EDIT_WAIT,
    ID_EDIT_LOOP_COUNT,
    ID_EDIT_LOOP_INTERVAL,
    ID_EDIT_START_DELAY,
    ID_BTN_ADD,
    ID_BTN_COPY,
    ID_BTN_DELETE,
    ID_BTN_UP,
    ID_BTN_DOWN,
    ID_BTN_TYPE,
    ID_BTN_PICK,
    ID_BTN_RUN,
    ID_CHK_ENABLED,
    ID_CHK_MINIMIZE,
    ID_CANVAS,
    ID_INSP_EDIT_BASE, // +0..4
    ID_INSP_CHOICE_BASE = ID_INSP_EDIT_BASE + 5, // +0..1
    ID_INSP_CHECK = ID_INSP_CHOICE_BASE + 2,
    ID_INSP_PICK,
};

constexpr UINT WM_APP_PROGRESS = WM_APP + 1;
constexpr UINT WM_APP_DONE = WM_APP + 2;
constexpr UINT WM_APP_BP_PROGRESS = WM_APP + 3;

constexpr UINT_PTR kTimerPick = 1;
constexpr UINT_PTR kTimerTransient = 2;
constexpr UINT_PTR kTimerSave = 3;
constexpr UINT_PTR kTimerCountdown = 4;

inline std::wstring GetEditText(HWND edit) {
    if (edit == nullptr) {
        return {};
    }
    const int length = GetWindowTextLengthW(edit);
    if (length <= 0) {
        return {};
    }
    std::wstring text(static_cast<size_t>(length), L'\0');
    GetWindowTextW(edit, text.data(), length + 1);
    return text;
}

inline int GetEditIntClamped(HWND edit, int lo, int hi) {
    int value = 0;
    if (edit != nullptr) {
        const std::wstring text = GetEditText(edit);
        if (!TryParseInt(text, value)) {
            value = 0;
        }
    }
    return ClampInt(value, lo, hi);
}

class App {
public:
    App();
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    bool Create(HINSTANCE instance, int showCmd, const std::wstring& initialPath = std::wstring());
    int RunMessageLoop();

private:
    enum class StatusKind {
        Neutral,
        Idle,
        Running,
        Success,
        Warning,
        Error,
    };

    enum class NavItem : int {
        Create = 0,
        Open,
        Export,
        Prefs,
        Help,
        Count,
    };

    enum class NavCmd : UINT {
        None = 0,
        NewScript = 1,
        NewBlueprint,
        NewSample,
        OpenFile,
        ImportLegacy,
        ExportCfas,
        ExportLegacy,
        Preferences,
        HelpGuide,
        About,
    };

    enum class InspKind {
        Edit,
        Choice,
        Check,
        Pick,
    };

    enum class InspField {
        None,
        ActionType,
        ActionX,
        ActionY,
        ActionKey,
        ActionText,
        ActionDuration,
        ActionWait,
        CondKind,
        CondVar,
        CondOp,
        CondValue,
        CondTimeStart,
        CondTimeEnd,
        CondSignal,
        CondKey,
        CondX1,
        CondY1,
        CondX2,
        CondY2,
        DetKind,
        DetX,
        DetY,
        DetColor,
        DetTol,
        DetText,
        SigName,
        SigPayload,
        SigTimeout,
        SigLatch,
        VarName,
        VarOp,
        VarValue,
    };

    struct InspectorField {
        InspField field = InspField::None;
        InspKind kind = InspKind::Edit;
        std::wstring label;
        RECT labelRect{};
        RECT controlRect{};
        HWND control = nullptr;
    };

    // All rectangles are stored in logical 96-DPI pixels and converted with Px().
    struct LayoutMetrics {
        // Top navigation bar + document header
        RECT navBar;
        RECT navBrand;
        RECT navItem[5];
        RECT docChip;
        RECT subHeader;
        RECT docTitle, docSubtitle, statusArea;
        // Linear script view
        RECT leftCard, rightCard, bottomCard;
        RECT leftTitle, leftCount, list;
        RECT btnAdd, btnCopy, btnDelete, btnUp, btnDown;
        RECT rightTitle, editorHint, typeLabel, btnType;
        RECT lblParam, lblX, lblY, fX, fY, btnPick;
        RECT fKey, fText, fDuration, fWait;
        RECT hint1, hint2, lblWait, chkEnabled;
        RECT previewBox, previewTitle, previewText;
        // Blueprint view
        RECT canvasCard, inspectorCard;
        RECT inspectorTitle, inspectorHint, inspectorType, inspectorDesc;
        RECT inspectorEmpty1, inspectorEmpty2, inspectorStats;
        // Bottom card (shared)
        RECT lblLoopCount, fLoopCount, lblInfinite;
        RECT lblLoopInterval, fLoopInterval;
        RECT lblStartDelay, fStartDelay;
        RECT chkMinimize, btnRun;
    };

    // ------------------------------------------------------------------
    // Setup & layout
    // ------------------------------------------------------------------
    HWND CreateEditControl(int id, bool digitsOnly, int limit);
    void CreateChildControls();
    void CreateFonts();
    void DestroyFonts();
    void ApplyFontsToControls();
    void RebuildRowImageList();
    void UpdateLayoutMetrics();
    void UpdateListColumns();
    void UpdateEditorVisibility();
    void UpdateControlStates();
    bool IsEditControl(HWND hwnd) const;
    bool IsInspectorControl(HWND hwnd) const;
    bool IsBlueprintMode() const;

    RECT Px(const RECT& base) const;
    int S(int value) const;
    float Sf(float value) const;

    // ------------------------------------------------------------------
    // Navigation bar & document lifecycle
    // ------------------------------------------------------------------
    int HitTestNav(const POINT& logicalPt) const;
    void OnNavClick(int item);
    void ShowNavCreateMenu();
    void ShowNavOpenMenu();
    void ShowNavExportMenu();
    void OnNavCommand(NavCmd cmd);
    void OnNewDocument(ScriptKind kind, bool sample);
    void OnOpenDocumentDialog();
    void OnExportDocumentDialog(bool legacyIni);
    bool OpenDocumentFromPath(const std::wstring& path, bool legacyOnly);
    void LoadStartupDocument();
    void ApplyDocumentToUi();
    void CollectDocument();
    void SaveDocument(bool showError);
    void ScheduleSave();
    void ResetCanvasViewState();
    std::wstring DocumentDisplayName() const;
    std::wstring DocumentSubtitle() const;
    std::wstring WindowTitleText() const;
    void ShowPreferencesDialog();
    void ShowHelpDialog();
    void ShowAboutDialog();
    void ApplyLanguage();

    // ------------------------------------------------------------------
    // Persistence & linear editor
    // ------------------------------------------------------------------
    void LoadEditorFromStep();
    void OnEditorChanged();
    void OnSettingsChanged();
    void NormalizeField(HWND edit, int lo, int hi);
    void OnTypeButton();
    void OnTypePicked(StepType type);
    void RefreshListRow(int index);
    void RebuildList();
    void OnListSelectionChanged();
    std::wstring CountLabelText() const;

    // ------------------------------------------------------------------
    // Step actions
    // ------------------------------------------------------------------
    void OnAddStep();
    void OnCopyStep();
    void OnDeleteStep();
    void OnMoveStep(int delta);
    void FinishStructuralChange();
    void OnEnabledToggled();
    void OnMinimizeToggled();

    // ------------------------------------------------------------------
    // Run control
    // ------------------------------------------------------------------
    void OnRunButton();
    void StartRun();
    void RequestStop();
    void OnProgressMessage(int round, int packed);
    void OnBlueprintProgressMessage(int round, int nodeId);
    void OnRunDone(ExecResult result);
    void OnCountdownTimer();

    // ------------------------------------------------------------------
    // Coordinate picking & status line
    // ------------------------------------------------------------------
    void OnPickButton();
    void StartPickCountdown();
    void CaptureCursorToSelectedStep();
    void OnHotkeyPick();
    void OnPickTimer();
    void CancelTransientState();
    void UpdateIdleStatus(bool cancelTransient);
    void SetStatus(const std::wstring& text, StatusKind kind);
    void SetTransientStatus(const std::wstring& text, StatusKind kind, UINT ms);
    void OnTransientTimer();

    void RegisterHotkeys();
    void UnregisterHotkeys();

    // ------------------------------------------------------------------
    // Blueprint canvas & inspector (app_blueprint.cpp)
    // ------------------------------------------------------------------
    void CreateBlueprintControls();
    void LayoutBlueprintView();
    void RebuildInspector();
    void LayoutInspectorFields();
    void ApplyInspectorField(InspField field, bool rebuildInspector);
    void OnInspectorEditChanged(HWND edit);
    void OnInspectorChoiceClicked(HWND button);
    void OnInspectorCheckToggled();
    void OnInspectorPickClicked();
    BlueprintNode* SelectedNode();
    const BlueprintNode* SelectedNode() const;
    std::wstring InspectorChoiceText(const BlueprintNode& node, InspField field) const;
    std::vector<int> InspectorChoiceOptions(InspField field) const;
    std::wstring InspectorChoiceOptionLabel(InspField field, int value) const;
    std::wstring InspectorFieldText(const BlueprintNode& node, InspField field) const;
    const InspectorField* FindInspectorField(InspField field) const;
    const InspectorField* FindInspectorFieldByControl(HWND control) const;
    void OnBlueprintEdited(bool rebuildInspector);

    static LRESULT CALLBACK CanvasWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT OnCanvasMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    void PaintCanvas(HWND hwnd, HDC hdc);
    void CanvasToLogical(POINT pt, float& lx, float& ly) const;
    void LogicalToCanvas(float lx, float ly, float& px, float& py) const;
    int HitTestNodeAt(float lx, float ly) const;
    int HitTestLinkAt(float lx, float ly) const;
    bool HitTestPinAt(float lx, float ly, int& nodeId, bool& isOutput, int& port) const;
    int HitTestCanvasToolbar(POINT pt) const;
    void OnCanvasLButtonDown(POINT pt);
    void OnCanvasLButtonUp(POINT pt);
    void OnCanvasLButtonDblClk(POINT pt);
    void OnCanvasRButtonUp(POINT pt);
    void OnCanvasMouseMove(POINT pt, WPARAM keys);
    void OnCanvasMouseLeave();
    void OnCanvasMouseWheel(POINT pt, int delta);
    void OnCanvasKeyDown(WPARAM vk);
    void OnCanvasSetCursor(POINT pt);
    void ShowCanvasAddMenu(POINT screenPt, float logicalX, float logicalY);
    void AddNodeAt(NodeType type, float logicalX, float logicalY);
    void DeleteSelectedBlueprintItem();
    void FitCanvasView();
    void ResetCanvasZoom();
    void PickCursorForSelectedNode();
    RECT CanvasToolbarButtonRect(int index) const; // physical px, index 0 = add, 1 = fit

    // ------------------------------------------------------------------
    // Painting
    // ------------------------------------------------------------------
    void Paint();
    void PaintNavBar(Gdiplus::Graphics& g, int width);
    void PaintHeader(Gdiplus::Graphics& g, int width);
    void PaintCards(Gdiplus::Graphics& g);
    void PaintBlueprintCards(Gdiplus::Graphics& g);
    void PaintInspector(Gdiplus::Graphics& g);
    void PaintFieldFrames(Gdiplus::Graphics& g);
    void PaintPreview(Gdiplus::Graphics& g);
    void PaintEmptyList(HWND list);
    LRESULT OnListCustomDraw(NMLVCUSTOMDRAW* cd);
    LRESULT OnHeaderCustomDraw(NMCUSTOMDRAW* cd);

    // ------------------------------------------------------------------
    // Window plumbing
    // ------------------------------------------------------------------
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK ListSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR subclassId,
                                             DWORD_PTR refData);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT OnCommand(WPARAM wParam, LPARAM lParam);
    LRESULT OnNotify(LPARAM lParam);
    void DestroyResources();

    // ------------------------------------------------------------------
    // State
    // ------------------------------------------------------------------
    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    int dpi_ = 96;
    bool resourcesReady_ = false;

    // GDI resources (fonts for native controls, brushes for edit backgrounds)
    HFONT gdiBody_ = nullptr;
    HFONT gdiBold_ = nullptr;
    HFONT gdiHeader_ = nullptr;
    HFONT gdiRun_ = nullptr;
    HBRUSH brushWhite_ = nullptr;
    HBRUSH brushDisabled_ = nullptr;
    std::wstring fontFace_;

    // GDI+ resources
    std::unique_ptr<Gdiplus::FontFamily> fontFamily_;
    std::unique_ptr<Gdiplus::Font> fTitle_;
    std::unique_ptr<Gdiplus::Font> fSubtitle_;
    std::unique_ptr<Gdiplus::Font> fCardTitle_;
    std::unique_ptr<Gdiplus::Font> fBody_;
    std::unique_ptr<Gdiplus::Font> fBold_;
    std::unique_ptr<Gdiplus::Font> fSmall_;
    std::unique_ptr<Gdiplus::Font> fSmallBold_;
    std::unique_ptr<Gdiplus::Font> fPreview_;
    std::unique_ptr<Gdiplus::Font> fNav_;
    std::unique_ptr<Gdiplus::Font> fNavBold_;
    std::unique_ptr<Gdiplus::Font> fDocTitle_;
    std::unique_ptr<Gdiplus::Font> fNodeTitle_;
    std::unique_ptr<Gdiplus::Font> fNodeBody_;
    std::unique_ptr<Gdiplus::Font> fNodeSmall_;

    // Child windows
    HWND list_ = nullptr;
    HWND editX_ = nullptr;
    HWND editY_ = nullptr;
    HWND editKey_ = nullptr;
    HWND editText_ = nullptr;
    HWND editDuration_ = nullptr;
    HWND editWait_ = nullptr;
    HWND editLoopCount_ = nullptr;
    HWND editLoopInterval_ = nullptr;
    HWND editStartDelay_ = nullptr;
    HWND btnAdd_ = nullptr;
    HWND btnCopy_ = nullptr;
    HWND btnDelete_ = nullptr;
    HWND btnUp_ = nullptr;
    HWND btnDown_ = nullptr;
    HWND btnType_ = nullptr;
    HWND btnPick_ = nullptr;
    HWND btnRun_ = nullptr;
    HWND chkEnabled_ = nullptr;
    HWND chkMinimize_ = nullptr;
    HIMAGELIST rowImageList_ = nullptr;
    HWND canvas_ = nullptr;
    HWND inspEdits_[5]{};
    HWND inspChoices_[2]{};
    HWND inspCheck_ = nullptr;
    HWND inspPick_ = nullptr;

    // Hotkeys
    bool hkF6_ = false;
    bool hkF7_ = false;
    bool hkF8_ = false;
    std::wstring hotkeyHint_;

    LayoutMetrics m_{};

    // Document & editor state
    ScriptDocument doc_;
    AppPreferences prefs_;
    std::wstring defaultDocPath_;
    std::wstring docPath_;
    std::wstring startupPath_;
    std::wstring configWarning_;
    int selectedIndex_ = -1;
    bool suppressEditor_ = false;
    bool updatingList_ = false;
    bool suppressInspector_ = false;

    // Navigation hover state
    int navHover_ = -1;
    bool navTracking_ = false;

    // Blueprint view state
    int selectedNodeId_ = -1;
    int selectedLink_ = -1;
    float canvasZoom_ = 1.0f;
    float canvasPanX_ = 0.0f;
    float canvasPanY_ = 0.0f;
    bool canvasPanning_ = false;
    POINT canvasPanStart_{};
    float canvasPanStartX_ = 0.0f;
    float canvasPanStartY_ = 0.0f;
    bool canvasDraggingNode_ = false;
    int canvasDragNodeId_ = -1;
    float canvasDragOffsetX_ = 0.0f;
    float canvasDragOffsetY_ = 0.0f;
    bool canvasNodeMoved_ = false;
    bool canvasLinking_ = false;
    int canvasLinkFromId_ = -1;
    int canvasLinkFromPort_ = 0;
    int canvasLinkToId_ = -1;
    POINT canvasMouse_{};
    int canvasHoverPinNode_ = -1;
    bool canvasHoverPinIsOutput_ = false;
    int canvasHoverPinPort_ = 0;
    int canvasHoverToolbar_ = 0;
    bool canvasTrackMouse_ = false;
    int runningNodeId_ = -1;
    std::vector<InspectorField> inspectorFields_;
    BlueprintGraph activeGraph_;

    // Picking state
    bool picking_ = false;
    int pickRemaining_ = 0;

    // Status line
    StatusKind statusKind_ = StatusKind::Neutral;
    std::wstring statusText_;
    bool transientActive_ = false;

    // Run state
    std::thread worker_;
    HANDLE stopEvent_ = nullptr;
    bool running_ = false;
    bool stopping_ = false;
    bool minimizedByRun_ = false;
    bool countdownActive_ = false;
    ULONGLONG countdownStart_ = 0;
    int countdownTotalMs_ = 0;
    LoopSettings activeSettings_{};
    std::vector<StepSnapshot> snapshot_;
    std::wstring runError_;
};

}  // namespace clickflow
