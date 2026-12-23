#include "notes/items_store.h"

#include <algorithm>
#include <ctime>
#include <sstream>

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

} // namespace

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

std::wstring repeatLabel(TodoRepeat repeat)
{
    switch (repeat) {
    case TodoRepeat::Weekly:
        return L"每周";
    case TodoRepeat::Monthly:
        return L"每月";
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
    int y1 = 0;
    int m1 = 0;
    int d1 = 0;
    int y2 = 0;
    int m2 = 0;
    int d2 = 0;
    splitDate(todo.dueDate, y1, m1, d1);
    splitDate(date, y2, m2, d2);
    if (date < todo.dueDate) {
        return false;
    }
    if (todo.repeat == TodoRepeat::Monthly) {
        if (d1 != d2) {
            return false;
        }
        return d2 <= daysInMonth(y2, m2);
    }
    if (todo.repeat == TodoRepeat::Weekly) {
        std::tm t1{};
        t1.tm_year = y1 - 1900;
        t1.tm_mon = m1 - 1;
        t1.tm_mday = d1;
        t1.tm_isdst = -1;
        std::tm t2{};
        t2.tm_year = y2 - 1900;
        t2.tm_mon = m2 - 1;
        t2.tm_mday = d2;
        t2.tm_isdst = -1;
        const std::time_t epoch1 = std::mktime(&t1);
        const std::time_t epoch2 = std::mktime(&t2);
        if (epoch1 == static_cast<std::time_t>(-1) || epoch2 == static_cast<std::time_t>(-1)) {
            return false;
        }
        const double days = std::difftime(epoch2, epoch1) / 86400.0;
        const int rounded = static_cast<int>(days + (days >= 0.0 ? 0.5 : -0.5));
        return rounded % 7 == 0;
    }
    return false;
}

bool todoMatchesFilter(const TodoItem& todo, TodoFilter filter, int today)
{
    switch (filter) {
    case TodoFilter::Today:
        return !todo.done && todoMatchesDate(todo, today);
    case TodoFilter::Important:
        return todo.important;
    case TodoFilter::Done:
        return todo.done;
    case TodoFilter::All:
    default:
        return true;
    }
}

ItemsStore::ItemsStore() = default;

TodoItem& ItemsStore::addTodo(const std::wstring& title, int dueDate, bool important)
{
    TodoItem item;
    item.id = nextId_++;
    item.title = title;
    item.dueDate = dueDate;
    item.important = important;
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
    for (TodoItem& item : todos_) {
        if (item.id == id) {
            item.done = !item.done;
            return true;
        }
    }
    return false;
}

bool ItemsStore::removeTodo(std::uint32_t id)
{
    for (auto it = todos_.begin(); it != todos_.end(); ++it) {
        if (it->id == id) {
            todos_.erase(it);
            return true;
        }
    }
    return false;
}

NoteItem& ItemsStore::addNote()
{
    NoteItem note;
    note.id = nextId_++;
    note.title = L"未命名便签";
    note.updatedAt = static_cast<std::int64_t>(std::time(nullptr));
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
        if (todoMatchesDate(item, date)) {
            result.push_back(item.id);
        }
    }
    return result;
}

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
        if (item.id == 0 || item.title.empty()) {
            continue;
        }
        maxId = item.id > maxId ? item.id : maxId;
        parsed.push_back(std::move(item));
    }
    nextId_ = maxId + 1;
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