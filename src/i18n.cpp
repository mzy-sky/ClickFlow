#include "i18n.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <unordered_map>

namespace clickflow {

namespace {

struct Entry {
    const wchar_t* text[kLanguageCount];
};

#define CF_STR(zh, en, ru, fr, ar, pt) {L##zh, L##en, L##ru, L##fr, L##ar, L##pt}

const Entry kEntries[] = {
#include "i18n_core.inc"
#include "i18n_ui.inc"
#include "i18n_cli.inc"
};

#undef CF_STR

constexpr int kEntryCount = static_cast<int>(sizeof(kEntries) / sizeof(kEntries[0]));

const std::unordered_map<std::wstring, int>& LookupIndex() {
    static const std::unordered_map<std::wstring, int> index = [] {
        std::unordered_map<std::wstring, int> map;
        map.reserve(kEntryCount * 2);
        for (int i = 0; i < kEntryCount; ++i) {
            if (map.find(kEntries[i].text[0]) == map.end()) {
                map.emplace(kEntries[i].text[0], i);
            }
        }
        return map;
    }();
    return index;
}

Language g_language = DefaultSystemLanguage();

}  // namespace

Language DefaultSystemLanguage() {
    const LANGID lang = GetUserDefaultUILanguage();
    switch (PRIMARYLANGID(lang)) {
        case LANG_CHINESE:
            return Language::ZhCN;
        case LANG_RUSSIAN:
            return Language::RuRU;
        case LANG_FRENCH:
            return Language::FrFR;
        case LANG_ARABIC:
            return Language::ArSA;
        case LANG_PORTUGUESE:
            return Language::PtBR;
        default:
            return Language::EnUS;
    }
}

Language CurrentLanguage() {
    return g_language;
}

void SetLanguage(Language lang) {
    g_language = lang;
}

const wchar_t* LanguageCode(Language lang) {
    switch (lang) {
        case Language::ZhCN:
            return L"zh-CN";
        case Language::RuRU:
            return L"ru-RU";
        case Language::FrFR:
            return L"fr-FR";
        case Language::ArSA:
            return L"ar-SA";
        case Language::PtBR:
            return L"pt-BR";
        case Language::EnUS:
        default:
            return L"en-US";
    }
}

const wchar_t* LanguageNativeName(Language lang) {
    switch (lang) {
        case Language::ZhCN:
            return L"简体中文";
        case Language::RuRU:
            return L"Русский";
        case Language::FrFR:
            return L"Français";
        case Language::ArSA:
            return L"العربية";
        case Language::PtBR:
            return L"Português";
        case Language::EnUS:
        default:
            return L"English";
    }
}

const wchar_t* LanguageEnglishName(Language lang) {
    switch (lang) {
        case Language::ZhCN:
            return L"Chinese (Simplified)";
        case Language::RuRU:
            return L"Russian";
        case Language::FrFR:
            return L"French";
        case Language::ArSA:
            return L"Arabic";
        case Language::PtBR:
            return L"Portuguese (Brazil)";
        case Language::EnUS:
        default:
            return L"English";
    }
}

bool ParseLanguageCode(const std::wstring& code, Language& out) {
    std::wstring lower;
    lower.reserve(code.size());
    for (wchar_t ch : code) {
        if (ch == L'_') {
            ch = L'-';
        }
        if (ch >= L'A' && ch <= L'Z') {
            ch = static_cast<wchar_t>(ch - L'A' + L'a');
        }
        lower.push_back(ch);
    }
    for (int i = 0; i < kLanguageCount; ++i) {
        const Language lang = static_cast<Language>(i);
        const wchar_t* canonical = LanguageCode(lang);
        std::wstring canonicalLower;
        for (const wchar_t* p = canonical; *p != L'\0'; ++p) {
            canonicalLower.push_back(*p >= L'A' && *p <= L'Z' ? static_cast<wchar_t>(*p - L'A' + L'a') : *p);
        }
        if (lower == canonicalLower) {
            out = lang;
            return true;
        }
    }
    // Short aliases: "zh", "en", "ru", "fr", "ar", "pt".
    struct Alias {
        const wchar_t* code;
        Language lang;
    };
    static const Alias kAliases[] = {
        {L"zh", Language::ZhCN}, {L"cn", Language::ZhCN}, {L"en", Language::EnUS},
        {L"ru", Language::RuRU}, {L"fr", Language::FrFR}, {L"ar", Language::ArSA},
        {L"pt", Language::PtBR},
    };
    for (const Alias& alias : kAliases) {
        if (lower == alias.code) {
            out = alias.lang;
            return true;
        }
    }
    return false;
}

const wchar_t* Tr(const wchar_t* zh) {
    if (zh == nullptr) {
        return L"";
    }
    if (g_language == Language::ZhCN) {
        return zh;
    }
    const auto& index = LookupIndex();
    const auto it = index.find(zh);
    if (it == index.end()) {
        return zh;
    }
    const wchar_t* translated = kEntries[it->second].text[static_cast<int>(g_language)];
    return translated != nullptr ? translated : zh;
}

std::wstring FormatTr(const wchar_t* zh, ...) {
    const wchar_t* format = Tr(zh);
    wchar_t buffer[2048];
    va_list args;
    va_start(args, zh);
    _vsnwprintf_s(buffer, _countof(buffer), _TRUNCATE, format, args);
    va_end(args);
    return std::wstring(buffer);
}

}  // namespace clickflow
