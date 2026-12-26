#include "settings/app_settings.h"

#include <algorithm>
#include <cwchar>
#include <sstream>
#include <vector>

namespace core {

namespace {

std::wstring escapeText(const std::wstring& value)
{
    std::wstring out;
    out.reserve(value.size());
    for (wchar_t ch : value) {
        switch (ch) {
        case L'\\':
            out += L"\\\\";
            break;
        case L'\n':
            out += L"\\n";
            break;
        case L'\r':
            out += L"\\r";
            break;
        default:
            out.push_back(ch);
            break;
        }
    }
    return out;
}

std::wstring unescapeText(const std::wstring& value)
{
    std::wstring out;
    out.reserve(value.size());
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] == L'\\' && i + 1 < value.size()) {
            const wchar_t next = value[++i];
            if (next == L'n') {
                out.push_back(L'\n');
            } else if (next == L'r') {
                out.push_back(L'\r');
            } else {
                out.push_back(next);
            }
        } else {
            out.push_back(value[i]);
        }
    }
    return out;
}

bool toBool(const std::wstring& value)
{
    return value == L"1" || value == L"true" || value == L"True";
}

int toInt(const std::wstring& value, int fallback)
{
    try {
        return std::stoi(value);
    } catch (...) {
        return fallback;
    }
}

std::wstring boolText(bool value)
{
    return value ? L"1" : L"0";
}

std::wstring normalizeScreenshotHotkey(const std::wstring& value)
{
    // The settings UI fixes Ctrl+Alt and only allows choosing the final letter.
    // Migrate the legacy default and any free-form historical value to that form.
    if (_wcsicmp(value.c_str(), L"Ctrl+Shift+A") == 0) {
        return L"Ctrl+Alt+Z";
    }
    for (auto it = value.rbegin(); it != value.rend(); ++it) {
        wchar_t ch = *it;
        if (ch >= L'a' && ch <= L'z') {
            ch = static_cast<wchar_t>(ch - L'a' + L'A');
        }
        if (ch >= L'A' && ch <= L'Z') {
            return std::wstring(L"Ctrl+Alt+") + ch;
        }
    }
    return L"Ctrl+Alt+Z";
}

} // namespace

std::wstring serializeSettings(const AppSettings& s)
{
    std::wstring out;
    auto line = [&out](const wchar_t* key, const std::wstring& value) {
        out += key;
        out.push_back(L'=');
        out += escapeText(value);
        out.push_back(L'\n');
    };
    line(L"configRevision", std::to_wstring(s.configRevision));
    line(L"autoStart", boolText(s.autoStart));
    line(L"showDesktopWidget", boolText(s.showDesktopWidget));
    line(L"homeX", std::to_wstring(s.homeX));
    line(L"homeY", std::to_wstring(s.homeY));
    line(L"autoOrganize", boolText(s.autoOrganize));
    line(L"autoExpandOnHover", boolText(s.autoExpandOnHover));
    line(L"organizeMode", std::to_wstring(s.organizeMode));
    std::wstring rules;
    for (int i = 0; i < kFileKindCount; ++i) {
        rules.push_back(s.typeRules[static_cast<std::size_t>(i)] ? L'1' : L'0');
    }
    line(L"typeRules", rules);
    line(L"eyeCareEnabled", boolText(s.eyeCareEnabled));
    line(L"nightModeEnabled", boolText(s.nightModeEnabled));
    line(L"brightness", std::to_wstring(s.brightness));
    line(L"restReminderEnabled", boolText(s.restReminderEnabled));
    line(L"restIntervalMinutes", std::to_wstring(s.restIntervalMinutes));
    line(L"restoreEyeOnStart", boolText(s.restoreEyeOnStart));
    line(L"screenshotHotkey", s.screenshotHotkey);
    line(L"screenshotSaveEnabled", boolText(s.screenshotSaveEnabled));
    line(L"screenshotDir", s.screenshotDir);
    line(L"searchDefaultView", std::to_wstring(s.searchDefaultView));
    line(L"searchMaxResults", std::to_wstring(s.searchMaxResults));
    line(L"searchExcludeHiddenSystem", boolText(s.searchExcludeHiddenSystem));
    line(L"searchIndexDir", s.searchIndexDir);
    std::wstring history;
    for (std::size_t i = 0; i < s.searchHistory.size(); ++i) {
        if (i > 0) {
            history.push_back(L'\n');
        }
        history += s.searchHistory[i];
    }
    line(L"searchHistoryEnabled", boolText(s.searchHistoryEnabled));
    line(L"searchHistory", history);
    line(L"categoryShowEmpty", boolText(s.categoryShowEmpty));
    line(L"categoryShowUnclassifiedAsOther", boolText(s.categoryShowUnclassifiedAsOther));
    line(L"categorySortMode", std::to_wstring(s.categorySortMode));
    line(L"language", s.language);
    line(L"theme", s.theme);
    return out;
}

AppSettings parseSettings(const std::wstring& text)
{
    AppSettings s;
    s.configRevision = 1; // files written before the revision field are migrated on load
    std::wistringstream stream(text);
    std::wstring row;
    while (std::getline(stream, row)) {
        if (!row.empty() && row.back() == L'\r') {
            row.pop_back();
        }
        const std::size_t eq = row.find(L'=');
        if (eq == std::wstring::npos) {
            continue;
        }
        const std::wstring key = row.substr(0, eq);
        const std::wstring value = unescapeText(row.substr(eq + 1));
        if (key == L"configRevision") {
            s.configRevision = toInt(value, 1);
        } else if (key == L"autoStart") {
            s.autoStart = toBool(value);
        } else if (key == L"showDesktopWidget") {
            s.showDesktopWidget = toBool(value);
        } else if (key == L"homeX") {
            s.homeX = toInt(value, INT_MIN);
        } else if (key == L"homeY") {
            s.homeY = toInt(value, INT_MIN);
        } else if (key == L"autoOrganize") {
            s.autoOrganize = toBool(value);
        } else if (key == L"autoExpandOnHover") {
            s.autoExpandOnHover = toBool(value);
        } else if (key == L"organizeMode") {
            s.organizeMode = std::clamp(toInt(value, 0), 0, 2);
        } else if (key == L"typeRules") {
            for (int i = 0; i < kFileKindCount && static_cast<std::size_t>(i) < value.size(); ++i) {
                s.typeRules[static_cast<std::size_t>(i)] = value[static_cast<std::size_t>(i)] == L'1';
            }
        } else if (key == L"eyeCareEnabled") {
            s.eyeCareEnabled = toBool(value);
        } else if (key == L"nightModeEnabled") {
            s.nightModeEnabled = toBool(value);
        } else if (key == L"brightness") {
            s.brightness = std::clamp(toInt(value, 70), 20, 100);
        } else if (key == L"restReminderEnabled") {
            s.restReminderEnabled = toBool(value);
        } else if (key == L"restIntervalMinutes") {
            s.restIntervalMinutes = std::clamp(toInt(value, 45), 15, 240);
        } else if (key == L"restoreEyeOnStart") {
            s.restoreEyeOnStart = toBool(value);
        } else if (key == L"screenshotHotkey") {
            s.screenshotHotkey = normalizeScreenshotHotkey(value);
        } else if (key == L"screenshotSaveEnabled") {
            s.screenshotSaveEnabled = toBool(value);
        } else if (key == L"screenshotDir") {
            s.screenshotDir = value;
        } else if (key == L"searchDefaultView") {
            s.searchDefaultView = std::clamp(toInt(value, 0), 0, 2);
        } else if (key == L"searchMaxResults") {
            const int limit = toInt(value, 5000);
            s.searchMaxResults = limit <= 1000 ? 1000 : (limit <= 5000 ? 5000 : 10000);
        } else if (key == L"searchExcludeHiddenSystem") {
            s.searchExcludeHiddenSystem = toBool(value);
        } else if (key == L"searchIndexDir") {
            s.searchIndexDir = value;
        } else if (key == L"searchHistoryEnabled") {
            s.searchHistoryEnabled = toBool(value);
        } else if (key == L"searchHistory") {
            s.searchHistory.clear();
            std::size_t start = 0;
            while (start <= value.size()) {
                const std::size_t newline = value.find(L'\n', start);
                const std::wstring entry =
                    value.substr(start, newline == std::wstring::npos ? std::wstring::npos : newline - start);
                if (!entry.empty() && s.searchHistory.size() < 16) {
                    s.searchHistory.push_back(entry);
                }
                if (newline == std::wstring::npos) {
                    break;
                }
                start = newline + 1;
            }
        } else if (key == L"categoryShowEmpty") {
            s.categoryShowEmpty = toBool(value);
        } else if (key == L"categoryShowUnclassifiedAsOther") {
            s.categoryShowUnclassifiedAsOther = toBool(value);
        } else if (key == L"categorySortMode") {
            s.categorySortMode = std::clamp(toInt(value, 0), 0, 2);
        } else if (key == L"language") {
            s.language = value;
        } else if (key == L"theme") {
            s.theme = value;
        }
    }
    return s;
}

} // namespace core