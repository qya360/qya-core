#include "search/index_filter.h"

#include <cwctype>

namespace core {

namespace {

wchar_t lowerChar(wchar_t ch)
{
    if (ch >= L'A' && ch <= L'Z') {
        return static_cast<wchar_t>(ch - L'A' + L'a');
    }
    if (ch < 128) {
        return ch;
    }
    return static_cast<wchar_t>(std::towlower(ch));
}

struct Component {
    const wchar_t* data = nullptr;
    std::size_t length = 0;
};

bool equalsLower(const Component& component, const wchar_t* text, std::size_t textLength)
{
    if (component.length != textLength) {
        return false;
    }
    for (std::size_t i = 0; i < textLength; ++i) {
        if (lowerChar(component.data[i]) != lowerChar(text[i])) {
            return false;
        }
    }
    return true;
}

bool equalsLower(const Component& component, const wchar_t* text)
{
    std::size_t length = 0;
    while (text[length] != L'\0') {
        ++length;
    }
    return equalsLower(component, text, length);
}

// Splits a path after the drive/root prefix into slash-separated components.
std::size_t splitComponents(const wchar_t* path, std::size_t length, Component* out, std::size_t capacity)
{
    std::size_t start = 0;
    // Strip an optional drive prefix ("c:\") or leading navigation prefix.
    for (std::size_t i = 0; i < length && i < 8; ++i) {
        if (path[i] == L':') {
            start = i + 1;
            break;
        }
    }
    if (start == 0) {
        while (start < length && (path[start] == L'\\' || path[start] == L'/')) {
            ++start;
        }
    } else {
        while (start < length && (path[start] == L'\\' || path[start] == L'/')) {
            ++start;
        }
    }
    std::size_t count = 0;
    std::size_t i = start;
    while (i < length && count < capacity) {
        while (i < length && (path[i] == L'\\' || path[i] == L'/')) {
            ++i;
        }
        if (i >= length) {
            break;
        }
        const std::size_t begin = i;
        while (i < length && path[i] != L'\\' && path[i] != L'/') {
            ++i;
        }
        out[count++] = Component{ path + begin, i - begin };
    }
    return count;
}

bool startsWithComponents(const Component* components, std::size_t count, const wchar_t* const* expected,
                          std::size_t expectedCount)
{
    if (count < expectedCount) {
        return false;
    }
    for (std::size_t i = 0; i < expectedCount; ++i) {
        if (!equalsLower(components[i], expected[i])) {
            return false;
        }
    }
    return true;
}

bool matchesPrefixList(const Component* components, std::size_t count)
{
    static const wchar_t* const kTopLevel[] = {
        L"$recycle.bin",
        L"$rmmetadata",
        L"$extend",
        L"system volume information",
        L"$windows.~bt",
        L"$windows.~ws",
    };
    for (const wchar_t* name : kTopLevel) {
        if (count > 0 && equalsLower(components[0], name)) {
            return true;
        }
    }

    struct PrefixRule {
        std::size_t count;
        const wchar_t* parts[4];
    };
    static const PrefixRule kRules[] = {
        { 2, { L"windows", L"winsxs" } },
        { 2, { L"windows", L"servicing" } },
        { 2, { L"windows", L"installer" } },
        { 2, { L"windows", L"softwaredistribution" } },
        { 2, { L"windows", L"temp" } },
        { 2, { L"windows", L"prefetch" } },
        { 2, { L"windows", L"logs" } },
        { 2, { L"windows", L"livekernelreports" } },
        { 2, { L"windows", L"minidump" } },
        { 2, { L"windows", L"csc" } },
        { 2, { L"programdata", L"package cache" } },
        { 4, { L"programdata", L"microsoft", L"windows", L"wer" } },
        { 4, { L"programdata", L"microsoft", L"windows", L"defender" } },
    };
    for (const PrefixRule& rule : kRules) {
        const wchar_t* const* parts = rule.parts;
        if (startsWithComponents(components, count, parts, rule.count)) {
            return true;
        }
    }

    // users\<name>\appdata\local\temp and ...\crashdumps
    if (count >= 4 && equalsLower(components[0], L"users") && equalsLower(components[2], L"appdata") &&
        equalsLower(components[3], L"local")) {
        if (count >= 5) {
            const Component& leaf = components[4];
            if (equalsLower(leaf, L"temp") || equalsLower(leaf, L"crashdumps")) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

bool isExcludedJunkDirectoryPath(const wchar_t* lowerPath, std::size_t length)
{
    if (lowerPath == nullptr || length == 0) {
        return false;
    }
    Component components[64];
    const std::size_t count = splitComponents(lowerPath, length, components, 64);
    if (count == 0) {
        return false;
    }
    return matchesPrefixList(components, count);
}

bool isExcludedJunkFileName(const wchar_t* lowerName, std::size_t length)
{
    if (lowerName == nullptr || length == 0) {
        return false;
    }
    auto equals = [&](const wchar_t* text) {
        std::size_t n = 0;
        while (text[n] != L'\0') {
            ++n;
        }
        if (n != length) {
            return false;
        }
        for (std::size_t i = 0; i < n; ++i) {
            if (lowerChar(lowerName[i]) != lowerChar(text[i])) {
                return false;
            }
        }
        return true;
    };
    if (equals(L"thumbs.db") || equals(L"desktop.ini") || equals(L"hiberfil.sys") || equals(L"pagefile.sys") ||
        equals(L"swapfile.sys")) {
        return true;
    }
    if (length > 4) {
        const std::size_t tail = length - 4;
        if (lowerChar(lowerName[tail]) == L'.' && lowerChar(lowerName[tail + 1]) == L't' &&
            lowerChar(lowerName[tail + 2]) == L'm' && lowerChar(lowerName[tail + 3]) == L'p') {
            return true;
        }
    }
    return false;
}

} // namespace core