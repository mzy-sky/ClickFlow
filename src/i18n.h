#pragma once

#include <string>

namespace clickflow {

// UI / CLI languages shipped with ClickFlow.
enum class Language : int {
    ZhCN = 0, // 简体中文
    EnUS = 1, // English
    RuRU = 2, // Русский
    FrFR = 3, // Français
    ArSA = 4, // العربية
    PtBR = 5, // Português (Brasil)
};

constexpr int kLanguageCount = 6;

// System UI language mapped onto the supported set (English fallback).
Language DefaultSystemLanguage();

// Global current language used by Tr()/FormatTr() and the metadata helpers.
Language CurrentLanguage();
void SetLanguage(Language lang);

bool ParseLanguageCode(const std::wstring& code, Language& out);

// Canonical codes: "zh-CN", "en-US", "ru-RU", "fr-FR", "ar-SA", "pt-BR".
const wchar_t* LanguageCode(Language lang);
// Native display name: "简体中文", "English", "Русский", "Français", "العربية", "Português".
const wchar_t* LanguageNativeName(Language lang);
// English display name (used by --lang help and listings).
const wchar_t* LanguageEnglishName(Language lang);

// Returns the translation of `zh` (the Chinese source string used as key) in
// the current language. Falls back to `zh` when no translation is registered
// or the current language is Chinese.
const wchar_t* Tr(const wchar_t* zh);

// Same as Tr() but formats the translated string with printf-style arguments.
// The returned string is only valid until the next call (shared ring buffer).
std::wstring FormatTr(const wchar_t* zh, ...);

}  // namespace clickflow
