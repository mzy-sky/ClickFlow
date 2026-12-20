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
#include "config.h"
#include "ui_controls.h"

namespace clickflow {

class App {
public:
    App();
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    bool Create(HINSTANCE instance, int showCmd);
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

    // All rectangles are stored in logical 96-DPI pixels and converted with Px().
    struct LayoutMetrics {
        RECT header;
        RECT leftCard, rightCard, bottomCard;
        // Left card
        RECT leftTitle, leftCount, list;
        RECT btnAdd, btnCopy, btnDelete, btnUp, btnDown;
        // Right card
        RECT rightTitle, editorHint, typeLabel, btnType;
        RECT lblParam, lblX, lblY, fX, fY, btnPick;
        RECT fKey, fText, fDuration, fWait;
        RECT hint1, hint2, lblWait, chkEnabled;
        RECT previewBox, previewTitle, previewText;
        // Bottom card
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

    RECT Px(const RECT& base) const;
    int S(int value) const;
    float Sf(float value) const;

    // ------------------------------------------------------------------
    // Persistence & editor
    // ------------------------------------------------------------------
    void LoadConfig();
    void ApplyLoadedConfigToUi();
    void CollectConfig(AppConfig& cfg) const;
    void SaveConfig(bool showError);
    void ScheduleSave();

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
    // Painting
    // ------------------------------------------------------------------
    void Paint();
    void PaintHeader(Gdiplus::Graphics& g, int width);
    void PaintCards(Gdiplus::Graphics& g);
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

    // Hotkeys
    bool hkF6_ = false;
    bool hkF7_ = false;
    bool hkF8_ = false;
    std::wstring hotkeyHint_;

    LayoutMetrics m_{};

    // Config & editor state
    AppConfig config_;
    std::wstring configPath_;
    std::wstring configWarning_;
    int selectedIndex_ = -1;
    bool suppressEditor_ = false;
    bool updatingList_ = false;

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
