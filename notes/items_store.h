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
};

enum class TodoRepeat : int {
    None = 0,
    Weekly = 1,
    Monthly = 2,
};

struct TodoItem {
    std::uint32_t id = 0;
    std::wstring title;
    bool done = false;
    bool important = false;
    int dueDate = 0; // YYYYMMDD, 0 when unset
    TodoRepeat repeat = TodoRepeat::None;
    std::wstring reminder; // HH:MM or empty
    std::int64_t createdAt = 0;
};

struct NoteItem {
    std::uint32_t id = 0;
    std::wstring title;
    std::wstring body;
    std::int64_t updatedAt = 0;
};

int makeDate(int year, int month, int day);
void splitDate(int date, int& year, int& month, int& day);
int todayDate();

bool todoMatchesFilter(const TodoItem& todo, TodoFilter filter, int today);
bool todoMatchesDate(const TodoItem& todo, int date);
std::wstring repeatLabel(TodoRepeat repeat);

class ItemsStore {
public:
    ItemsStore();

    const std::vector<TodoItem>& todos() const { return todos_; }
    const std::vector<NoteItem>& notes() const { return notes_; }
    std::vector<TodoItem>& mutableTodos() { return todos_; }
    std::vector<NoteItem>& mutableNotes() { return notes_; }

    TodoItem& addTodo(const std::wstring& title, int dueDate = 0, bool important = false);
    bool updateTodo(std::uint32_t id, const std::wstring& title, int dueDate, TodoRepeat repeat,
                    const std::wstring& reminder, bool important);
    bool toggleTodoDone(std::uint32_t id);
    bool removeTodo(std::uint32_t id);

    NoteItem& addNote();
    bool updateNote(std::uint32_t id, const std::wstring& title, const std::wstring& body);
    bool removeNote(std::uint32_t id);
    const NoteItem* findNote(std::uint32_t id) const;

    std::vector<std::uint32_t> filterTodos(TodoFilter filter, int today) const;
    std::vector<std::uint32_t> todosOnDate(int date) const;

    std::wstring serializeTodos() const;
    void parseTodos(const std::wstring& text);
    std::wstring serializeNotes() const;
    void parseNotes(const std::wstring& text);

private:
    std::uint32_t nextId_ = 1;
    std::vector<TodoItem> todos_;
    std::vector<NoteItem> notes_;
};

} // namespace core