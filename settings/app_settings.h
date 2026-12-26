#pragma once

#include <array>
#include <climits>
#include <string>
#include <vector>

namespace core {

enum class OrganizeMode : int {
    Default = 0,
    CustomRules = 1,
    CustomPartition = 2,
};

constexpr int kFileKindCount = 9;

// User-visible, persisted application settings. Pure data: no I/O, no UI.
struct AppSettings {
    int configRevision = 2;
    bool autoStart = true;
    bool showDesktopWidget = true;
    // Saved home panel top-left in physical screen pixels (INT_MIN = use default top-right).
    int homeX = INT_MIN;
    int homeY = INT_MIN;
    bool autoOrganize = true;
    bool autoExpandOnHover = false;
    int organizeMode = static_cast<int>(OrganizeMode::Default);
    std::array<bool, kFileKindCount> typeRules = { true, true, true, true, false, false, false, false, true };

    bool eyeCareEnabled = true;
    bool nightModeEnabled = false;
    int brightness = 70;
    bool restReminderEnabled = true;
    int restIntervalMinutes = 45;
    bool restoreEyeOnStart = true;

    std::wstring screenshotHotkey = L"Ctrl+Alt+Z";
    bool screenshotSaveEnabled = false;
    std::wstring screenshotDir;

    // File search: default result view (0 list, 1 small icons, 2 large icons),
    // number of rows transferred per scroll page, hidden/system omission toggle
    // and an optional custom index database directory (empty = default).
    int searchDefaultView = 0;
    int searchMaxResults = 5000;
    // Default index scope: junk paths (recycle bin, Windows component/temp stores,
    // per-user temp) are always filtered, and hidden/system-attribute entries are
    // excluded unless the user turns this off.
    bool searchExcludeHiddenSystem = true;
    std::wstring searchIndexDir;
    bool searchHistoryEnabled = true;
    std::vector<std::wstring> searchHistory; // newest first, capped by UI

    // Category management display preferences: whether empty cards are shown,
    // whether files matching no category are collected into an extra "其他" card,
    // and card ordering (0 default/creation order, 1 by name, 2 by file count).
    bool categoryShowEmpty = false;
    bool categoryShowUnclassifiedAsOther = false;
    int categorySortMode = 0;

    std::wstring language = L"简体中文";
    std::wstring theme = L"深色玻璃";
};

std::wstring serializeSettings(const AppSettings& settings);
AppSettings parseSettings(const std::wstring& text);

} // namespace core