#include "input/hotkey_spec.h"

#include <cwctype>
#include <vector>

namespace core {

namespace {

std::wstring trim(const std::wstring& value)
{
    std::size_t begin = 0;
    std::size_t end = value.size();
    while (begin < end && std::iswspace(value[begin])) {
        ++begin;
    }
    while (end > begin && std::iswspace(value[end - 1])) {
        --end;
    }
    return value.substr(begin, end - begin);
}

std::wstring lower(const std::wstring& value)
{
    std::wstring out = value;
    for (wchar_t& ch : out) {
        ch = static_cast<wchar_t>(std::towlower(ch));
    }
    return out;
}

unsigned int parseKeyToken(const std::wstring& token)
{
    if (token.size() == 1) {
        const wchar_t ch = static_cast<wchar_t>(std::towupper(token[0]));
        if ((ch >= L'A' && ch <= L'Z') || (ch >= L'0' && ch <= L'9')) {
            return static_cast<unsigned int>(ch);
        }
    }
    if (token.size() >= 2 && token[0] == L'f') {
        bool digits = true;
        for (std::size_t i = 1; i < token.size(); ++i) {
            if (!std::iswdigit(token[i])) {
                digits = false;
                break;
            }
        }
        if (digits) {
            const int number = std::stoi(token.substr(1));
            if (number >= 1 && number <= 12) {
                return static_cast<unsigned int>(0x70 + number - 1);
            }
        }
    }
    if (token == L"space") {
        return 0x20U;
    }
    if (token == L"tab") {
        return 0x09U;
    }
    if (token == L"esc" || token == L"escape") {
        return 0x1BU;
    }
    if (token == L"printscreen" || token == L"prtsc") {
        return 0x2CU;
    }
    return 0;
}

} // namespace

HotkeySpec parseHotkey(const std::wstring& text)
{
    HotkeySpec spec;
    std::vector<std::wstring> tokens;
    std::wstring current;
    for (wchar_t ch : text) {
        if (ch == L'+') {
            tokens.push_back(trim(current));
            current.clear();
        } else {
            current.push_back(ch);
        }
    }
    tokens.push_back(trim(current));

    unsigned int modifiers = 0;
    unsigned int key = 0;
    for (const std::wstring& raw : tokens) {
        const std::wstring token = lower(raw);
        if (token.empty()) {
            continue;
        }
        if (token == L"ctrl" || token == L"control") {
            modifiers |= kHotkeyCtrl;
        } else if (token == L"alt") {
            modifiers |= kHotkeyAlt;
        } else if (token == L"shift") {
            modifiers |= kHotkeyShift;
        } else if (token == L"win" || token == L"windows") {
            modifiers |= kHotkeyWin;
        } else {
            const unsigned int parsed = parseKeyToken(token);
            if (parsed == 0 || key != 0) {
                return spec;
            }
            key = parsed;
        }
    }

    if (modifiers == 0 || key == 0) {
        return spec;
    }
    spec.modifiers = modifiers;
    spec.virtualKey = key;
    spec.valid = true;
    return spec;
}

} // namespace core