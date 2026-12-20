#pragma once

#include <windows.h>

namespace clickflow::ui {

enum class ButtonKind {
    Primary,
    Danger,
    Secondary,
};

enum class ButtonIcon {
    None,
    Play,
    Stop,
    ChevronDown,
    Plus,
    ArrowUp,
    ArrowDown,
};

// Custom messages live in the WM_APP range so they can safely cross process
// boundaries (used by the automated UI tests).
constexpr UINT CFM_SET_CHECK = WM_APP + 0x41; // wParam = 0/1
constexpr UINT CFM_GET_CHECK = WM_APP + 0x42; // returns 0/1
constexpr UINT CFM_CLICK = WM_APP + 0x43;     // CfButton: act as a click
constexpr UINT CFM_SET_FONT = WM_APP + 0x44;  // wParam = HFONT
constexpr UINT CFM_SET_KIND = WM_APP + 0x45;  // wParam = ButtonKind, lParam = ButtonIcon

bool RegisterControlClasses(HINSTANCE instance);

// Custom-drawn push button (rounded, hover/pressed/focus/disabled states).
HWND CreateButton(HWND parent, int id, const wchar_t* text, const RECT& rect, ButtonKind kind, ButtonIcon icon,
                  HFONT font);

// Custom-drawn checkbox with a text label.
HWND CreateCheck(HWND parent, int id, const wchar_t* text, const RECT& rect, bool checked, HFONT font);

void SetButtonKind(HWND button, ButtonKind kind, ButtonIcon icon);
void SetControlFont(HWND control, HFONT font);
void SetCheck(HWND check, bool checked);
bool GetCheck(HWND check);
void ClickButton(HWND button);

}  // namespace clickflow::ui
