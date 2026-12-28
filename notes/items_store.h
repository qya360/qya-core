#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace core {

enum class TodoFilter : int {
    All = 0,
    Today = 1,
    Important = 2,
    Done = 3,
    Upcoming = 4,
    Trash = 5,
};

enum class TodoRepeat : int {
    None = 0,
    Weekly = 1,
    Monthly = 2,
    Daily = 3,
    Workdays = 4,
    Biweekly = 5,
    MonthlyLast = 6,
    Yearly = 7,
    CustomDays = 8,
};

struct TodoSubtask {
    bool done = false;
    std::wstring text;
};

struct TodoItem {
    std::uint32_t id = 0;
    std::wstring title;
    std::wstring detail;
    bool done = false;
    bool important = false;
    bool pinned = false; // pinned to the top of todo lists
    int dueDate = 0; // YYYYMMDD, 0 when unset
    TodoRepeat repeat = TodoRepeat::None;
    int repeatInterval = 1; // N for CustomDays (every N days)
    int repeatEndDate = 0;  // YYYYMMDD, 0 when no end date
    int remindBefore = 0;   // minutes before due time (0 = on time)
    int repeatWeekdays = 0; // Weekly custom weekdays bitmask: bit0=Mon .. bit6=Sun
    int sortOrder = 0;      // manual ordering within the same pinned/done group
    int remindEvery = 0;    // repeat reminder interval in minutes (0 = one-shot)
    std::wstring reminder; // HH:MM or empty
    std::wstring listName;
    std::int64_t createdAt = 0;
    std::int64_t completedAt = 0;
    std::int64_t deletedAt = 0;
    std::wstring remindedFor;
    std::wstring tags; // comma-separated tags, without '@'
    std::vector<TodoSubtask> subtasks;
};

struct NoteItem {
    std::uint32_t id = 0;
    std::wstring title;
    std::wstring body;
    int color = 0;
    bool pinned = false;
    int reminderDate = 0; // YYYYMMDD, 0 when unset
    std::wstring reminder; // HH:MM or empty
    std::int64_t createdAt = 0;
    std::int64_t updatedAt = 0;
    std::int64_t deletedAt = 0;
    std::wstring remindedFor;
    bool sticky = false; // desktop sticky card enabled
    int stickyX = 0;     // remembered physical screen position of the sticky card
    int stickyY = 0;
    bool stickyCollapsed = false; // sticky card collapsed to title bar
    bool stickySleep = false;     // sticky card temporarily hidden (keeps sticky state)
    std::wstring bodyFormat;      // rich-text run encoding, see notes/rich_text.h
    std::vector<std::wstring> images; // relative paths under <db dir>/assets/notes
};

int makeDate(int year, int month, int day);
void splitDate(int date, int& year, int& month, int& day);
int todayDate();
int addDays(int date, int days);
int nextRepeatDate(int date, TodoRepeat repeat, int interval = 1, int weekdays = 0);

struct DueReminder {
    bool note = false;
    std::uint32_t id = 0;
    std::wstring title;
    std::wstring subtitle;
    std::wstring timeText;
    std::wstring key;
};

bool todoMatchesFilter(const TodoItem& todo, TodoFilter filter, int today);
bool todoMatchesDate(const TodoItem& todo, int date);
std::wstring repeatLabel(TodoRepeat repeat, int interval = 1, int weekdays = 0);
std::wstring reminderKey(int date, const std::wstring& time);

class ItemsStore {
public:
    ItemsStore();

    const std::vector<TodoItem>& todos() const { return todos_; }
    const std::vector<NoteItem>& notes() const { return notes_; }
    std::vector<TodoItem>& mutableTodos() { return todos_; }
    std::vector<NoteItem>& mutableNotes() { return notes_; }

    void setSetting(const std::wstring& key, const std::wstring& value);
    std::wstring setting(const std::wstring& key, const std::wstring& fallback = L"") const;
    void addNotificationHistory(const std::wstring& title, const std::wstring& body);
    std::vector<std::wstring> recentNotificationHistory(int limit = 20) const;

    TodoItem& addTodo(const std::wstring& title, int dueDate = 0, bool important = false);
    bool updateTodo(std::uint32_t id, const std::wstring& title, int dueDate, TodoRepeat repeat,
                    const std::wstring& reminder, bool important);
    bool toggleTodoDone(std::uint32_t id);
    bool removeTodo(std::uint32_t id);
    bool restoreTodo(std::uint32_t id);
    bool purgeTodo(std::uint32_t id);
    const TodoItem* findTodo(std::uint32_t id) const;
    TodoItem* findTodo(std::uint32_t id);
    bool addTodoSubtask(std::uint32_t id, const std::wstring& text);
    bool toggleTodoSubtask(std::uint32_t id, int index);
    bool removeTodoSubtask(std::uint32_t id, int index);

    NoteItem& addNote();
    bool updateNote(std::uint32_t id, const std::wstring& title, const std::wstring& body);
    bool removeNote(std::uint32_t id);
    bool restoreNote(std::uint32_t id);
    bool purgeNote(std::uint32_t id);
    const NoteItem* findNote(std::uint32_t id) const;
    NoteItem* findNote(std::uint32_t id);

    std::vector<std::uint32_t> filterTodos(TodoFilter filter, int today) const;
    std::vector<std::uint32_t> todosOnDate(int date) const;

    // Reminder scheduling. nowEpoch == 0 uses the current local time.
    std::vector<DueReminder> dueReminders(std::int64_t nowEpoch = 0) const;
    bool markReminderNotified(const DueReminder& reminder);
    bool snoozeReminder(bool note, std::uint32_t id, int minutes);

    // SQLite persistence. Path is always fixed by the host inside the product
    // install directory and is never exposed through settings/UI.
    bool openDatabase(const std::wstring& path);
    bool saveDatabase();
    bool databaseHadContent() const { return databaseHadContent_; }

    // Asset helpers for note images. Relative paths are stored in SQLite; the actual
    // files live in <database dir>/assets/notes and never leave the product dir.
    std::wstring resolveAssetPath(const std::wstring& relative) const;
    std::wstring importNoteImage(std::uint32_t noteId, const std::wstring& sourcePath);
    bool deleteAssetFile(const std::wstring& relative);

    // Legacy text formats are kept only for one-time migration/tests.
    std::wstring serializeTodos() const;
    void parseTodos(const std::wstring& text);
    std::wstring serializeNotes() const;
    void parseNotes(const std::wstring& text);

private:
    void ensureNextIds();

    std::uint32_t nextId_ = 1;
    std::vector<TodoItem> todos_;
    std::vector<NoteItem> notes_;
    std::wstring databasePath_;
    bool databaseHadContent_ = false;
};

} // namespace core