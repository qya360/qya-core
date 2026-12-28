#include "notes/items_store.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <sstream>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace core {

namespace {

constexpr wchar_t kFieldSep = L'\x1f';

std::wstring escapeField(const std::wstring& value)
{
    std::wstring out;
    out.reserve(value.size());
    for (wchar_t ch : value) {
        if (ch == L'\\') {
            out += L"\\\\";
        } else if (ch == L'\n') {
            out += L"\\n";
        } else if (ch == L'\r') {
            out += L"\\r";
        } else if (ch == kFieldSep) {
            out += L"\\f";
        } else {
            out.push_back(ch);
        }
    }
    return out;
}

std::wstring unescapeField(const std::wstring& value)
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
            } else if (next == L'f') {
                out.push_back(kFieldSep);
            } else {
                out.push_back(next);
            }
        } else {
            out.push_back(value[i]);
        }
    }
    return out;
}

std::vector<std::wstring> splitFields(const std::wstring& row)
{
    std::vector<std::wstring> fields;
    std::wstring current;
    for (wchar_t ch : row) {
        if (ch == kFieldSep) {
            fields.push_back(current);
            current.clear();
        } else {
            current.push_back(ch);
        }
    }
    fields.push_back(current);
    return fields;
}

int parseInt(const std::wstring& value, int fallback = 0)
{
    try {
        return std::stoi(value);
    } catch (...) {
        return fallback;
    }
}

std::int64_t parseInt64(const std::wstring& value)
{
    try {
        return std::stoll(value);
    } catch (...) {
        return 0;
    }
}

int daysInMonth(int year, int month)
{
    static const int days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (month == 2) {
        const bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
        return leap ? 29 : 28;
    }
    if (month < 1 || month > 12) {
        return 30;
    }
    return days[month - 1];
}

std::time_t dateEpoch(int date)
{
    int y = 0, m = 0, d = 0;
    splitDate(date, y, m, d);
    std::tm tm{};
    tm.tm_year = y - 1900;
    tm.tm_mon = m - 1;
    tm.tm_mday = d;
    tm.tm_isdst = -1;
    return std::mktime(&tm);
}

int dateFromEpoch(std::time_t t)
{
    std::tm tm{};
    localtime_s(&tm, &t);
    return makeDate(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
}

// ---------------------------------------------------------------- SQLite (winsqlite3.dll)
#ifdef _WIN32
using sqlite3 = void;
using sqlite3_stmt = void;
using Destructor = void (*)(void*);

struct SqliteApi {
    HMODULE module = nullptr;
    int (*open_v2)(const char*, sqlite3**, int, const char*) = nullptr;
    int (*close_v2)(sqlite3*) = nullptr;
    int (*exec)(sqlite3*, const char*, void*, void*, char**) = nullptr;
    const char* (*errmsg)(sqlite3*) = nullptr;
    int (*busy_timeout)(sqlite3*, int) = nullptr;
    int (*prepare_v2)(sqlite3*, const char*, int, sqlite3_stmt**, const char**) = nullptr;
    int (*bind_text16)(sqlite3_stmt*, int, const void*, int, Destructor) = nullptr;
    int (*bind_int)(sqlite3_stmt*, int, int) = nullptr;
    int (*bind_int64)(sqlite3_stmt*, int, long long) = nullptr;
    int (*step)(sqlite3_stmt*) = nullptr;
    const void* (*column_text16)(sqlite3_stmt*, int) = nullptr;
    int (*column_int)(sqlite3_stmt*, int) = nullptr;
    long long (*column_int64)(sqlite3_stmt*, int) = nullptr;
    int (*finalize)(sqlite3_stmt*) = nullptr;

    bool load()
    {
        if (module != nullptr) {
            return open_v2 != nullptr;
        }
        module = LoadLibraryW(L"winsqlite3.dll");
        if (module == nullptr) {
            module = LoadLibraryW(L"sqlite3.dll");
        }
        if (module == nullptr) {
            return false;
        }
        open_v2 = reinterpret_cast<decltype(open_v2)>(GetProcAddress(module, "sqlite3_open_v2"));
        close_v2 = reinterpret_cast<decltype(close_v2)>(GetProcAddress(module, "sqlite3_close_v2"));
        exec = reinterpret_cast<decltype(exec)>(GetProcAddress(module, "sqlite3_exec"));
        errmsg = reinterpret_cast<decltype(errmsg)>(GetProcAddress(module, "sqlite3_errmsg"));
        busy_timeout = reinterpret_cast<decltype(busy_timeout)>(GetProcAddress(module, "sqlite3_busy_timeout"));
        prepare_v2 = reinterpret_cast<decltype(prepare_v2)>(GetProcAddress(module, "sqlite3_prepare_v2"));
        bind_text16 = reinterpret_cast<decltype(bind_text16)>(GetProcAddress(module, "sqlite3_bind_text16"));
        bind_int = reinterpret_cast<decltype(bind_int)>(GetProcAddress(module, "sqlite3_bind_int"));
        bind_int64 = reinterpret_cast<decltype(bind_int64)>(GetProcAddress(module, "sqlite3_bind_int64"));
        step = reinterpret_cast<decltype(step)>(GetProcAddress(module, "sqlite3_step"));
        column_text16 = reinterpret_cast<decltype(column_text16)>(GetProcAddress(module, "sqlite3_column_text16"));
        column_int = reinterpret_cast<decltype(column_int)>(GetProcAddress(module, "sqlite3_column_int"));
        column_int64 = reinterpret_cast<decltype(column_int64)>(GetProcAddress(module, "sqlite3_column_int64"));
        finalize = reinterpret_cast<decltype(finalize)>(GetProcAddress(module, "sqlite3_finalize"));
        return open_v2 && close_v2 && exec && prepare_v2 && bind_text16 && bind_int && bind_int64 &&
               step && column_text16 && column_int && column_int64 && finalize;
    }
};

SqliteApi& sqliteApi()
{
    static SqliteApi api;
    static const bool loaded = api.load();
    (void)loaded;
    return api;
}

std::string utf8FromWide(const std::wstring& text)
{
    if (text.empty()) {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0,
                                         nullptr, nullptr);
    if (size <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

bool execSql(sqlite3* db, const char* sql)
{
    SqliteApi& api = sqliteApi();
    return db != nullptr && api.exec(db, sql, nullptr, nullptr, nullptr) == 0;
}

bool bindText(sqlite3_stmt* stmt, int index, const std::wstring& text)
{
    SqliteApi& api = sqliteApi();
    static const Destructor kTransient = reinterpret_cast<Destructor>(static_cast<intptr_t>(-1));
    return api.bind_text16(stmt, index, text.empty() ? L"" : text.c_str(),
                           static_cast<int>(text.size() * sizeof(wchar_t)), kTransient) == 0;
}

std::wstring columnText(sqlite3_stmt* stmt, int index)
{
    SqliteApi& api = sqliteApi();
    const void* ptr = api.column_text16(stmt, index);
    if (ptr == nullptr) {
        return {};
    }
    return std::wstring(static_cast<const wchar_t*>(ptr));
}

std::wstring trimWhitespace(const std::wstring& value)
{
    const std::size_t begin = value.find_first_not_of(L" \t\r\n");
    if (begin == std::wstring::npos) {
        return std::wstring();
    }
    const std::size_t end = value.find_last_not_of(L" \t\r\n");
    return value.substr(begin, end - begin + 1);
}

std::wstring encodeSubtasks(const std::vector<TodoSubtask>& subtasks)
{
    std::wstring out;
    for (const TodoSubtask& subtask : subtasks) {
        out += subtask.done ? L"1|" : L"0|";
        for (wchar_t ch : subtask.text) {
            out.push_back((ch == L'\n' || ch == L'\r') ? L' ' : ch);
        }
        out.push_back(L'\n');
    }
    return out;
}

std::vector<TodoSubtask> decodeSubtasks(const std::wstring& text)
{
    std::vector<TodoSubtask> subtasks;
    std::wistringstream stream(text);
    std::wstring line;
    while (std::getline(stream, line)) {
        if (line.empty()) {
            continue;
        }
        TodoSubtask subtask;
        if (line.size() >= 2 && line[1] == L'|' && (line[0] == L'0' || line[0] == L'1')) {
            subtask.done = line[0] == L'1';
            subtask.text = line.substr(2);
        } else {
            subtask.text = line;
        }
        if (!subtask.text.empty()) {
            subtasks.push_back(std::move(subtask));
        }
    }
    return subtasks;
}

bool ensureSchema(sqlite3* db)
{
    static const char* kSchema =
        "CREATE TABLE IF NOT EXISTS settings("
        "  key TEXT PRIMARY KEY, value TEXT NOT NULL DEFAULT '');"
        "CREATE TABLE IF NOT EXISTS todos("
        "  id INTEGER PRIMARY KEY, title TEXT NOT NULL, detail TEXT NOT NULL DEFAULT '',"
        "  done INTEGER NOT NULL DEFAULT 0, important INTEGER NOT NULL DEFAULT 0,"
        "  due_date INTEGER NOT NULL DEFAULT 0, repeat_rule INTEGER NOT NULL DEFAULT 0,"
        "  reminder TEXT NOT NULL DEFAULT '', list_name TEXT NOT NULL DEFAULT '',"
        "  created_at INTEGER NOT NULL DEFAULT 0, completed_at INTEGER NOT NULL DEFAULT 0,"
        "  deleted_at INTEGER NOT NULL DEFAULT 0, reminded_for TEXT NOT NULL DEFAULT '',"
        "  subtasks TEXT NOT NULL DEFAULT '', tags TEXT NOT NULL DEFAULT '', pinned INTEGER NOT NULL DEFAULT 0,"
        "  repeat_interval INTEGER NOT NULL DEFAULT 1, repeat_end_date INTEGER NOT NULL DEFAULT 0,"
        "  remind_before INTEGER NOT NULL DEFAULT 0, repeat_weekdays INTEGER NOT NULL DEFAULT 0,"
        "  sort_order INTEGER NOT NULL DEFAULT 0, remind_every INTEGER NOT NULL DEFAULT 0);"
        "CREATE TABLE IF NOT EXISTS notes("
        "  id INTEGER PRIMARY KEY, title TEXT NOT NULL, body TEXT NOT NULL DEFAULT '',"
        "  color INTEGER NOT NULL DEFAULT 0, pinned INTEGER NOT NULL DEFAULT 0,"
        "  reminder_date INTEGER NOT NULL DEFAULT 0, reminder TEXT NOT NULL DEFAULT '',"
        "  created_at INTEGER NOT NULL DEFAULT 0, updated_at INTEGER NOT NULL DEFAULT 0,"
        "  deleted_at INTEGER NOT NULL DEFAULT 0, reminded_for TEXT NOT NULL DEFAULT '',"
        "  sticky INTEGER NOT NULL DEFAULT 0, sticky_x INTEGER NOT NULL DEFAULT 0,"
        "  sticky_y INTEGER NOT NULL DEFAULT 0, sticky_collapsed INTEGER NOT NULL DEFAULT 0,"
        "  sticky_sleep INTEGER NOT NULL DEFAULT 0, body_format TEXT NOT NULL DEFAULT '',"
        "  images TEXT NOT NULL DEFAULT '');"
        "CREATE TABLE IF NOT EXISTS notification_history("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT, created_at INTEGER NOT NULL DEFAULT 0,"
        "  title TEXT NOT NULL DEFAULT '', body TEXT NOT NULL DEFAULT '');";
    if (!execSql(db, kSchema)) {
        return false;
    }
    // Migration for databases created before subtasks/tags were added.
    execSql(db, "ALTER TABLE todos ADD COLUMN subtasks TEXT NOT NULL DEFAULT '';");
    execSql(db, "ALTER TABLE todos ADD COLUMN tags TEXT NOT NULL DEFAULT '';");
    execSql(db, "ALTER TABLE todos ADD COLUMN pinned INTEGER NOT NULL DEFAULT 0;");
    execSql(db, "ALTER TABLE todos ADD COLUMN repeat_interval INTEGER NOT NULL DEFAULT 1;");
    execSql(db, "ALTER TABLE todos ADD COLUMN repeat_end_date INTEGER NOT NULL DEFAULT 0;");
    execSql(db, "ALTER TABLE todos ADD COLUMN remind_before INTEGER NOT NULL DEFAULT 0;");
    execSql(db, "ALTER TABLE todos ADD COLUMN repeat_weekdays INTEGER NOT NULL DEFAULT 0;");
    execSql(db, "ALTER TABLE todos ADD COLUMN sort_order INTEGER NOT NULL DEFAULT 0;");
    execSql(db, "ALTER TABLE todos ADD COLUMN remind_every INTEGER NOT NULL DEFAULT 0;");
    execSql(db, "ALTER TABLE notes ADD COLUMN sticky INTEGER NOT NULL DEFAULT 0;");
    execSql(db, "ALTER TABLE notes ADD COLUMN sticky_x INTEGER NOT NULL DEFAULT 0;");
    execSql(db, "ALTER TABLE notes ADD COLUMN sticky_y INTEGER NOT NULL DEFAULT 0;");
    execSql(db, "ALTER TABLE notes ADD COLUMN sticky_collapsed INTEGER NOT NULL DEFAULT 0;");
    execSql(db, "ALTER TABLE notes ADD COLUMN sticky_sleep INTEGER NOT NULL DEFAULT 0;");
    execSql(db, "ALTER TABLE notes ADD COLUMN body_format TEXT NOT NULL DEFAULT '';");
    execSql(db, "ALTER TABLE notes ADD COLUMN images TEXT NOT NULL DEFAULT '';");
    return true;
}

sqlite3* openDb(const std::wstring& path)
{
    SqliteApi& api = sqliteApi();
    if (!api.load() || path.empty()) {
        return nullptr;
    }
    const std::string utf8 = utf8FromWide(path);
    sqlite3* db = nullptr;
    // READWRITE | CREATE | FULLMUTEX
    if (api.open_v2(utf8.c_str(), &db, 0x2 | 0x4 | 0x10000, nullptr) != 0) {
        if (db != nullptr) {
            api.close_v2(db);
        }
        return nullptr;
    }
    if (api.busy_timeout) {
        api.busy_timeout(db, 3000);
    }
    execSql(db, "PRAGMA foreign_keys=ON;");
    execSql(db, "PRAGMA journal_mode=WAL;");
    execSql(db, "PRAGMA synchronous=NORMAL;");
    if (!ensureSchema(db)) {
        api.close_v2(db);
        return nullptr;
    }
    return db;
}
#endif

} // namespace

// ---------------------------------------------------------------- date helpers
int makeDate(int year, int month, int day)
{
    return year * 10000 + month * 100 + day;
}

void splitDate(int date, int& year, int& month, int& day)
{
    year = date / 10000;
    month = (date / 100) % 100;
    day = date % 100;
}

int todayDate()
{
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    return makeDate(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
}

int addDays(int date, int days)
{
    if (date <= 0) {
        return 0;
    }
    const std::time_t epoch = dateEpoch(date);
    return dateFromEpoch(epoch + static_cast<std::time_t>(days) * 86400);
}

int nextRepeatDate(int date, TodoRepeat repeat, int interval, int weekdays)
{
    if (date <= 0) {
        return 0;
    }
    if (repeat == TodoRepeat::None) {
        return date;
    }
    if (repeat == TodoRepeat::Weekly && (weekdays & 0x7F) != 0) {
        for (int step = 1; step <= 7; ++step) {
            const int next = addDays(date, step);
            std::tm tm{};
            const std::time_t epoch = dateEpoch(next);
            localtime_s(&tm, &epoch);
            const int bit = (tm.tm_wday + 6) % 7;
            if ((weekdays & (1 << bit)) != 0) {
                return next;
            }
        }
        return addDays(date, 7);
    }
    if (repeat == TodoRepeat::Daily) {
        return addDays(date, 1);
    }
    if (repeat == TodoRepeat::CustomDays) {
        return addDays(date, std::max(1, interval));
    }
    if (repeat == TodoRepeat::Workdays) {
        int next = addDays(date, 1);
        for (int guard = 0; guard < 7; ++guard) {
            std::tm tm{};
            std::time_t epoch = dateEpoch(next);
            localtime_s(&tm, &epoch);
            if (tm.tm_wday != 0 && tm.tm_wday != 6) {
                return next;
            }
            next = addDays(next, 1);
        }
        return next;
    }
    if (repeat == TodoRepeat::Weekly) {
        return addDays(date, 7);
    }
    if (repeat == TodoRepeat::Biweekly) {
        return addDays(date, 14);
    }
    if (repeat == TodoRepeat::Monthly) {
        int y = 0, m = 0, d = 0;
        splitDate(date, y, m, d);
        ++m;
        if (m > 12) {
            m = 1;
            ++y;
        }
        d = std::min(d, daysInMonth(y, m));
        return makeDate(y, m, d);
    }
    if (repeat == TodoRepeat::MonthlyLast) {
        int y = 0, m = 0, d = 0;
        splitDate(date, y, m, d);
        (void)d;
        ++m;
        if (m > 12) {
            m = 1;
            ++y;
        }
        return makeDate(y, m, daysInMonth(y, m));
    }
    if (repeat == TodoRepeat::Yearly) {
        int y = 0, m = 0, d = 0;
        splitDate(date, y, m, d);
        ++y;
        d = std::min(d, daysInMonth(y, m));
        return makeDate(y, m, d);
    }
    return date;
}

std::wstring repeatLabel(TodoRepeat repeat, int interval, int weekdays)
{
    switch (repeat) {
    case TodoRepeat::Daily:
        return L"每天";
    case TodoRepeat::Weekly: {
        if ((weekdays & 0x7F) != 0) {
            static const wchar_t* const names[7] = { L"一", L"二", L"三", L"四", L"五", L"六", L"日" };
            std::wstring label = L"每周";
            bool first = true;
            for (int i = 0; i < 7; ++i) {
                if ((weekdays & (1 << i)) != 0) {
                    if (!first) {
                        label += L"、";
                    }
                    label += names[i];
                    first = false;
                }
            }
            return label;
        }
        return L"每周";
    }
    case TodoRepeat::CustomDays:
        return L"每" + std::to_wstring(std::max(1, interval)) + L"天";
    case TodoRepeat::Monthly:
        return L"每月";
    case TodoRepeat::Workdays:
        return L"工作日";
    case TodoRepeat::Biweekly:
        return L"每两周";
    case TodoRepeat::MonthlyLast:
        return L"每月最后一天";
    case TodoRepeat::Yearly:
        return L"每年";
    case TodoRepeat::None:
    default:
        return L"不重复";
    }
}

bool todoMatchesDate(const TodoItem& todo, int date)
{
    if (date <= 0) {
        return true;
    }
    if (todo.dueDate == 0) {
        return false;
    }
    if (todo.dueDate == date) {
        return true;
    }
    if (todo.repeat == TodoRepeat::None) {
        return false;
    }
    if (todo.repeatEndDate > 0 && date > todo.repeatEndDate) {
        return false;
    }
    if (date < todo.dueDate) {
        return false;
    }
    int y1 = 0, m1 = 0, d1 = 0;
    int y2 = 0, m2 = 0, d2 = 0;
    splitDate(todo.dueDate, y1, m1, d1);
    splitDate(date, y2, m2, d2);
    switch (todo.repeat) {
    case TodoRepeat::Daily:
        return true;
    case TodoRepeat::Workdays: {
        std::time_t epoch = dateEpoch(date);
        std::tm tm{};
        localtime_s(&tm, &epoch);
        return tm.tm_wday != 0 && tm.tm_wday != 6;
    }
    case TodoRepeat::Weekly: {
        if ((todo.repeatWeekdays & 0x7F) != 0) {
            std::tm tm{};
            const std::time_t epoch = dateEpoch(date);
            localtime_s(&tm, &epoch);
            const int bit = (tm.tm_wday + 6) % 7;
            return (todo.repeatWeekdays & (1 << bit)) != 0;
        }
        const double days = std::difftime(dateEpoch(date), dateEpoch(todo.dueDate)) / 86400.0;
        const int rounded = static_cast<int>(days + (days >= 0.0 ? 0.5 : -0.5));
        return rounded % 7 == 0;
    }
    case TodoRepeat::Monthly:
        return d1 == d2 && d2 <= daysInMonth(y2, m2);
    case TodoRepeat::Biweekly: {
        const double days = std::difftime(dateEpoch(date), dateEpoch(todo.dueDate)) / 86400.0;
        const int rounded = static_cast<int>(days + (days >= 0.0 ? 0.5 : -0.5));
        return rounded % 14 == 0;
    }
    case TodoRepeat::MonthlyLast:
        return d2 == daysInMonth(y2, m2);
    case TodoRepeat::Yearly:
        return m1 == m2 && d1 == d2;
    case TodoRepeat::CustomDays: {
        const double days = std::difftime(dateEpoch(date), dateEpoch(todo.dueDate)) / 86400.0;
        const int rounded = static_cast<int>(days + (days >= 0.0 ? 0.5 : -0.5));
        return rounded % std::max(1, todo.repeatInterval) == 0;
    }
    case TodoRepeat::None:
    default:
        return false;
    }
}

bool todoMatchesFilter(const TodoItem& todo, TodoFilter filter, int today)
{
    if (filter == TodoFilter::Trash) {
        return todo.deletedAt != 0;
    }
    if (todo.deletedAt != 0) {
        return false;
    }
    switch (filter) {
    case TodoFilter::Today:
        return !todo.done && todo.dueDate != 0 && todo.dueDate <= today;
    case TodoFilter::Upcoming:
        return !todo.done && todo.dueDate > today && todo.dueDate <= addDays(today, 7);
    case TodoFilter::Important:
        return !todo.done && todo.important;
    case TodoFilter::Done:
        return todo.done;
    case TodoFilter::All:
    default:
        return !todo.done;
    }
}

// ---------------------------------------------------------------- store
ItemsStore::ItemsStore() = default;

void ItemsStore::ensureNextIds()
{
    std::uint32_t maxId = 0;
    for (const auto& item : todos_) {
        maxId = std::max(maxId, item.id);
    }
    for (const auto& note : notes_) {
        maxId = std::max(maxId, note.id);
    }
    if (maxId + 1 > nextId_) {
        nextId_ = maxId + 1;
    }
}

void ItemsStore::setSetting(const std::wstring& key, const std::wstring& value)
{
#ifdef _WIN32
    sqlite3* db = openDb(databasePath_);
    if (db == nullptr) {
        return;
    }
    SqliteApi& api = sqliteApi();
    if (sqlite3_stmt* stmt = nullptr;
        api.prepare_v2(db, "INSERT INTO settings(key,value) VALUES(?,?) "
                           "ON CONFLICT(key) DO UPDATE SET value=excluded.value;",
                       -1, &stmt, nullptr) == 0 && stmt != nullptr) {
        bindText(stmt, 1, key);
        bindText(stmt, 2, value);
        api.step(stmt);
        api.finalize(stmt);
    }
    api.close_v2(db);
#else
    (void)key;
    (void)value;
#endif
}

std::wstring ItemsStore::setting(const std::wstring& key, const std::wstring& fallback) const
{
#ifdef _WIN32
    sqlite3* db = openDb(databasePath_);
    if (db == nullptr) {
        return fallback;
    }
    SqliteApi& api = sqliteApi();
    std::wstring result = fallback;
    if (sqlite3_stmt* stmt = nullptr;
        api.prepare_v2(db, "SELECT value FROM settings WHERE key=?;", -1, &stmt, nullptr) == 0 && stmt != nullptr) {
        bindText(stmt, 1, key);
        if (api.step(stmt) == 100) {
            result = columnText(stmt, 0);
        }
        api.finalize(stmt);
    }
    api.close_v2(db);
    return result;
#else
    (void)key;
    return fallback;
#endif
}

void ItemsStore::addNotificationHistory(const std::wstring& title, const std::wstring& body)
{
#ifdef _WIN32
    sqlite3* db = openDb(databasePath_);
    if (db == nullptr) {
        return;
    }
    SqliteApi& api = sqliteApi();
    if (sqlite3_stmt* stmt = nullptr;
        api.prepare_v2(db, "INSERT INTO notification_history(created_at,title,body) VALUES(?,?,?);", -1, &stmt,
                       nullptr) == 0 && stmt != nullptr) {
        api.bind_int64(stmt, 1, static_cast<std::int64_t>(std::time(nullptr)));
        bindText(stmt, 2, title);
        bindText(stmt, 3, body);
        api.step(stmt);
        api.finalize(stmt);
    }
    if (sqlite3_stmt* stmt = nullptr;
        api.prepare_v2(db, "DELETE FROM notification_history WHERE id NOT IN "
                           "(SELECT id FROM notification_history ORDER BY id DESC LIMIT 100);",
                       -1, &stmt, nullptr) == 0 && stmt != nullptr) {
        api.step(stmt);
        api.finalize(stmt);
    }
    api.close_v2(db);
#else
    (void)title;
    (void)body;
#endif
}

std::vector<std::wstring> ItemsStore::recentNotificationHistory(int limit) const
{
    std::vector<std::wstring> rows;
#ifdef _WIN32
    sqlite3* db = openDb(databasePath_);
    if (db == nullptr) {
        return rows;
    }
    SqliteApi& api = sqliteApi();
    if (sqlite3_stmt* stmt = nullptr;
        api.prepare_v2(db, "SELECT created_at,title,body FROM notification_history ORDER BY id DESC LIMIT ?;", -1,
                       &stmt, nullptr) == 0 && stmt != nullptr) {
        api.bind_int(stmt, 1, std::clamp(limit, 1, 50));
        while (api.step(stmt) == 100) {
            const std::int64_t createdAt = api.column_int64(stmt, 0);
            const std::wstring title = columnText(stmt, 1);
            std::wstring body = columnText(stmt, 2);
            if (body.size() > 42) {
                body.resize(42);
                body += L"…";
            }
            std::tm tm{};
            const std::time_t t = static_cast<std::time_t>(createdAt);
            localtime_s(&tm, &t);
            wchar_t prefix[32]{};
            swprintf_s(prefix, L"%02d-%02d %02d:%02d", tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
            std::wstring line = std::wstring(prefix) + L"  " + title;
            if (!body.empty()) {
                line += L" · " + body;
            }
            rows.push_back(std::move(line));
        }
        api.finalize(stmt);
    }
    api.close_v2(db);
#else
    (void)limit;
#endif
    return rows;
}

TodoItem& ItemsStore::addTodo(const std::wstring& title, int dueDate, bool important)
{
    TodoItem item;
    item.id = nextId_++;
    item.title = title;
    item.dueDate = dueDate;
    item.important = important;
    item.listName = L"收集箱";
    int maxOrder = 0;
    for (const TodoItem& existing : todos_) {
        maxOrder = std::max(maxOrder, existing.sortOrder);
    }
    item.sortOrder = maxOrder + 10;
    item.createdAt = static_cast<std::int64_t>(std::time(nullptr));
    todos_.push_back(std::move(item));
    return todos_.back();
}

bool ItemsStore::updateTodo(std::uint32_t id, const std::wstring& title, int dueDate, TodoRepeat repeat,
                            const std::wstring& reminder, bool important)
{
    for (TodoItem& item : todos_) {
        if (item.id == id) {
            if (!title.empty()) {
                item.title = title;
            }
            item.dueDate = dueDate;
            item.repeat = repeat;
            item.reminder = reminder;
            item.important = important;
            return true;
        }
    }
    return false;
}

bool ItemsStore::toggleTodoDone(std::uint32_t id)
{
    for (std::size_t i = 0; i < todos_.size(); ++i) {
        if (todos_[i].id != id) {
            continue;
        }
        TodoItem& item = todos_[i];
        item.done = !item.done;
        item.completedAt = item.done ? static_cast<std::int64_t>(std::time(nullptr)) : 0;
        if (item.done && item.repeat != TodoRepeat::None && item.dueDate > 0) {
            const int nextDue =
                nextRepeatDate(item.dueDate, item.repeat, item.repeatInterval, item.repeatWeekdays);
            if (item.repeatEndDate > 0 && nextDue > item.repeatEndDate) {
                item.repeat = TodoRepeat::None;
                return true;
            }
            TodoItem next = item;
            next.id = nextId_++;
            next.done = false;
            next.completedAt = 0;
            next.deletedAt = 0;
            next.createdAt = static_cast<std::int64_t>(std::time(nullptr));
            next.dueDate = nextDue;
            next.remindedFor.clear();
            for (TodoSubtask& subtask : next.subtasks) {
                subtask.done = false;
            }
            todos_.push_back(std::move(next));
        }
        return true;
    }
    return false;
}

bool ItemsStore::removeTodo(std::uint32_t id)
{
    for (TodoItem& item : todos_) {
        if (item.id == id) {
            item.deletedAt = static_cast<std::int64_t>(std::time(nullptr));
            return true;
        }
    }
    return false;
}

bool ItemsStore::restoreTodo(std::uint32_t id)
{
    for (TodoItem& item : todos_) {
        if (item.id == id) {
            item.deletedAt = 0;
            return true;
        }
    }
    return false;
}

bool ItemsStore::purgeTodo(std::uint32_t id)
{
    for (auto it = todos_.begin(); it != todos_.end(); ++it) {
        if (it->id == id) {
            todos_.erase(it);
            return true;
        }
    }
    return false;
}

const TodoItem* ItemsStore::findTodo(std::uint32_t id) const
{
    for (const TodoItem& item : todos_) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

TodoItem* ItemsStore::findTodo(std::uint32_t id)
{
    for (TodoItem& item : todos_) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

NoteItem& ItemsStore::addNote()
{
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    NoteItem note;
    note.id = nextId_++;
    note.title = L"未命名便签";
    note.createdAt = now;
    note.updatedAt = now;
    notes_.push_back(std::move(note));
    return notes_.back();
}

bool ItemsStore::updateNote(std::uint32_t id, const std::wstring& title, const std::wstring& body)
{
    for (NoteItem& note : notes_) {
        if (note.id == id) {
            note.title = title.empty() ? L"未命名便签" : title;
            note.body = body;
            note.updatedAt = static_cast<std::int64_t>(std::time(nullptr));
            return true;
        }
    }
    return false;
}

bool ItemsStore::removeNote(std::uint32_t id)
{
    for (NoteItem& note : notes_) {
        if (note.id == id) {
            note.deletedAt = static_cast<std::int64_t>(std::time(nullptr));
            return true;
        }
    }
    return false;
}

bool ItemsStore::restoreNote(std::uint32_t id)
{
    for (NoteItem& note : notes_) {
        if (note.id == id) {
            note.deletedAt = 0;
            return true;
        }
    }
    return false;
}

bool ItemsStore::purgeNote(std::uint32_t id)
{
    for (auto it = notes_.begin(); it != notes_.end(); ++it) {
        if (it->id == id) {
            notes_.erase(it);
            return true;
        }
    }
    return false;
}

const NoteItem* ItemsStore::findNote(std::uint32_t id) const
{
    for (const NoteItem& note : notes_) {
        if (note.id == id) {
            return &note;
        }
    }
    return nullptr;
}

NoteItem* ItemsStore::findNote(std::uint32_t id)
{
    for (NoteItem& note : notes_) {
        if (note.id == id) {
            return &note;
        }
    }
    return nullptr;
}

bool ItemsStore::addTodoSubtask(std::uint32_t id, const std::wstring& text)
{
    TodoItem* todo = findTodo(id);
    std::wstring cleaned;
    for (wchar_t ch : text) {
        if (ch != L'\n' && ch != L'\r') {
            cleaned.push_back(ch);
        }
    }
    cleaned = trimWhitespace(cleaned);
    if (todo == nullptr || cleaned.empty() || todo->subtasks.size() >= 50) {
        return false;
    }
    TodoSubtask subtask;
    subtask.text = cleaned;
    todo->subtasks.push_back(std::move(subtask));
    return true;
}

bool ItemsStore::toggleTodoSubtask(std::uint32_t id, int index)
{
    TodoItem* todo = findTodo(id);
    if (todo == nullptr || index < 0 || index >= static_cast<int>(todo->subtasks.size())) {
        return false;
    }
    todo->subtasks[static_cast<std::size_t>(index)].done =
        !todo->subtasks[static_cast<std::size_t>(index)].done;
    return true;
}

bool ItemsStore::removeTodoSubtask(std::uint32_t id, int index)
{
    TodoItem* todo = findTodo(id);
    if (todo == nullptr || index < 0 || index >= static_cast<int>(todo->subtasks.size())) {
        return false;
    }
    todo->subtasks.erase(todo->subtasks.begin() + index);
    return true;
}

std::vector<std::uint32_t> ItemsStore::filterTodos(TodoFilter filter, int today) const
{
    std::vector<std::uint32_t> result;
    for (const TodoItem& item : todos_) {
        if (todoMatchesFilter(item, filter, today)) {
            result.push_back(item.id);
        }
    }
    return result;
}

std::vector<std::uint32_t> ItemsStore::todosOnDate(int date) const
{
    std::vector<std::uint32_t> result;
    for (const TodoItem& item : todos_) {
        if (item.deletedAt == 0 && todoMatchesDate(item, date)) {
            result.push_back(item.id);
        }
    }
    return result;
}

std::wstring reminderKey(int date, const std::wstring& time)
{
    return std::to_wstring(date) + L" " + time;
}

namespace {

std::wstring twoDigit(int value)
{
    std::wstring text;
    if (value < 10) {
        text.push_back(L'0');
    }
    text += std::to_wstring(value);
    return text;
}

void localDateTime(std::int64_t epoch, int& date, std::wstring& time, int& hour, int& minute)
{
    std::time_t t = epoch > 0 ? static_cast<std::time_t>(epoch) : std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    date = makeDate(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
    hour = tm.tm_hour;
    minute = tm.tm_min;
    time = twoDigit(hour) + L":" + twoDigit(minute);
}

} // namespace

std::vector<DueReminder> ItemsStore::dueReminders(std::int64_t nowEpoch) const
{
    std::vector<DueReminder> due;
    if (nowEpoch <= 0) {
        nowEpoch = static_cast<std::int64_t>(std::time(nullptr));
    }
    int today = 0;
    std::wstring nowTime;
    int nowHour = 0;
    int nowMinute = 0;
    localDateTime(nowEpoch, today, nowTime, nowHour, nowMinute);

    for (const TodoItem& item : todos_) {
        if (item.deletedAt != 0 || item.done || item.dueDate <= 0 || item.reminder.empty()) {
            continue;
        }
        if (item.dueDate > today) {
            int hh = 0, mm = 0;
            swscanf_s(item.reminder.c_str(), L"%d:%d", &hh, &mm);
            const std::int64_t dueEpoch = static_cast<std::int64_t>(dateEpoch(item.dueDate)) +
                                          static_cast<std::int64_t>(hh) * 3600 + static_cast<std::int64_t>(mm) * 60;
            const std::int64_t remindAt =
                dueEpoch - static_cast<std::int64_t>(std::max(0, item.remindBefore)) * 60;
            if (nowEpoch < remindAt) {
                continue;
            }
        } else if (item.dueDate == today) {
            int hh = 0, mm = 0;
            swscanf_s(item.reminder.c_str(), L"%d:%d", &hh, &mm);
            const std::int64_t dueEpoch = static_cast<std::int64_t>(dateEpoch(item.dueDate)) +
                                          static_cast<std::int64_t>(hh) * 3600 + static_cast<std::int64_t>(mm) * 60;
            const std::int64_t remindAt =
                dueEpoch - static_cast<std::int64_t>(std::max(0, item.remindBefore)) * 60;
            if (nowEpoch < remindAt) {
                continue;
            }
        }
        std::wstring key = reminderKey(item.dueDate, item.reminder);
        if (item.remindEvery > 0) {
            const std::wstring prefix = key + L"|";
            if (item.remindedFor.rfind(prefix, 0) == 0) {
                std::int64_t nextFire = 0;
                try {
                    nextFire = std::stoll(item.remindedFor.substr(prefix.size()));
                } catch (...) {
                    nextFire = 0;
                }
                if (nextFire > 0 && nowEpoch < nextFire) {
                    continue;
                }
            }
            key = prefix + std::to_wstring(nowEpoch + static_cast<std::int64_t>(item.remindEvery) * 60);
        } else if (item.remindedFor == key) {
            continue;
        }
        DueReminder reminder;
        reminder.note = false;
        reminder.id = item.id;
        reminder.title = item.title.empty() ? L"未命名待办" : item.title;
        reminder.subtitle = item.detail.empty() ? L"待办提醒" : item.detail;
        int y = 0, m = 0, d = 0;
        splitDate(item.dueDate, y, m, d);
        reminder.timeText = std::to_wstring(y) + L"-" + twoDigit(m) + L"-" + twoDigit(d) + L" " + item.reminder;
        reminder.key = key;
        due.push_back(reminder);
    }
    for (const NoteItem& note : notes_) {
        if (note.deletedAt != 0 || note.reminderDate <= 0 || note.reminder.empty()) {
            continue;
        }
        if (note.reminderDate > today) {
            continue;
        }
        if (note.reminderDate == today && note.reminder > nowTime) {
            continue;
        }
        const std::wstring key = reminderKey(note.reminderDate, note.reminder);
        if (note.remindedFor == key) {
            continue;
        }
        DueReminder reminder;
        reminder.note = true;
        reminder.id = note.id;
        reminder.title = note.title.empty() ? L"未命名便签" : note.title;
        reminder.subtitle = note.body.empty() ? L"便签提醒" : note.body;
        int y = 0, m = 0, d = 0;
        splitDate(note.reminderDate, y, m, d);
        reminder.timeText = std::to_wstring(y) + L"-" + twoDigit(m) + L"-" + twoDigit(d) + L" " + note.reminder;
        reminder.key = key;
        due.push_back(reminder);
    }
    return due;
}

bool ItemsStore::markReminderNotified(const DueReminder& reminder)
{
    if (reminder.note) {
        NoteItem* note = findNote(reminder.id);
        if (note == nullptr) {
            return false;
        }
        note->remindedFor = reminder.key;
        return true;
    }
    TodoItem* todo = findTodo(reminder.id);
    if (todo == nullptr) {
        return false;
    }
    todo->remindedFor = reminder.key;
    return true;
}

bool ItemsStore::snoozeReminder(bool note, std::uint32_t id, int minutes)
{
    if (minutes <= 0) {
        minutes = 10;
    }
    int date = 0;
    std::wstring time;
    int hour = 0;
    int minute = 0;
    localDateTime(static_cast<std::int64_t>(std::time(nullptr)) + static_cast<std::int64_t>(minutes) * 60, date, time,
                  hour, minute);
    if (note) {
        NoteItem* item = findNote(id);
        if (item == nullptr) {
            return false;
        }
        item->reminderDate = date;
        item->reminder = time;
        item->remindedFor.clear();
        return true;
    }
    TodoItem* item = findTodo(id);
    if (item == nullptr) {
        return false;
    }
    item->dueDate = date;
    item->reminder = time;
    item->remindedFor.clear();
    return true;
}

// ---------------------------------------------------------------- SQLite persistence
bool ItemsStore::openDatabase(const std::wstring& path)
{
#ifdef _WIN32
    databasePath_ = path;
    todos_.clear();
    notes_.clear();
    nextId_ = 1;
    databaseHadContent_ = false;
    sqlite3* db = openDb(path);
    if (db == nullptr) {
        return false;
    }
    SqliteApi& api = sqliteApi();
    if (sqlite3_stmt* stmt = nullptr;
        api.prepare_v2(db, "SELECT id,title,detail,done,important,due_date,repeat_rule,reminder,list_name,"
                          "created_at,completed_at,deleted_at,reminded_for,subtasks,tags,pinned,repeat_interval,repeat_end_date,"
                          "remind_before,repeat_weekdays,sort_order,remind_every FROM todos ORDER BY id",
                        -1, &stmt, nullptr) == 0 && stmt != nullptr) {
        while (api.step(stmt) == 100 /* SQLITE_ROW */) {
            TodoItem item;
            item.id = static_cast<std::uint32_t>(api.column_int64(stmt, 0));
            item.title = columnText(stmt, 1);
            item.detail = columnText(stmt, 2);
            item.done = api.column_int(stmt, 3) != 0;
            item.important = api.column_int(stmt, 4) != 0;
            item.dueDate = api.column_int(stmt, 5);
            item.repeat = static_cast<TodoRepeat>(api.column_int(stmt, 6));
            item.reminder = columnText(stmt, 7);
            item.listName = columnText(stmt, 8);
            item.createdAt = api.column_int64(stmt, 9);
            item.completedAt = api.column_int64(stmt, 10);
            item.deletedAt = api.column_int64(stmt, 11);
            item.remindedFor = columnText(stmt, 12);
            item.subtasks = decodeSubtasks(columnText(stmt, 13));
            item.tags = columnText(stmt, 14);
            item.pinned = api.column_int(stmt, 15) != 0;
            item.repeatInterval = std::max(1, api.column_int(stmt, 16));
            item.repeatEndDate = api.column_int(stmt, 17);
            item.remindBefore = std::max(0, api.column_int(stmt, 18));
            item.repeatWeekdays = api.column_int(stmt, 19) & 0x7F;
            item.sortOrder = api.column_int(stmt, 20);
            item.remindEvery = std::max(0, api.column_int(stmt, 21));
            if (item.id != 0 && !item.title.empty()) {
                todos_.push_back(std::move(item));
                databaseHadContent_ = true;
            }
        }
        api.finalize(stmt);
    }
    if (sqlite3_stmt* stmt = nullptr;
        api.prepare_v2(db, "SELECT id,title,body,color,pinned,reminder_date,reminder,created_at,updated_at,"
                          "deleted_at,reminded_for,sticky,sticky_x,sticky_y,sticky_collapsed,sticky_sleep,"
                          "body_format,images FROM notes ORDER BY id",
                        -1, &stmt, nullptr) == 0 && stmt != nullptr) {
        while (api.step(stmt) == 100) {
            NoteItem note;
            note.id = static_cast<std::uint32_t>(api.column_int64(stmt, 0));
            note.title = columnText(stmt, 1);
            note.body = columnText(stmt, 2);
            note.color = api.column_int(stmt, 3);
            note.pinned = api.column_int(stmt, 4) != 0;
            note.reminderDate = api.column_int(stmt, 5);
            note.reminder = columnText(stmt, 6);
            note.createdAt = api.column_int64(stmt, 7);
            note.updatedAt = api.column_int64(stmt, 8);
            note.deletedAt = api.column_int64(stmt, 9);
            note.remindedFor = columnText(stmt, 10);
            note.sticky = api.column_int(stmt, 11) != 0;
            note.stickyX = api.column_int(stmt, 12);
            note.stickyY = api.column_int(stmt, 13);
            note.stickyCollapsed = api.column_int(stmt, 14) != 0;
            note.stickySleep = api.column_int(stmt, 15) != 0;
            note.bodyFormat = columnText(stmt, 16);
            const std::wstring imageData = columnText(stmt, 17);
            std::size_t start = 0;
            while (start < imageData.size()) {
                std::size_t end = imageData.find(L'\n', start);
                if (end == std::wstring::npos) {
                    end = imageData.size();
                }
                if (end > start) {
                    note.images.push_back(imageData.substr(start, end - start));
                }
                start = end + 1;
            }
            if (note.id != 0) {
                notes_.push_back(std::move(note));
                databaseHadContent_ = true;
            }
        }
        api.finalize(stmt);
    }
    api.close_v2(db);
    ensureNextIds();
    return true;
#else
    (void)path;
    return false;
#endif
}

bool ItemsStore::saveDatabase()
{
#ifdef _WIN32
    if (databasePath_.empty()) {
        return false;
    }
    sqlite3* db = openDb(databasePath_);
    if (db == nullptr) {
        return false;
    }
    SqliteApi& api = sqliteApi();
    bool ok = execSql(db, "BEGIN IMMEDIATE;");
    if (ok) {
        ok = execSql(db, "DELETE FROM todos;") && execSql(db, "DELETE FROM notes;");
    }
    for (const TodoItem& item : todos_) {
        if (!ok) {
            break;
        }
        sqlite3_stmt* stmt = nullptr;
        if (api.prepare_v2(db,
                           "INSERT INTO todos(id,title,detail,done,important,due_date,repeat_rule,reminder,list_name,"
                           "created_at,completed_at,deleted_at,reminded_for,subtasks,tags,pinned,repeat_interval,repeat_end_date,remind_before,repeat_weekdays,sort_order,remind_every) "
                           "VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?);",
                           -1, &stmt, nullptr) != 0 ||
            stmt == nullptr) {
            ok = false;
            break;
        }
        api.bind_int64(stmt, 1, item.id);
        bindText(stmt, 2, item.title);
        bindText(stmt, 3, item.detail);
        api.bind_int(stmt, 4, item.done ? 1 : 0);
        api.bind_int(stmt, 5, item.important ? 1 : 0);
        api.bind_int(stmt, 6, item.dueDate);
        api.bind_int(stmt, 7, static_cast<int>(item.repeat));
        bindText(stmt, 8, item.reminder);
        bindText(stmt, 9, item.listName);
        api.bind_int64(stmt, 10, item.createdAt);
        api.bind_int64(stmt, 11, item.completedAt);
        api.bind_int64(stmt, 12, item.deletedAt);
        bindText(stmt, 13, item.remindedFor);
        bindText(stmt, 14, encodeSubtasks(item.subtasks));
        bindText(stmt, 15, item.tags);
        api.bind_int(stmt, 16, item.pinned ? 1 : 0);
        api.bind_int(stmt, 17, std::max(1, item.repeatInterval));
        api.bind_int(stmt, 18, item.repeatEndDate);
        api.bind_int(stmt, 19, std::max(0, item.remindBefore));
        api.bind_int(stmt, 20, item.repeatWeekdays & 0x7F);
        api.bind_int(stmt, 21, item.sortOrder);
        api.bind_int(stmt, 22, std::max(0, item.remindEvery));
        ok = api.step(stmt) == 101 /* SQLITE_DONE */;
        api.finalize(stmt);
    }
    for (const NoteItem& note : notes_) {
        if (!ok) {
            break;
        }
        sqlite3_stmt* stmt = nullptr;
        if (api.prepare_v2(db,
                           "INSERT INTO notes(id,title,body,color,pinned,reminder_date,reminder,created_at,updated_at,"
                           "deleted_at,reminded_for,sticky,sticky_x,sticky_y,sticky_collapsed,sticky_sleep,"
                           "body_format,images) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?);",
                           -1, &stmt, nullptr) != 0 ||
            stmt == nullptr) {
            ok = false;
            break;
        }
        api.bind_int64(stmt, 1, note.id);
        bindText(stmt, 2, note.title);
        bindText(stmt, 3, note.body);
        api.bind_int(stmt, 4, note.color);
        api.bind_int(stmt, 5, note.pinned ? 1 : 0);
        api.bind_int(stmt, 6, note.reminderDate);
        bindText(stmt, 7, note.reminder);
        api.bind_int64(stmt, 8, note.createdAt);
        api.bind_int64(stmt, 9, note.updatedAt);
        api.bind_int64(stmt, 10, note.deletedAt);
        bindText(stmt, 11, note.remindedFor);
        api.bind_int(stmt, 12, note.sticky ? 1 : 0);
        api.bind_int(stmt, 13, note.stickyX);
        api.bind_int(stmt, 14, note.stickyY);
        api.bind_int(stmt, 15, note.stickyCollapsed ? 1 : 0);
        api.bind_int(stmt, 16, note.stickySleep ? 1 : 0);
        bindText(stmt, 17, note.bodyFormat);
        std::wstring imageData;
        for (const std::wstring& image : note.images) {
            if (image.empty()) {
                continue;
            }
            if (!imageData.empty()) {
                imageData.push_back(L'\n');
            }
            imageData += image;
        }
        bindText(stmt, 18, imageData);
        ok = api.step(stmt) == 101;
        api.finalize(stmt);
    }
    if (ok) {
        ok = execSql(db, "COMMIT;");
    }
    if (!ok) {
        execSql(db, "ROLLBACK;");
    }
    api.close_v2(db);
    return ok;
#else
    return false;
#endif
}

std::wstring ItemsStore::resolveAssetPath(const std::wstring& relative) const
{
    if (relative.empty()) {
        return {};
    }
    std::filesystem::path rel(relative);
    if (rel.is_absolute() || databasePath_.empty()) {
        return relative;
    }
    std::filesystem::path base = std::filesystem::path(databasePath_).parent_path();
    return (base / rel).lexically_normal().wstring();
}

std::wstring ItemsStore::importNoteImage(std::uint32_t noteId, const std::wstring& sourcePath)
{
    if (databasePath_.empty() || sourcePath.empty()) {
        return {};
    }
    std::error_code ec;
    const std::filesystem::path source(sourcePath);
    if (!std::filesystem::is_regular_file(source, ec)) {
        return {};
    }
    const std::filesystem::path base = std::filesystem::path(databasePath_).parent_path();
    const std::filesystem::path dir = base / L"assets" / L"notes";
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        return {};
    }
    std::wstring ext = source.extension().wstring();
    if (ext.empty()) {
        ext = L".png";
    }
    const long long stamp = static_cast<long long>(std::time(nullptr));
    for (int attempt = 0; attempt < 1000; ++attempt) {
        const std::wstring name = L"note_" + std::to_wstring(noteId) + L"_" + std::to_wstring(stamp) + L"_" +
                                  std::to_wstring(attempt) + ext;
        const std::filesystem::path target = dir / name;
        if (std::filesystem::exists(target, ec)) {
            continue;
        }
        std::filesystem::copy_file(source, target, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            return {};
        }
        return L"assets/notes/" + name;
    }
    return {};
}

bool ItemsStore::deleteAssetFile(const std::wstring& relative)
{
    if (relative.empty()) {
        return true;
    }
    std::error_code ec;
    const std::filesystem::path full(resolveAssetPath(relative));
    std::filesystem::remove(full, ec);
    return !ec;
}

// ---------------------------------------------------------------- legacy text format
std::wstring ItemsStore::serializeTodos() const
{
    std::wstring out;
    for (const TodoItem& item : todos_) {
        out += std::to_wstring(item.id);
        out.push_back(kFieldSep);
        out += escapeField(item.title);
        out.push_back(kFieldSep);
        out.push_back(item.done ? L'1' : L'0');
        out.push_back(kFieldSep);
        out.push_back(item.important ? L'1' : L'0');
        out.push_back(kFieldSep);
        out += std::to_wstring(item.dueDate);
        out.push_back(kFieldSep);
        out += std::to_wstring(static_cast<int>(item.repeat));
        out.push_back(kFieldSep);
        out += escapeField(item.reminder);
        out.push_back(kFieldSep);
        out += std::to_wstring(item.createdAt);
        out.push_back(kFieldSep);
        out += escapeField(item.detail);
        out.push_back(kFieldSep);
        out += escapeField(item.listName);
        out.push_back(kFieldSep);
        out += std::to_wstring(item.completedAt);
        out.push_back(kFieldSep);
        out += std::to_wstring(item.deletedAt);
        out.push_back(kFieldSep);
        out += escapeField(item.remindedFor);
        out.push_back(kFieldSep);
        out.push_back(item.pinned ? L'1' : L'0');
        out.push_back(kFieldSep);
        out += std::to_wstring(item.repeatInterval);
        out.push_back(kFieldSep);
        out += std::to_wstring(item.repeatEndDate);
        out.push_back(kFieldSep);
        out += std::to_wstring(item.remindBefore);
        out.push_back(kFieldSep);
        out += std::to_wstring(item.repeatWeekdays);
        out.push_back(kFieldSep);
        out += std::to_wstring(item.sortOrder);
        out.push_back(kFieldSep);
        out += std::to_wstring(item.remindEvery);
        out.push_back(L'\n');
    }
    return out;
}

void ItemsStore::parseTodos(const std::wstring& text)
{
    std::vector<TodoItem> parsed;
    std::uint32_t maxId = 0;
    std::wistringstream stream(text);
    std::wstring row;
    while (std::getline(stream, row)) {
        if (row.empty()) {
            continue;
        }
        const std::vector<std::wstring> f = splitFields(row);
        if (f.size() < 8) {
            continue;
        }
        TodoItem item;
        item.id = static_cast<std::uint32_t>(parseInt(f[0]));
        item.title = unescapeField(f[1]);
        item.done = f[2] == L"1";
        item.important = f[3] == L"1";
        item.dueDate = parseInt(f[4]);
        item.repeat = static_cast<TodoRepeat>(parseInt(f[5]));
        item.reminder = unescapeField(f[6]);
        item.createdAt = parseInt64(f[7]);
        if (f.size() > 8) item.detail = unescapeField(f[8]);
        if (f.size() > 9) item.listName = unescapeField(f[9]);
        if (f.size() > 10) item.completedAt = parseInt64(f[10]);
        if (f.size() > 11) item.deletedAt = parseInt64(f[11]);
        if (f.size() > 12) item.remindedFor = unescapeField(f[12]);
        if (f.size() > 13) item.pinned = f[13] == L"1";
        if (f.size() > 14) item.repeatInterval = std::max(1, parseInt(f[14]));
        if (f.size() > 15) item.repeatEndDate = parseInt(f[15]);
        if (f.size() > 16) item.remindBefore = std::max(0, parseInt(f[16]));
        if (f.size() > 17) item.repeatWeekdays = parseInt(f[17]) & 0x7F;
        if (f.size() > 18) item.sortOrder = parseInt(f[18]);
        if (f.size() > 19) item.remindEvery = std::max(0, parseInt(f[19]));
        if (item.id == 0 || item.title.empty()) {
            continue;
        }
        maxId = item.id > maxId ? item.id : maxId;
        parsed.push_back(std::move(item));
    }
    nextId_ = std::max(nextId_, maxId + 1);
    todos_ = std::move(parsed);
}

std::wstring ItemsStore::serializeNotes() const
{
    std::wstring out;
    for (const NoteItem& note : notes_) {
        out += std::to_wstring(note.id);
        out.push_back(kFieldSep);
        out += escapeField(note.title);
        out.push_back(kFieldSep);
        out += escapeField(note.body);
        out.push_back(kFieldSep);
        out += std::to_wstring(note.updatedAt);
        out.push_back(kFieldSep);
        out += std::to_wstring(note.color);
        out.push_back(kFieldSep);
        out.push_back(note.pinned ? L'1' : L'0');
        out.push_back(kFieldSep);
        out += std::to_wstring(note.reminderDate);
        out.push_back(kFieldSep);
        out += escapeField(note.reminder);
        out.push_back(kFieldSep);
        out += std::to_wstring(note.createdAt);
        out.push_back(kFieldSep);
        out += std::to_wstring(note.deletedAt);
        out.push_back(kFieldSep);
        out += escapeField(note.remindedFor);
        out.push_back(L'\n');
    }
    return out;
}

void ItemsStore::parseNotes(const std::wstring& text)
{
    std::vector<NoteItem> parsed;
    std::uint32_t maxId = 0;
    std::wistringstream stream(text);
    std::wstring row;
    while (std::getline(stream, row)) {
        if (row.empty()) {
            continue;
        }
        const std::vector<std::wstring> f = splitFields(row);
        if (f.size() < 4) {
            continue;
        }
        NoteItem note;
        note.id = static_cast<std::uint32_t>(parseInt(f[0]));
        note.title = unescapeField(f[1]);
        note.body = unescapeField(f[2]);
        note.updatedAt = parseInt64(f[3]);
        if (f.size() > 4) note.color = parseInt(f[4]);
        if (f.size() > 5) note.pinned = f[5] == L"1";
        if (f.size() > 6) note.reminderDate = parseInt(f[6]);
        if (f.size() > 7) note.reminder = unescapeField(f[7]);
        if (f.size() > 8) note.createdAt = parseInt64(f[8]);
        if (f.size() > 9) note.deletedAt = parseInt64(f[9]);
        if (f.size() > 10) note.remindedFor = unescapeField(f[10]);
        if (note.id == 0) {
            continue;
        }
        maxId = note.id > maxId ? note.id : maxId;
        parsed.push_back(std::move(note));
    }
    nextId_ = std::max(nextId_, maxId + 1);
    notes_ = std::move(parsed);
}

} // namespace core