#include "ui_controls.h"

#include <objidl.h>
#include <gdiplus.h>
#include <windowsx.h>

#include <algorithm>
#include <cstring>
#include <new>
#include <string>

namespace clickflow::ui {

namespace {

constexpr wchar_t kButtonClass[] = L"ClickFlow.Button";
constexpr wchar_t kCheckClass[] = L"ClickFlow.Check";

struct ButtonState {
    ButtonKind kind = ButtonKind::Secondary;
    ButtonIcon icon = ButtonIcon::None;
    std::wstring text;
    HFONT font = nullptr;
    bool hover = false;
    bool pressed = false;
    bool tracking = false;
};

struct CheckState {
    std::wstring text;
    HFONT font = nullptr;
    bool checked = false;
    bool hover = false;
    bool pressed = false;
    bool tracking = false;
};

Gdiplus::Color Rgb(BYTE r, BYTE g, BYTE b, BYTE a = 255) {
    return Gdiplus::Color(a, r, g, b);
}

COLORREF ToColorRef(const Gdiplus::Color& color) {
    return RGB(color.GetR(), color.GetG(), color.GetB());
}

void AddRoundedRect(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float radius) {
    if (w <= 0.0f || h <= 0.0f) {
        return;
    }
    float r = radius;
    const float maxRadius = std::min(w, h) / 2.0f;
    if (r > maxRadius) {
        r = maxRadius;
    }
    if (r < 0.0f) {
        r = 0.0f;
    }
    if (r <= 0.01f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    const float d = r * 2.0f;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

void FillRounded(Gdiplus::Graphics& g, float x, float y, float w, float h, float radius,
                 const Gdiplus::Color& color) {
    Gdiplus::GraphicsPath path;
    AddRoundedRect(path, x, y, w, h, radius);
    Gdiplus::SolidBrush brush(color);
    g.FillPath(&brush, &path);
}

void NotifyParent(HWND hwnd) {
    SendMessageW(GetParent(hwnd), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(hwnd), BN_CLICKED),
                 reinterpret_cast<LPARAM>(hwnd));
}

void PaintButton(HWND hwnd, ButtonState& state) {
    PAINTSTRUCT ps{};
    HDC hdc = BeginPaint(hwnd, &ps);
    if (hdc == nullptr) {
        return;
    }

    RECT rc{};
    GetClientRect(hwnd, &rc);
    const float w = static_cast<float>(rc.right - rc.left);
    const float h = static_cast<float>(rc.bottom - rc.top);
    const bool enabled = IsWindowEnabled(hwnd) != FALSE;
    const bool focused = GetFocus() == hwnd;

    Gdiplus::Color background;
    Gdiplus::Color border;
    Gdiplus::Color foreground;
    bool outlined = false;

    if (state.kind == ButtonKind::Primary) {
        if (!enabled) {
            background = Rgb(0xA9, 0xC4, 0xF8);
        } else if (state.pressed) {
            background = Rgb(0x1E, 0x40, 0xAF);
        } else if (state.hover) {
            background = Rgb(0x1D, 0x4E, 0xD8);
        } else {
            background = Rgb(0x25, 0x63, 0xEB);
        }
        border = background;
        foreground = Rgb(0xFF, 0xFF, 0xFF);
    } else if (state.kind == ButtonKind::Danger) {
        if (!enabled) {
            background = Rgb(0xF0, 0xB4, 0xB4);
        } else if (state.pressed) {
            background = Rgb(0x99, 0x1B, 0x1B);
        } else if (state.hover) {
            background = Rgb(0xB9, 0x1C, 0x1C);
        } else {
            background = Rgb(0xDC, 0x26, 0x26);
        }
        border = background;
        foreground = Rgb(0xFF, 0xFF, 0xFF);
    } else {
        outlined = true;
        if (!enabled) {
            background = Rgb(0xF8, 0xFA, 0xFC);
        } else if (state.pressed) {
            background = Rgb(0xE8, 0xEE, 0xF7);
        } else if (state.hover) {
            background = Rgb(0xF1, 0xF5, 0xFA);
        } else {
            background = Rgb(0xFF, 0xFF, 0xFF);
        }
        if (!enabled) {
            border = Rgb(0xE5, 0xEA, 0xF1);
        } else if (focused) {
            border = Rgb(0x25, 0x63, 0xEB);
        } else if (state.hover) {
            border = Rgb(0x94, 0xA3, 0xB8);
        } else {
            border = Rgb(0xCB, 0xD5, 0xE1);
        }
        foreground = !enabled ? Rgb(0xA8, 0xB3, 0xC4) : Rgb(0x33, 0x41, 0x55);
    }

    HFONT font = state.font != nullptr ? state.font : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, font));

    SIZE textSize{};
    if (!state.text.empty()) {
        GetTextExtentPoint32W(hdc, state.text.c_str(), static_cast<int>(state.text.size()), &textSize);
    }

    const bool dropdown = (state.icon == ButtonIcon::ChevronDown);
    const float radius = std::min(9.0f, h * 0.3f);
    float startX = 0.0f;
    if (!dropdown) {
        const float iconWidth = (state.icon != ButtonIcon::None) ? 12.0f + 7.0f : 0.0f;
        startX = (w - (static_cast<float>(textSize.cx) + iconWidth)) / 2.0f;
    }

    {
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

        Gdiplus::SolidBrush cardBrush(Rgb(0xFF, 0xFF, 0xFF));
        g.FillRectangle(&cardBrush, 0.0f, 0.0f, w, h);

        Gdiplus::GraphicsPath shape;
        AddRoundedRect(shape, 1.0f, 1.0f, w - 2.0f, h - 2.0f, radius);
        Gdiplus::SolidBrush bgBrush(background);
        g.FillPath(&bgBrush, &shape);

        if (outlined) {
            Gdiplus::Pen borderPen(border, focused ? 1.6f : 1.0f);
            g.DrawPath(&borderPen, &shape);
        } else if (focused) {
            Gdiplus::Pen ring(Rgb(0x93, 0xC5, 0xFD), 1.4f);
            Gdiplus::GraphicsPath inner;
            AddRoundedRect(inner, 2.2f, 2.2f, w - 4.4f, h - 4.4f, std::max(1.0f, radius - 1.5f));
            g.DrawPath(&ring, &inner);
        }

        Gdiplus::SolidBrush fgBrush(foreground);
        Gdiplus::Pen fgPen(foreground, 1.8f);
        fgPen.SetStartCap(Gdiplus::LineCapRound);
        fgPen.SetEndCap(Gdiplus::LineCapRound);
        fgPen.SetLineJoin(Gdiplus::LineJoinRound);
        const float cy = h / 2.0f;

        if (dropdown) {
            const float cx = w - 16.0f;
            g.DrawLine(&fgPen, cx - 4.6f, cy - 2.2f, cx, cy + 2.5f);
            g.DrawLine(&fgPen, cx, cy + 2.5f, cx + 4.6f, cy - 2.2f);
        } else {
            const float iconCx = startX + 6.0f;
            switch (state.icon) {
                case ButtonIcon::Play: {
                    Gdiplus::PointF points[3] = {
                        {iconCx - 3.6f, cy - 5.2f},
                        {iconCx - 3.6f, cy + 5.2f},
                        {iconCx + 4.8f, cy},
                    };
                    g.FillPolygon(&fgBrush, points, 3);
                    break;
                }
                case ButtonIcon::Stop:
                    FillRounded(g, iconCx - 4.6f, cy - 4.6f, 9.2f, 9.2f, 2.0f, foreground);
                    break;
                case ButtonIcon::Plus:
                    FillRounded(g, iconCx - 5.2f, cy - 1.1f, 10.4f, 2.2f, 1.1f, foreground);
                    FillRounded(g, iconCx - 1.1f, cy - 5.2f, 2.2f, 10.4f, 1.1f, foreground);
                    break;
                case ButtonIcon::ArrowUp:
                    g.DrawLine(&fgPen, iconCx - 4.5f, cy + 0.5f, iconCx, cy - 4.0f);
                    g.DrawLine(&fgPen, iconCx, cy - 4.0f, iconCx + 4.5f, cy + 0.5f);
                    g.DrawLine(&fgPen, iconCx, cy - 4.0f, iconCx, cy + 5.0f);
                    break;
                case ButtonIcon::ArrowDown:
                    g.DrawLine(&fgPen, iconCx - 4.5f, cy - 0.5f, iconCx, cy + 4.0f);
                    g.DrawLine(&fgPen, iconCx, cy + 4.0f, iconCx + 4.5f, cy - 0.5f);
                    g.DrawLine(&fgPen, iconCx, cy + 4.0f, iconCx, cy - 5.0f);
                    break;
                default:
                    break;
            }
        }
    }

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, ToColorRef(foreground));
    if (dropdown) {
        RECT textRect{10, 0, rc.right - 30, rc.bottom};
        DrawTextW(hdc, state.text.c_str(), static_cast<int>(state.text.size()), &textRect,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    } else if (state.icon != ButtonIcon::None) {
        RECT textRect{static_cast<int>(startX + 19.0f), 0, rc.right - 2, rc.bottom};
        DrawTextW(hdc, state.text.c_str(), static_cast<int>(state.text.size()), &textRect,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    } else {
        RECT textRect{6, 0, rc.right - 6, rc.bottom};
        DrawTextW(hdc, state.text.c_str(), static_cast<int>(state.text.size()), &textRect,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }

    SelectObject(hdc, oldFont);
    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK ButtonProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* state = new (std::nothrow) ButtonState();
        if (state == nullptr) {
            return FALSE;
        }
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
        return TRUE;
    }

    auto* state = reinterpret_cast<ButtonState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (state == nullptr) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    switch (msg) {
        case WM_NCDESTROY:
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            delete state;
            return DefWindowProcW(hwnd, msg, wParam, lParam);

        case WM_PAINT:
            PaintButton(hwnd, *state);
            return 0;

        case WM_ERASEBKGND:
            return 1;

        case WM_SETTEXT:
            state->text = (lParam != 0) ? reinterpret_cast<const wchar_t*>(lParam) : L"";
            InvalidateRect(hwnd, nullptr, FALSE);
            return TRUE;

        case WM_GETTEXT: {
            const size_t capacity = static_cast<size_t>(wParam);
            if (capacity == 0 || lParam == 0) {
                return 0;
            }
            const size_t count = std::min(state->text.size(), capacity - 1);
            if (count > 0) {
                std::memcpy(reinterpret_cast<void*>(lParam), state->text.data(), count * sizeof(wchar_t));
            }
            reinterpret_cast<wchar_t*>(lParam)[count] = L'\0';
            return static_cast<LRESULT>(count);
        }

        case WM_GETTEXTLENGTH:
            return static_cast<LRESULT>(state->text.size());

        case WM_GETDLGCODE:
            return DefWindowProcW(hwnd, msg, wParam, lParam) | DLGC_BUTTON;

        case WM_MOUSEMOVE:
            if (!state->tracking) {
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&track);
                state->tracking = true;
            }
            if (!state->hover && IsWindowEnabled(hwnd)) {
                state->hover = true;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_MOUSELEAVE:
            state->tracking = false;
            state->hover = false;
            state->pressed = false;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_LBUTTONDOWN:
            if (!IsWindowEnabled(hwnd)) {
                return 0;
            }
            SetFocus(hwnd);
            state->pressed = true;
            state->hover = true;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_LBUTTONUP: {
            if (!state->pressed) {
                return 0;
            }
            state->pressed = false;
            if (GetCapture() == hwnd) {
                ReleaseCapture();
            }
            RECT rc{};
            GetClientRect(hwnd, &rc);
            const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const bool inside = (PtInRect(&rc, pt) != FALSE) && IsWindowEnabled(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            if (inside) {
                NotifyParent(hwnd);
            }
            return 0;
        }

        case WM_CAPTURECHANGED:
            if (state->pressed) {
                state->pressed = false;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_ENABLE:
            state->hover = false;
            state->pressed = false;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_KEYDOWN:
            if (!IsWindowEnabled(hwnd)) {
                return 0;
            }
            if (wParam == VK_SPACE) {
                if (!state->pressed && (lParam & 0x40000000) == 0) {
                    state->pressed = true;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            if (wParam == VK_RETURN) {
                if ((lParam & 0x40000000) == 0) {
                    NotifyParent(hwnd);
                }
                return 0;
            }
            return 0;

        case WM_KEYUP:
            if (wParam == VK_SPACE && state->pressed) {
                state->pressed = false;
                InvalidateRect(hwnd, nullptr, FALSE);
                if (IsWindowEnabled(hwnd)) {
                    NotifyParent(hwnd);
                }
                return 0;
            }
            return 0;

        case CFM_CLICK:
            if (!IsWindowEnabled(hwnd)) {
                return 0;
            }
            NotifyParent(hwnd);
            return 1;

        case CFM_SET_KIND:
            state->kind = static_cast<ButtonKind>(static_cast<int>(wParam));
            state->icon = static_cast<ButtonIcon>(static_cast<int>(lParam));
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case CFM_SET_FONT:
            state->font = reinterpret_cast<HFONT>(wParam);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

void PaintCheck(HWND hwnd, CheckState& state) {
    PAINTSTRUCT ps{};
    HDC hdc = BeginPaint(hwnd, &ps);
    if (hdc == nullptr) {
        return;
    }

    RECT rc{};
    GetClientRect(hwnd, &rc);
    const float w = static_cast<float>(rc.right - rc.left);
    const float h = static_cast<float>(rc.bottom - rc.top);
    const bool enabled = IsWindowEnabled(hwnd) != FALSE;
    const bool focused = GetFocus() == hwnd;

    const float boxSize = 18.0f;
    const float boxX = 2.0f;
    const float boxY = (h - boxSize) / 2.0f;

    Gdiplus::Color fill;
    Gdiplus::Color border;
    if (state.checked) {
        if (!enabled) {
            fill = Rgb(0xA9, 0xC4, 0xF8);
        } else if (state.pressed) {
            fill = Rgb(0x1E, 0x40, 0xAF);
        } else if (state.hover) {
            fill = Rgb(0x3B, 0x82, 0xF6);
        } else {
            fill = Rgb(0x25, 0x63, 0xEB);
        }
        border = fill;
    } else {
        fill = !enabled ? Rgb(0xF8, 0xFA, 0xFC) : Rgb(0xFF, 0xFF, 0xFF);
        if (!enabled) {
            border = Rgb(0xE2, 0xE8, 0xF0);
        } else if (state.hover || state.pressed || focused) {
            border = Rgb(0x25, 0x63, 0xEB);
        } else {
            border = Rgb(0xCB, 0xD5, 0xE1);
        }
    }

    HFONT font = state.font != nullptr ? state.font : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, font));

    {
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

        Gdiplus::SolidBrush cardBrush(Rgb(0xFF, 0xFF, 0xFF));
        g.FillRectangle(&cardBrush, 0.0f, 0.0f, w, h);

        Gdiplus::GraphicsPath boxPath;
        AddRoundedRect(boxPath, boxX, boxY, boxSize, boxSize, 4.5f);
        Gdiplus::SolidBrush fillBrush(fill);
        g.FillPath(&fillBrush, &boxPath);
        Gdiplus::Pen borderPen(border, (!state.checked && focused) ? 1.8f : 1.2f);
        g.DrawPath(&borderPen, &boxPath);

        if (focused) {
            Gdiplus::Pen focusPen(Rgb(0x93, 0xC5, 0xFD), 1.5f);
            Gdiplus::GraphicsPath ring;
            AddRoundedRect(ring, boxX - 1.7f, boxY - 1.7f, boxSize + 3.4f, boxSize + 3.4f, 6.0f);
            g.DrawPath(&focusPen, &ring);
        }

        if (state.checked) {
            Gdiplus::Pen checkPen(Rgb(0xFF, 0xFF, 0xFF), 2.2f);
            checkPen.SetStartCap(Gdiplus::LineCapRound);
            checkPen.SetEndCap(Gdiplus::LineCapRound);
            checkPen.SetLineJoin(Gdiplus::LineJoinRound);
            const float mx = boxX + boxSize / 2.0f;
            const float my = boxY + boxSize / 2.0f;
            g.DrawLine(&checkPen, mx - 4.2f, my + 0.3f, mx - 1.2f, my + 3.3f);
            g.DrawLine(&checkPen, mx - 1.2f, my + 3.3f, mx + 4.6f, my - 3.4f);
        }
    }

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, ToColorRef(enabled ? Rgb(0x33, 0x41, 0x55) : Rgb(0x9A, 0xA7, 0xB8)));
    RECT textRect{static_cast<int>(boxX + boxSize + 9.0f), 0, rc.right, rc.bottom};
    DrawTextW(hdc, state.text.c_str(), -1, &textRect,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SelectObject(hdc, oldFont);
    EndPaint(hwnd, &ps);
}

void ToggleCheck(HWND hwnd, CheckState& state) {
    state.checked = !state.checked;
    InvalidateRect(hwnd, nullptr, FALSE);
    NotifyParent(hwnd);
}

LRESULT CALLBACK CheckProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* state = new (std::nothrow) CheckState();
        if (state == nullptr) {
            return FALSE;
        }
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
        return TRUE;
    }

    auto* state = reinterpret_cast<CheckState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (state == nullptr) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    switch (msg) {
        case WM_NCDESTROY:
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            delete state;
            return DefWindowProcW(hwnd, msg, wParam, lParam);

        case WM_PAINT:
            PaintCheck(hwnd, *state);
            return 0;

        case WM_ERASEBKGND:
            return 1;

        case WM_SETTEXT:
            state->text = (lParam != 0) ? reinterpret_cast<const wchar_t*>(lParam) : L"";
            InvalidateRect(hwnd, nullptr, FALSE);
            return TRUE;

        case WM_GETTEXT: {
            const size_t capacity = static_cast<size_t>(wParam);
            if (capacity == 0 || lParam == 0) {
                return 0;
            }
            const size_t count = std::min(state->text.size(), capacity - 1);
            if (count > 0) {
                std::memcpy(reinterpret_cast<void*>(lParam), state->text.data(), count * sizeof(wchar_t));
            }
            reinterpret_cast<wchar_t*>(lParam)[count] = L'\0';
            return static_cast<LRESULT>(count);
        }

        case WM_GETTEXTLENGTH:
            return static_cast<LRESULT>(state->text.size());

        case WM_GETDLGCODE:
            return DefWindowProcW(hwnd, msg, wParam, lParam) | DLGC_BUTTON;

        case WM_MOUSEMOVE:
            if (!state->tracking) {
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&track);
                state->tracking = true;
            }
            if (!state->hover && IsWindowEnabled(hwnd)) {
                state->hover = true;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_MOUSELEAVE:
            state->tracking = false;
            state->hover = false;
            state->pressed = false;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_LBUTTONDOWN:
            if (!IsWindowEnabled(hwnd)) {
                return 0;
            }
            SetFocus(hwnd);
            state->pressed = true;
            state->hover = true;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_LBUTTONUP: {
            if (!state->pressed) {
                return 0;
            }
            state->pressed = false;
            if (GetCapture() == hwnd) {
                ReleaseCapture();
            }
            RECT rc{};
            GetClientRect(hwnd, &rc);
            const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const bool inside = (PtInRect(&rc, pt) != FALSE) && IsWindowEnabled(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            if (inside) {
                ToggleCheck(hwnd, *state);
            }
            return 0;
        }

        case WM_CAPTURECHANGED:
            if (state->pressed) {
                state->pressed = false;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_ENABLE:
            state->hover = false;
            state->pressed = false;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_KEYDOWN:
            if (wParam == VK_SPACE && IsWindowEnabled(hwnd)) {
                if (!state->pressed && (lParam & 0x40000000) == 0) {
                    state->pressed = true;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            return 0;

        case WM_KEYUP:
            if (wParam == VK_SPACE && state->pressed) {
                state->pressed = false;
                if (IsWindowEnabled(hwnd)) {
                    ToggleCheck(hwnd, *state);
                } else {
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            return 0;

        case CFM_SET_CHECK:
            state->checked = (wParam != 0);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case CFM_GET_CHECK:
            return state->checked ? 1 : 0;

        case CFM_SET_FONT:
            state->font = reinterpret_cast<HFONT>(wParam);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

}  // namespace

bool RegisterControlClasses(HINSTANCE instance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = ButtonProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kButtonClass;
    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    WNDCLASSEXW checkClass{};
    checkClass.cbSize = sizeof(checkClass);
    checkClass.style = CS_HREDRAW | CS_VREDRAW;
    checkClass.lpfnWndProc = CheckProc;
    checkClass.hInstance = instance;
    checkClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    checkClass.lpszClassName = kCheckClass;
    if (RegisterClassExW(&checkClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }
    return true;
}

HWND CreateButton(HWND parent, int id, const wchar_t* text, const RECT& rect, ButtonKind kind, ButtonIcon icon,
                  HFONT font) {
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0) {
        return nullptr;
    }
    HWND hwnd = CreateWindowExW(0, kButtonClass, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS, rect.left,
                                rect.top, width, height, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                GetModuleHandleW(nullptr), nullptr);
    if (hwnd == nullptr) {
        return nullptr;
    }
    // The state is allocated during WM_NCCREATE, which runs inside CreateWindowExW.
    SendMessageW(hwnd, CFM_SET_KIND, static_cast<WPARAM>(kind), static_cast<LPARAM>(icon));
    SendMessageW(hwnd, CFM_SET_FONT, reinterpret_cast<WPARAM>(font), 0);
    SetWindowTextW(hwnd, text);
    return hwnd;
}

HWND CreateCheck(HWND parent, int id, const wchar_t* text, const RECT& rect, bool checked, HFONT font) {
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0) {
        return nullptr;
    }
    HWND hwnd = CreateWindowExW(0, kCheckClass, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS, rect.left,
                                rect.top, width, height, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                GetModuleHandleW(nullptr), nullptr);
    if (hwnd == nullptr) {
        return nullptr;
    }
    SendMessageW(hwnd, CFM_SET_FONT, reinterpret_cast<WPARAM>(font), 0);
    SendMessageW(hwnd, CFM_SET_CHECK, checked ? 1 : 0, 0);
    SetWindowTextW(hwnd, text);
    return hwnd;
}

void SetButtonKind(HWND button, ButtonKind kind, ButtonIcon icon) {
    if (button != nullptr) {
        SendMessageW(button, CFM_SET_KIND, static_cast<WPARAM>(kind), static_cast<LPARAM>(icon));
    }
}

void SetControlFont(HWND control, HFONT font) {
    if (control != nullptr) {
        SendMessageW(control, CFM_SET_FONT, reinterpret_cast<WPARAM>(font), 0);
    }
}

void SetCheck(HWND check, bool checked) {
    if (check != nullptr) {
        SendMessageW(check, CFM_SET_CHECK, checked ? 1 : 0, 0);
    }
}

bool GetCheck(HWND check) {
    return check != nullptr && SendMessageW(check, CFM_GET_CHECK, 0, 0) != 0;
}

void ClickButton(HWND button) {
    if (button != nullptr) {
        SendMessageW(button, CFM_CLICK, 0, 0);
    }
}

}  // namespace clickflow::ui
