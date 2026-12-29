#include "automation.h"

#include <mmsystem.h>

#include "i18n.h"

#include <algorithm>
#include <cwctype>
#include <string>
#include <vector>

namespace clickflow {

namespace {

constexpr int kKeyHoldMs = 30;
constexpr int kAfterMoveDelayMs = 12;
constexpr int kBetweenClicksMs = 75;
constexpr int kTextCharDelayMs = 4;

std::wstring ToLowerAscii(std::wstring text) {
    for (wchar_t& ch : text) {
        if (ch >= L'A' && ch <= L'Z') {
            ch = static_cast<wchar_t>(ch - L'A' + L'a');
        }
    }
    return text;
}

bool IsSpaceChar(wchar_t ch) {
    return ch == L' ' || ch == L'\t' || ch == L'\r' || ch == L'\n' || ch == 0x3000 || ch == 0x00A0 ||
           ch == 0x000B || ch == 0x000C;
}

std::wstring Ellipsize(const std::wstring& text, size_t maxUnits) {
    if (text.size() <= maxUnits) {
        return text;
    }
    if (maxUnits <= 1) {
        return L"…";
    }
    size_t cut = maxUnits - 1;
    // Do not split a UTF-16 surrogate pair.
    if (cut > 0 && text[cut - 1] >= 0xD800 && text[cut - 1] <= 0xDBFF) {
        --cut;
    }
    return text.substr(0, cut) + L"…";
}

std::wstring SanitizeSingleLine(const std::wstring& text, size_t maxUnits) {
    std::wstring out;
    out.reserve(std::min(text.size(), maxUnits));
    for (wchar_t ch : text) {
        if (ch == L'\r' || ch == L'\n' || ch == L'\t') {
            ch = L' ';
        }
        if (out.size() >= maxUnits) {
            break;
        }
        out.push_back(ch);
    }
    return out;
}

// ---------------------------------------------------------------------------
// Named key table
// ---------------------------------------------------------------------------
struct NamedKey {
    const wchar_t* alias;
    WORD vk;
    bool extended;
    const wchar_t* display;
    wchar_t symbol; // Non-zero: resolve this character through VkKeyScanW instead.
};

const NamedKey kNamedKeys[] = {
    // Editing & navigation
    {L"enter", VK_RETURN, false, L"Enter", 0},
    {L"return", VK_RETURN, false, L"Enter", 0},
    {L"回车", VK_RETURN, false, L"Enter", 0},
    {L"回车键", VK_RETURN, false, L"Enter", 0},
    {L"esc", VK_ESCAPE, false, L"Esc", 0},
    {L"escape", VK_ESCAPE, false, L"Esc", 0},
    {L"tab", VK_TAB, false, L"Tab", 0},
    {L"制表", VK_TAB, false, L"Tab", 0},
    {L"制表键", VK_TAB, false, L"Tab", 0},
    {L"space", VK_SPACE, false, L"Space", 0},
    {L"spacebar", VK_SPACE, false, L"Space", 0},
    {L"空格", VK_SPACE, false, L"Space", 0},
    {L"空格键", VK_SPACE, false, L"Space", 0},
    {L"backspace", VK_BACK, false, L"Backspace", 0},
    {L"back", VK_BACK, false, L"Backspace", 0},
    {L"退格", VK_BACK, false, L"Backspace", 0},
    {L"退格键", VK_BACK, false, L"Backspace", 0},
    {L"delete", VK_DELETE, true, L"Delete", 0},
    {L"del", VK_DELETE, true, L"Delete", 0},
    {L"删除", VK_DELETE, true, L"Delete", 0},
    {L"insert", VK_INSERT, true, L"Insert", 0},
    {L"ins", VK_INSERT, true, L"Insert", 0},
    {L"插入", VK_INSERT, true, L"Insert", 0},
    {L"home", VK_HOME, true, L"Home", 0},
    {L"起始键", VK_HOME, true, L"Home", 0},
    {L"end", VK_END, true, L"End", 0},
    {L"结束键", VK_END, true, L"End", 0},
    {L"pageup", VK_PRIOR, true, L"PageUp", 0},
    {L"pgup", VK_PRIOR, true, L"PageUp", 0},
    {L"prior", VK_PRIOR, true, L"PageUp", 0},
    {L"上页", VK_PRIOR, true, L"PageUp", 0},
    {L"pagedown", VK_NEXT, true, L"PageDown", 0},
    {L"pgdn", VK_NEXT, true, L"PageDown", 0},
    {L"next", VK_NEXT, true, L"PageDown", 0},
    {L"下页", VK_NEXT, true, L"PageDown", 0},
    {L"up", VK_UP, true, L"Up", 0},
    {L"uparrow", VK_UP, true, L"Up", 0},
    {L"上", VK_UP, true, L"Up", 0},
    {L"上箭头", VK_UP, true, L"Up", 0},
    {L"down", VK_DOWN, true, L"Down", 0},
    {L"downarrow", VK_DOWN, true, L"Down", 0},
    {L"下", VK_DOWN, true, L"Down", 0},
    {L"下箭头", VK_DOWN, true, L"Down", 0},
    {L"left", VK_LEFT, true, L"Left", 0},
    {L"leftarrow", VK_LEFT, true, L"Left", 0},
    {L"左", VK_LEFT, true, L"Left", 0},
    {L"左箭头", VK_LEFT, true, L"Left", 0},
    {L"right", VK_RIGHT, true, L"Right", 0},
    {L"rightarrow", VK_RIGHT, true, L"Right", 0},
    {L"右", VK_RIGHT, true, L"Right", 0},
    {L"右箭头", VK_RIGHT, true, L"Right", 0},
    // Lock / system keys
    {L"capslock", VK_CAPITAL, false, L"CapsLock", 0},
    {L"caps", VK_CAPITAL, false, L"CapsLock", 0},
    {L"大写锁定", VK_CAPITAL, false, L"CapsLock", 0},
    {L"numlock", VK_NUMLOCK, true, L"NumLock", 0},
    {L"数字锁定", VK_NUMLOCK, true, L"NumLock", 0},
    {L"scrolllock", VK_SCROLL, false, L"ScrollLock", 0},
    {L"scroll", VK_SCROLL, false, L"ScrollLock", 0},
    {L"printscreen", VK_SNAPSHOT, true, L"PrintScreen", 0},
    {L"prtsc", VK_SNAPSHOT, true, L"PrintScreen", 0},
    {L"prtscr", VK_SNAPSHOT, true, L"PrintScreen", 0},
    {L"截图键", VK_SNAPSHOT, true, L"PrintScreen", 0},
    {L"pause", VK_PAUSE, false, L"Pause", 0},
    {L"break", VK_PAUSE, false, L"Pause", 0},
    {L"apps", VK_APPS, true, L"Menu", 0},
    {L"menu", VK_APPS, true, L"Menu", 0},
    {L"contextmenu", VK_APPS, true, L"Menu", 0},
    {L"菜单键", VK_APPS, true, L"Menu", 0},
    // Numpad
    {L"num0", VK_NUMPAD0, false, L"Num0", 0},
    {L"num1", VK_NUMPAD1, false, L"Num1", 0},
    {L"num2", VK_NUMPAD2, false, L"Num2", 0},
    {L"num3", VK_NUMPAD3, false, L"Num3", 0},
    {L"num4", VK_NUMPAD4, false, L"Num4", 0},
    {L"num5", VK_NUMPAD5, false, L"Num5", 0},
    {L"num6", VK_NUMPAD6, false, L"Num6", 0},
    {L"num7", VK_NUMPAD7, false, L"Num7", 0},
    {L"num8", VK_NUMPAD8, false, L"Num8", 0},
    {L"num9", VK_NUMPAD9, false, L"Num9", 0},
    {L"multiply", VK_MULTIPLY, false, L"Num *", 0},
    {L"add", VK_ADD, false, L"Num +", 0},
    {L"subtract", VK_SUBTRACT, false, L"Num -", 0},
    {L"decimal", VK_DECIMAL, false, L"Num .", 0},
    {L"divide", VK_DIVIDE, true, L"Num /", 0},
    // Named symbols (resolved against the active keyboard layout)
    {L"plus", 0, false, L"Plus", L'+'},
    {L"minus", 0, false, L"Minus", L'-'},
    {L"comma", 0, false, L",", L','},
    {L"period", 0, false, L".", L'.'},
    {L"dot", 0, false, L".", L'.'},
    {L"slash", 0, false, L"/", L'/'},
    {L"backslash", 0, false, L"\\", L'\\'},
    {L"semicolon", 0, false, L";", L';'},
    {L"quote", 0, false, L"'", L'\''},
    {L"leftbracket", 0, false, L"[", L'['},
    {L"rightbracket", 0, false, L"]", L']'},
    {L"backtick", 0, false, L"`", L'`'},
    {L"tilde", 0, false, L"~", L'~'},
};

bool IsModifierToken(const std::wstring& lowerToken) {
    return lowerToken == L"ctrl" || lowerToken == L"control" || lowerToken == L"ctl" || lowerToken == L"alt" ||
           lowerToken == L"shift" || lowerToken == L"win" || lowerToken == L"windows" || lowerToken == L"super" ||
           lowerToken == L"meta" || lowerToken == L"cmd" || lowerToken == L"win键";
}

// ---------------------------------------------------------------------------
// SendInput helpers
// ---------------------------------------------------------------------------
struct TimerResolution {
    bool active = false;
    TimerResolution() { active = (timeBeginPeriod(1) == TIMERR_NOERROR); }
    ~TimerResolution() {
        if (active) {
            timeEndPeriod(1);
        }
    }
    TimerResolution(const TimerResolution&) = delete;
    TimerResolution& operator=(const TimerResolution&) = delete;
};

bool SendVkEvent(WORD vk, bool extended, bool keyUp) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = vk;
    input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    input.ki.dwFlags = (extended ? KEYEVENTF_EXTENDEDKEY : 0) | (keyUp ? KEYEVENTF_KEYUP : 0);
    return SendInput(1, &input, sizeof(INPUT)) == 1;
}

bool SendMouseFlag(DWORD flag) {
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = flag;
    return SendInput(1, &input, sizeof(INPUT)) == 1;
}

bool SendUnicodeEvent(wchar_t unit, bool keyUp) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wScan = static_cast<WORD>(unit);
    input.ki.dwFlags = KEYEVENTF_UNICODE | (keyUp ? KEYEVENTF_KEYUP : 0);
    return SendInput(1, &input, sizeof(INPUT)) == 1;
}

bool MoveCursorAbsolute(int x, int y, std::wstring* error) {
    const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int vw = std::max(2, GetSystemMetrics(SM_CXVIRTUALSCREEN));
    const int vh = std::max(2, GetSystemMetrics(SM_CYVIRTUALSCREEN));

    const int cx = ClampInt(x, vx, vx + vw - 1);
    const int cy = ClampInt(y, vy, vy + vh - 1);

    // Normalize to the 0..65535 absolute coordinate space of the virtual desktop.
    const long long nx = ((static_cast<long long>(cx - vx) * 65535LL) + (vw - 1) / 2) / (vw - 1);
    const long long ny = ((static_cast<long long>(cy - vy) * 65535LL) + (vh - 1) / 2) / (vh - 1);

    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dx = static_cast<LONG>(nx);
    input.mi.dy = static_cast<LONG>(ny);
    input.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;

    if (SendInput(1, &input, sizeof(INPUT)) != 1) {
        if (error) {
            *error = Tr(L"无法移动鼠标指针（SendInput 被系统拒绝）");
        }
        return false;
    }
    return true;
}

bool PerformClick(int x, int y, DWORD downFlag, DWORD upFlag, int preHoldMs, HANDLE stopEvent,
                  std::wstring* error) {
    if (!MoveCursorAbsolute(x, y, error)) {
        return false;
    }
    // Short settle time so hover states update before the button goes down.
    if (!WaitInterruptible(stopEvent, kAfterMoveDelayMs)) {
        return true; // Stopped during settle: skip this click.
    }
    if (!SendMouseFlag(downFlag)) {
        if (error) {
            *error = Tr(L"无法按下鼠标按键（SendInput 被系统拒绝）");
        }
        return false;
    }
    WaitInterruptible(stopEvent, preHoldMs); // Always release the button below.
    if (!SendMouseFlag(upFlag)) {
        if (error) {
            *error = Tr(L"无法释放鼠标按键（SendInput 被系统拒绝）");
        }
        return false;
    }
    return true;
}

bool PerformDoubleClick(int x, int y, HANDLE stopEvent, std::wstring* error) {
    if (!PerformClick(x, y, MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP, 12, stopEvent, error)) {
        return false;
    }
    if (!WaitInterruptible(stopEvent, kBetweenClicksMs)) {
        return true;
    }
    // Second click: the cursor is already in place.
    if (!SendMouseFlag(MOUSEEVENTF_LEFTDOWN)) {
        if (error) {
            *error = Tr(L"无法按下鼠标按键（SendInput 被系统拒绝）");
        }
        return false;
    }
    WaitInterruptible(stopEvent, 12);
    if (!SendMouseFlag(MOUSEEVENTF_LEFTUP)) {
        if (error) {
            *error = Tr(L"无法释放鼠标按键（SendInput 被系统拒绝）");
        }
        return false;
    }
    return true;
}

bool PerformKeyCombo(const KeyCombo& combo, HANDLE stopEvent, std::wstring* error) {
    struct Modifier {
        bool enabled;
        WORD vk;
    };
    const Modifier modifiers[] = {
        {combo.ctrl, VK_LCONTROL},
        {combo.alt, VK_LMENU},
        {combo.shift, VK_LSHIFT},
        {combo.win, VK_LWIN},
    };

    for (const Modifier& mod : modifiers) {
        if (mod.enabled) {
            SendVkEvent(mod.vk, false, false);
        }
    }
    WaitInterruptible(stopEvent, 8);

    const bool keyDown = SendVkEvent(combo.vk, combo.extended, false);
    if (!keyDown) {
        if (error) {
            *error = Tr(L"无法模拟按键（SendInput 被系统拒绝）");
        }
    } else {
        WaitInterruptible(stopEvent, kKeyHoldMs); // Always release the key.
    }
    if (keyDown) {
        SendVkEvent(combo.vk, combo.extended, true);
    }
    WaitInterruptible(stopEvent, 6);

    for (auto it = std::rbegin(modifiers); it != std::rend(modifiers); ++it) {
        if (it->enabled) {
            SendVkEvent(it->vk, false, true);
        }
    }
    return keyDown;
}

bool PerformTextInput(const std::wstring& text, HANDLE stopEvent, std::wstring* error) {
    auto fail = [&](const wchar_t* message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    for (size_t i = 0; i < text.size(); ++i) {
        if (!WaitInterruptible(stopEvent, 0)) {
            return true; // Stopped: end typing early.
        }

        const wchar_t ch = text[i];
        if (ch == L'\r' || ch == L'\n' || ch == L'\t') {
            if (ch == L'\r' && i + 1 < text.size() && text[i + 1] == L'\n') {
                ++i;
            }
            const WORD vk = (ch == L'\t') ? VK_TAB : VK_RETURN;
            SendVkEvent(vk, false, false);
            WaitInterruptible(stopEvent, kKeyHoldMs);
            SendVkEvent(vk, false, true);
            WaitInterruptible(stopEvent, kTextCharDelayMs);
            continue;
        }

        // Surrogate pair (emoji, rare CJK extensions): inject both code units together.
        if (ch >= 0xD800 && ch <= 0xDBFF && i + 1 < text.size() && text[i + 1] >= 0xDC00 &&
            text[i + 1] <= 0xDFFF) {
            const wchar_t low = text[i + 1];
            INPUT events[4]{};
            for (INPUT& ev : events) {
                ev.type = INPUT_KEYBOARD;
                ev.ki.dwFlags = KEYEVENTF_UNICODE;
            }
            events[0].ki.wScan = static_cast<WORD>(ch);
            events[1].ki.wScan = static_cast<WORD>(low);
            events[2].ki.wScan = static_cast<WORD>(ch);
            events[2].ki.dwFlags |= KEYEVENTF_KEYUP;
            events[3].ki.wScan = static_cast<WORD>(low);
            events[3].ki.dwFlags |= KEYEVENTF_KEYUP;
            if (SendInput(4, events, sizeof(INPUT)) != 4) {
                return fail(Tr(L"无法模拟键盘输入（SendInput 被系统拒绝）"));
            }
            ++i;
        } else if (ch >= 0xD800 && ch <= 0xDFFF) {
            // Unpaired surrogate: skip rather than inject garbage.
            continue;
        } else {
            if (!SendUnicodeEvent(ch, false)) {
                return fail(Tr(L"无法模拟文本输入（SendInput 被系统拒绝）"));
            }
            if (!SendUnicodeEvent(ch, true)) {
                return fail(Tr(L"无法模拟文本输入（SendInput 被系统拒绝）"));
            }
        }
        WaitInterruptible(stopEvent, kTextCharDelayMs);
    }
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// Utilities
// ---------------------------------------------------------------------------
int ClampInt(long long value, int lo, int hi) {
    if (lo > hi) {
        std::swap(lo, hi);
    }
    if (value < static_cast<long long>(lo)) {
        return lo;
    }
    if (value > static_cast<long long>(hi)) {
        return hi;
    }
    return static_cast<int>(value);
}

std::wstring TrimWhitespace(const std::wstring& text) {
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && IsSpaceChar(text[begin])) {
        ++begin;
    }
    while (end > begin && IsSpaceChar(text[end - 1])) {
        --end;
    }
    return text.substr(begin, end - begin);
}

bool TryParseInt(const std::wstring& text, int& out) {
    const std::wstring s = TrimWhitespace(text);
    if (s.empty()) {
        return false;
    }
    size_t i = 0;
    bool negative = false;
    if (s[0] == L'-') {
        negative = true;
        i = 1;
    } else if (s[0] == L'+') {
        i = 1;
    }
    if (i >= s.size()) {
        return false;
    }
    long long value = 0;
    for (; i < s.size(); ++i) {
        if (s[i] < L'0' || s[i] > L'9') {
            return false;
        }
        value = value * 10 + (s[i] - L'0');
        if (value > 2147483648LL) {
            value = 2147483648LL; // Saturate; caller clamps.
        }
    }
    if (negative) {
        value = -value;
    }
    out = ClampInt(value, (-2147483647 - 1), 2147483647);
    return true;
}

std::wstring FormatInt(int value) {
    return std::to_wstring(value);
}

// ---------------------------------------------------------------------------
// Step metadata
// ---------------------------------------------------------------------------
const wchar_t* StepTypeName(StepType type) {
    switch (type) {
        case StepType::LeftClick:
            return Tr(L"左键单击");
        case StepType::DoubleClick:
            return Tr(L"左键双击");
        case StepType::RightClick:
            return Tr(L"右键单击");
        case StepType::Move:
            return Tr(L"移动鼠标");
        case StepType::KeyPress:
            return Tr(L"键盘按键");
        case StepType::TextInput:
            return Tr(L"输入文本");
        case StepType::Delay:
            return Tr(L"延时");
        default:
            return Tr(L"未知步骤");
    }
}

bool IsValidStepType(int value) {
    return value >= 0 && value < kStepTypeCount;
}

bool StepUsesCoords(StepType type) {
    return type == StepType::LeftClick || type == StepType::DoubleClick || type == StepType::RightClick ||
           type == StepType::Move;
}

std::wstring ChooseDefaultKey(int variant) {
    static const wchar_t* const kDefaults[] = {L"Enter", L"Ctrl+C", L"Space"};
    const int count = static_cast<int>(sizeof(kDefaults) / sizeof(kDefaults[0]));
    int index = variant % count;
    if (index < 0) {
        index += count;
    }
    return kDefaults[index];
}

// ---------------------------------------------------------------------------
// Key combination parsing
// ---------------------------------------------------------------------------
bool ParseKeyCombo(const std::wstring& input, KeyCombo& out, std::wstring* error) {
    auto fail = [&](const std::wstring& message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    const std::wstring s = TrimWhitespace(input);
    if (s.empty()) {
        return fail(Tr(L"按键不能为空"));
    }

    std::vector<std::wstring> tokens;
    std::wstring current;
    for (wchar_t ch : s) {
        if (ch == L'+') {
            tokens.push_back(current);
            current.clear();
        } else {
            current.push_back(ch);
        }
    }
    tokens.push_back(current);

    std::wstring keyToken;
    std::vector<std::wstring> modTokens;
    if (tokens.back().empty()) {
        // Trailing '+' means the user wants the plus key itself ("Ctrl++" / "+").
        keyToken = L"+";
        tokens.pop_back();
        if (!tokens.empty() && tokens.back().empty()) {
            tokens.pop_back();
        }
        modTokens = tokens;
    } else {
        keyToken = tokens.back();
        tokens.pop_back();
        modTokens = tokens;
    }

    KeyCombo combo{};
    for (const std::wstring& raw : modTokens) {
        const std::wstring token = ToLowerAscii(TrimWhitespace(raw));
        if (token.empty()) {
            return fail(Tr(L"组合键格式有误，请使用“Ctrl+Shift+C”这样的写法"));
        }
        if (token == L"ctrl" || token == L"control" || token == L"ctl") {
            combo.ctrl = true;
        } else if (token == L"alt") {
            combo.alt = true;
        } else if (token == L"shift") {
            combo.shift = true;
        } else if (IsModifierToken(token)) {
            combo.win = true;
        } else {
            return fail(FormatTr(L"无法识别的修饰键“%ls”。修饰键仅支持 Ctrl、Alt、Shift、Win，且需放在主键之前",
                                 TrimWhitespace(raw).c_str()));
        }
    }

    const std::wstring key = TrimWhitespace(keyToken);
    if (key.empty()) {
        return fail(Tr(L"缺少主键：修饰键后需要跟上要按下的键，例如 Ctrl+C"));
    }
    const std::wstring lowerKey = ToLowerAscii(key);

    auto resolveChar = [&](wchar_t ch) -> bool {
        if (ch >= L'a' && ch <= L'z') {
            combo.vk = static_cast<WORD>(towupper(ch));
            combo.keyName.assign(1, static_cast<wchar_t>(towupper(ch)));
            return true;
        }
        if (ch >= L'A' && ch <= L'Z') {
            combo.vk = static_cast<WORD>(ch);
            combo.keyName.assign(1, ch);
            return true;
        }
        if (ch >= L'0' && ch <= L'9') {
            combo.vk = static_cast<WORD>(ch);
            combo.keyName.assign(1, ch);
            return true;
        }
        if (ch < 0x20 || ch > 0x7E) {
            return fail(FormatTr(L"“%ls”不是可模拟的按键；中文或其他文字请使用“输入文本”步骤", std::wstring(1, ch).c_str()));
        }
        const SHORT scan = VkKeyScanW(ch);
        if (scan == -1) {
            return fail(FormatTr(L"当前键盘布局无法输入字符“%ls”", std::wstring(1, ch).c_str()));
        }
        combo.vk = LOBYTE(scan);
        const BYTE state = HIBYTE(scan);
        if (state & 1) {
            combo.shift = true;
        }
        if ((state & 6) == 6) {
            combo.ctrl = true;
            combo.alt = true;
        } else if (state & 2) {
            combo.ctrl = true;
        } else if (state & 4) {
            combo.alt = true;
        }
        if (ch == L'+') {
            combo.keyName = L"Plus";
        } else {
            combo.keyName.assign(1, ch);
        }
        return true;
    };

    // Function keys F1..F24
    if (lowerKey.size() >= 2 && lowerKey.size() <= 3 && lowerKey[0] == L'f') {
        bool digits = true;
        int number = 0;
        for (size_t i = 1; i < lowerKey.size(); ++i) {
            if (lowerKey[i] < L'0' || lowerKey[i] > L'9') {
                digits = false;
                break;
            }
            number = number * 10 + (lowerKey[i] - L'0');
        }
        if (digits && number >= 1 && number <= 24) {
            combo.vk = static_cast<WORD>(VK_F1 + number - 1);
            combo.keyName = L"F" + std::to_wstring(number);
            out = combo;
            return true;
        }
    }

    for (const NamedKey& named : kNamedKeys) {
        if (lowerKey != named.alias) {
            continue;
        }
        if (named.symbol != 0) {
            if (!resolveChar(named.symbol)) {
                return false;
            }
        } else {
            combo.vk = named.vk;
            combo.extended = named.extended;
            combo.keyName = named.display;
        }
        out = combo;
        return true;
    }

    if (IsModifierToken(lowerKey)) {
        return fail(FormatTr(L"缺少主键：“%ls”是修饰键，需要与其他键组合，例如 Ctrl+C", key.c_str()));
    }

    if (key.size() == 1) {
        if (!resolveChar(key[0])) {
            return false;
        }
        out = combo;
        return true;
    }

    return fail(FormatTr(L"无法识别的按键“%ls”。可填写 Enter、Space、F1–F24、方向键，或 Ctrl+C 形式的组合键",
                         key.c_str()));
}

std::wstring KeyComboDisplay(const KeyCombo& combo) {
    std::wstring out;
    auto append = [&out](const wchar_t* part) {
        if (!out.empty()) {
            out += L" + ";
        }
        out += part;
    };
    if (combo.ctrl) {
        append(L"Ctrl");
    }
    if (combo.alt) {
        append(L"Alt");
    }
    if (combo.shift) {
        append(L"Shift");
    }
    if (combo.win) {
        append(L"Win");
    }
    append(combo.keyName.c_str());
    return out;
}

std::wstring ParseKeyDisplay(const std::wstring& input) {
    KeyCombo combo{};
    if (ParseKeyCombo(input, combo, nullptr)) {
        return KeyComboDisplay(combo);
    }
    const std::wstring trimmed = TrimWhitespace(input);
    return trimmed.empty() ? Tr(L"未填写") : trimmed;
}

// ---------------------------------------------------------------------------
// Validation & display helpers
// ---------------------------------------------------------------------------
bool ValidateStepFields(const Step& step, std::wstring* error) {
    if (!IsValidStepType(static_cast<int>(step.type))) {
        if (error) {
            *error = Tr(L"步骤类型无效");
        }
        return false;
    }
    if (StepUsesCoords(step.type)) {
        if (step.x < -kMaxCoordAbs || step.x > kMaxCoordAbs || step.y < -kMaxCoordAbs ||
            step.y > kMaxCoordAbs) {
            if (error) {
                *error = FormatTr(L"坐标超出允许范围（±%d）", kMaxCoordAbs);
            }
            return false;
        }
    }
    if (step.type == StepType::KeyPress) {
        KeyCombo combo{};
        std::wstring keyError;
        if (!ParseKeyCombo(step.key, combo, &keyError)) {
            if (error) {
                *error = FormatTr(L"按键格式无效，%ls", keyError.c_str());
            }
            return false;
        }
    }
    return true;
}

bool ValidateSequence(const std::vector<Step>& steps, std::wstring* error) {
    int enabledCount = 0;
    for (size_t i = 0; i < steps.size(); ++i) {
        const Step& step = steps[i];
        if (!step.enabled) {
            continue;
        }
        ++enabledCount;
        std::wstring detail;
        if (!ValidateStepFields(step, &detail)) {
            if (error) {
                *error = FormatTr(L"第 %d 步：%ls。", static_cast<int>(i + 1), detail.c_str());
            }
            return false;
        }
    }
    if (enabledCount == 0) {
        if (error) {
            *error = Tr(L"至少需要启用一个步骤才能开始运行。");
        }
        return false;
    }
    return true;
}

std::wstring FormatStepParameter(const Step& step) {
    switch (step.type) {
        case StepType::LeftClick:
        case StepType::DoubleClick:
        case StepType::RightClick:
        case StepType::Move:
            return L"(" + FormatInt(step.x) + L", " + FormatInt(step.y) + L")";
        case StepType::KeyPress: {
            const std::wstring trimmed = TrimWhitespace(step.key);
            if (trimmed.empty()) {
                return L"未填写";
            }
            KeyCombo combo{};
            if (ParseKeyCombo(trimmed, combo, nullptr)) {
                return KeyComboDisplay(combo);
            }
            return FormatTr(L"%ls（无效）", trimmed.c_str());
        }
        case StepType::TextInput: {
            const std::wstring clean = SanitizeSingleLine(TrimWhitespace(step.text), 80);
            if (clean.empty()) {
                return Tr(L"（空）");
            }
            return L"“" + Ellipsize(clean, 36) + L"”";
        }
        case StepType::Delay:
            return FormatTr(L"等待 %d ms", step.durationMs);
        default:
            return L"";
    }
}

std::wstring FormatStepWait(const Step& step) {
    if (step.type == StepType::Delay || step.waitAfterMs <= 0) {
        return L"—";
    }
    return FormatInt(step.waitAfterMs) + L" ms";
}

std::wstring FormatStepPreview(const Step& step) {
    std::wstring body;
    switch (step.type) {
        case StepType::LeftClick:
            body = FormatTr(L"移动鼠标到 (%d, %d)，单击鼠标左键", step.x, step.y);
            break;
        case StepType::DoubleClick:
            body = FormatTr(L"移动鼠标到 (%d, %d)，双击鼠标左键", step.x, step.y);
            break;
        case StepType::RightClick:
            body = FormatTr(L"移动鼠标到 (%d, %d)，单击鼠标右键", step.x, step.y);
            break;
        case StepType::Move:
            body = FormatTr(L"移动鼠标到 (%d, %d)", step.x, step.y);
            break;
        case StepType::KeyPress: {
            KeyCombo combo{};
            std::wstring keyError;
            if (ParseKeyCombo(step.key, combo, &keyError)) {
                body = FormatTr(L"按下 %ls（按住约 %d ms）", KeyComboDisplay(combo).c_str(), kKeyHoldMs);
            } else if (TrimWhitespace(step.key).empty()) {
                body = Tr(L"尚未填写按键，请填写按键或组合键");
            } else {
                body = FormatTr(L"按键格式无效：%ls", keyError.c_str());
            }
            break;
        }
        case StepType::TextInput: {
            const std::wstring clean = SanitizeSingleLine(TrimWhitespace(step.text), 80);
            if (clean.empty()) {
                body = Tr(L"输入文本（内容为空）");
            } else {
                body = FormatTr(L"输入文本 “%ls” 到当前焦点窗口", Ellipsize(clean, 24).c_str());
            }
            break;
        }
        case StepType::Delay:
            body = FormatTr(L"等待 %d ms", step.durationMs);
            break;
        default:
            body = Tr(L"未知步骤");
            break;
    }

    if (step.type != StepType::Delay) {
        if (step.waitAfterMs > 0) {
            body += FormatTr(L"，完成后等待 %d ms", step.waitAfterMs);
        } else {
            body += Tr(L"，完成后不等待");
        }
    }
    return body;
}

// ---------------------------------------------------------------------------
// Execution
// ---------------------------------------------------------------------------
bool WaitInterruptible(HANDLE stopEvent, int ms) {
    if (stopEvent == nullptr) {
        if (ms > 0) {
            Sleep(static_cast<DWORD>(ms));
        }
        return true;
    }
    if (ms <= 0) {
        return WaitForSingleObject(stopEvent, 0) == WAIT_TIMEOUT;
    }
    return WaitForSingleObject(stopEvent, static_cast<DWORD>(ms)) == WAIT_TIMEOUT;
}

bool ExecuteStep(const Step& step, HANDLE stopEvent, std::wstring* error) {
    switch (step.type) {
        case StepType::LeftClick:
            return PerformClick(step.x, step.y, MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP, 12, stopEvent, error);
        case StepType::DoubleClick:
            return PerformDoubleClick(step.x, step.y, stopEvent, error);
        case StepType::RightClick:
            return PerformClick(step.x, step.y, MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_RIGHTUP, 12, stopEvent, error);
        case StepType::Move:
            return MoveCursorAbsolute(step.x, step.y, error);
        case StepType::KeyPress: {
            KeyCombo combo{};
            std::wstring keyError;
            if (!ParseKeyCombo(step.key, combo, &keyError)) {
                if (error) {
                    *error = FormatTr(L"按键格式无效，%ls", keyError.c_str());
                }
                return false;
            }
            return PerformKeyCombo(combo, stopEvent, error);
        }
        case StepType::TextInput:
            return PerformTextInput(step.text, stopEvent, error);
        case StepType::Delay:
            WaitInterruptible(stopEvent, step.durationMs);
            return true;
        default:
            if (error) {
                *error = Tr(L"未知的步骤类型");
            }
            return false;
    }
}

ExecResult RunSequence(const std::vector<StepSnapshot>& steps, const LoopSettings& settings, HANDLE stopEvent,
                       const std::function<void(const ProgressInfo&)>& onProgress, std::wstring* error) {
    if (steps.empty()) {
        if (error) {
            *error = Tr(L"没有可执行的步骤");
        }
        return ExecResult::Failed;
    }

    TimerResolution timerResolution;

    if (settings.startDelayMs > 0) {
        if (!WaitInterruptible(stopEvent, settings.startDelayMs)) {
            return ExecResult::Stopped;
        }
    }

    for (int round = 1; settings.loopCount <= 0 || round <= settings.loopCount; ++round) {
        for (size_t i = 0; i < steps.size(); ++i) {
            if (!WaitInterruptible(stopEvent, 0)) {
                return ExecResult::Stopped;
            }
            if (onProgress) {
                onProgress(ProgressInfo{round, static_cast<int>(i), static_cast<int>(steps.size()),
                                        steps[i].originalIndex});
            }
            if (!ExecuteStep(steps[i].step, stopEvent, error)) {
                return ExecResult::Failed;
            }
            if (!WaitInterruptible(stopEvent, 0)) {
                return ExecResult::Stopped;
            }
            if (steps[i].step.type != StepType::Delay && steps[i].step.waitAfterMs > 0) {
                if (!WaitInterruptible(stopEvent, steps[i].step.waitAfterMs)) {
                    return ExecResult::Stopped;
                }
            }
        }

        const bool moreRounds = (settings.loopCount <= 0) || (round < settings.loopCount);
        if (moreRounds && settings.loopIntervalMs > 0) {
            if (!WaitInterruptible(stopEvent, settings.loopIntervalMs)) {
                return ExecResult::Stopped;
            }
        }
    }
    return ExecResult::Completed;
}

}  // namespace clickflow
