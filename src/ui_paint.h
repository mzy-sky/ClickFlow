#pragma once

#include <windows.h>

#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <string>

// Shared GDI+ painting helpers and the ClickFlow palette.
namespace clickflow::paint {

inline Gdiplus::Color Rgb(BYTE r, BYTE g, BYTE b, BYTE a = 255) {
    return Gdiplus::Color(a, r, g, b);
}

inline Gdiplus::Color FromRgb(DWORD rgb, BYTE a = 255) {
    return Gdiplus::Color(a, static_cast<BYTE>((rgb >> 16) & 0xFF), static_cast<BYTE>((rgb >> 8) & 0xFF),
                          static_cast<BYTE>(rgb & 0xFF));
}

// ---- Palette --------------------------------------------------------------
inline const Gdiplus::Color kColorBg = FromRgb(0xF3F5F9);
inline const Gdiplus::Color kColorCard = FromRgb(0xFFFFFF);
inline const Gdiplus::Color kColorCardBorder = FromRgb(0xE3E8F0);
inline const Gdiplus::Color kColorCardShadow = FromRgb(0xE8EDF4);
inline const Gdiplus::Color kColorText = FromRgb(0x1E293B);
inline const Gdiplus::Color kColorTextSoft = FromRgb(0x334155);
inline const Gdiplus::Color kColorSecondary = FromRgb(0x64748B);
inline const Gdiplus::Color kColorMuted = FromRgb(0x8A98AD);
inline const Gdiplus::Color kColorAccent = FromRgb(0x2563EB);
inline const Gdiplus::Color kColorFieldBorder = FromRgb(0xCBD5E1);
inline const Gdiplus::Color kColorFieldBorderDisabled = FromRgb(0xE2E8F0);
inline const Gdiplus::Color kColorFieldBgDisabled = FromRgb(0xF8FAFC);
inline const Gdiplus::Color kColorPreviewBg = FromRgb(0xF8FAFC);
inline const Gdiplus::Color kColorPreviewBorder = FromRgb(0xE2E8F0);

inline void AddRoundPath(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float radius) {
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

inline void FillRoundRect(Gdiplus::Graphics& g, const RECT& rc, float radius, const Gdiplus::Color& color) {
    const float w = static_cast<float>(rc.right - rc.left);
    const float h = static_cast<float>(rc.bottom - rc.top);
    if (w <= 0.0f || h <= 0.0f) {
        return;
    }
    Gdiplus::GraphicsPath path;
    AddRoundPath(path, static_cast<float>(rc.left), static_cast<float>(rc.top), w, h, radius);
    Gdiplus::SolidBrush brush(color);
    g.FillPath(&brush, &path);
}

inline void FillRoundRectF(Gdiplus::Graphics& g, float x, float y, float w, float h, float radius,
                           const Gdiplus::Color& color) {
    if (w <= 0.0f || h <= 0.0f) {
        return;
    }
    Gdiplus::GraphicsPath path;
    AddRoundPath(path, x, y, w, h, radius);
    Gdiplus::SolidBrush brush(color);
    g.FillPath(&brush, &path);
}

inline void StrokeRoundRect(Gdiplus::Graphics& g, const RECT& rc, float radius, const Gdiplus::Color& color,
                            float width) {
    const float w = static_cast<float>(rc.right - rc.left);
    const float h = static_cast<float>(rc.bottom - rc.top);
    if (w <= 0.0f || h <= 0.0f) {
        return;
    }
    Gdiplus::GraphicsPath path;
    AddRoundPath(path, static_cast<float>(rc.left), static_cast<float>(rc.top), w, h, radius);
    Gdiplus::Pen pen(color, width);
    g.DrawPath(&pen, &path);
}

inline void StrokeRoundRectF(Gdiplus::Graphics& g, float x, float y, float w, float h, float radius,
                             const Gdiplus::Color& color, float width) {
    if (w <= 0.0f || h <= 0.0f) {
        return;
    }
    Gdiplus::GraphicsPath path;
    AddRoundPath(path, x, y, w, h, radius);
    Gdiplus::Pen pen(color, width);
    g.DrawPath(&pen, &path);
}

// Card with a soft drop shadow, white fill and a 1px border (physical pixels).
inline void DrawCard(Gdiplus::Graphics& g, const RECT& physical, float radius, int shadowOffset) {
    if (shadowOffset > 0) {
        FillRoundRect(g, RECT{physical.left, physical.top + shadowOffset, physical.right,
                              physical.bottom + shadowOffset},
                      radius, kColorCardShadow);
    }
    FillRoundRect(g, physical, radius, kColorCard);
    RECT borderRect{physical.left, physical.top, physical.right - 1, physical.bottom - 1};
    StrokeRoundRect(g, borderRect, radius, kColorCardBorder, 1.0f);
}

inline void DrawGpText(Gdiplus::Graphics& g, const std::wstring& text, const Gdiplus::Font& font, const RECT& rc,
                       const Gdiplus::Color& color, Gdiplus::StringAlignment hAlign = Gdiplus::StringAlignmentNear,
                       Gdiplus::StringAlignment vAlign = Gdiplus::StringAlignmentCenter, bool wrap = false,
                       int maxLines = 1) {
    if (text.empty() || rc.right <= rc.left || rc.bottom <= rc.top) {
        return;
    }
    (void)maxLines; // Line count is bounded by the layout rectangle and LineLimit.
    Gdiplus::StringFormat fmt;
    fmt.SetAlignment(hAlign);
    fmt.SetLineAlignment(vAlign);
    fmt.SetHotkeyPrefix(Gdiplus::HotkeyPrefixNone);
    if (wrap) {
        fmt.SetFormatFlags(Gdiplus::StringFormatFlagsLineLimit);
        fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    } else {
        fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsLineLimit);
        fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    }
    const Gdiplus::RectF layout(static_cast<Gdiplus::REAL>(rc.left), static_cast<Gdiplus::REAL>(rc.top),
                                static_cast<Gdiplus::REAL>(rc.right - rc.left),
                                static_cast<Gdiplus::REAL>(rc.bottom - rc.top));
    Gdiplus::SolidBrush brush(color);
    g.DrawString(text.c_str(), static_cast<INT>(text.size()), &font, layout, &fmt, &brush);
}

}  // namespace clickflow::paint
