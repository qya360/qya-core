#include <cstdio>
#include <string>
#include <vector>

#include "notes/lunar_date.h"
#include "category/category_book.h"
#include "desktop/desktop_rules.h"
#include "desktop/partition_book.h"
#include "input/hotkey_spec.h"
#include "notes/items_store.h"
#include "privacy/sensitive_detector.h"
#include "search/file_search_index.h"
#include "search/mft_search_index.h"
#include "settings/app_settings.h"

namespace {

int g_failures = 0;

void check(bool condition, const char* expression, int line)
{
    if (!condition) {
        std::printf("FAIL line %d: %s\n", line, expression);
        ++g_failures;
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

void testSettings()
{
    core::AppSettings settings;
    settings.autoStart = true;
    settings.autoOrganize = false;
    settings.organizeMode = 1;
    settings.typeRules[4] = true;
    settings.brightness = 55;
    settings.screenshotHotkey = L"Ctrl+Alt+A";
    settings.screenshotSaveEnabled = true;
    settings.screenshotDir = L"D:\\截图 目录";
    settings.categoryShowEmpty = true;
    settings.categoryShowUnclassifiedAsOther = true;
    settings.categorySortMode = 2;
    const std::wstring text = core::serializeSettings(settings);
    const core::AppSettings parsed = core::parseSettings(text);
    CHECK(parsed.autoStart == true);
    CHECK(parsed.autoOrganize == false);
    CHECK(parsed.organizeMode == 1);
    CHECK(parsed.typeRules[4] == true);
    CHECK(parsed.typeRules[6] == false);
    CHECK(parsed.brightness == 55);
    CHECK(parsed.screenshotHotkey == L"Ctrl+Alt+A");
    CHECK(parsed.screenshotSaveEnabled == true);
    CHECK(parsed.screenshotDir == L"D:\\截图 目录");
    CHECK(parsed.categoryShowEmpty == true);
    CHECK(parsed.categoryShowUnclassifiedAsOther == true);
    CHECK(parsed.categorySortMode == 2);
}

void testDesktopOrder()
{
    std::vector<core::DesktopItem> items(4);
    items[0].name = L"此电脑";
    items[0].isSystem = true;
    items[0].originalIndex = 0;
    items[1].name = L"b.zip";
    items[1].extension = L"zip";
    items[1].createdTime = 100;
    items[1].originalIndex = 1;
    items[2].name = L"a.docx";
    items[2].extension = L"docx";
    items[2].createdTime = 200;
    items[2].originalIndex = 2;
    items[3].name = L"c.png";
    items[3].extension = L"png";
    items[3].createdTime = 150;
    items[3].originalIndex = 3;

    const auto defaultOrder = core::computeDesktopOrder(items, 0, {});
    CHECK(defaultOrder.size() == 4);
    CHECK(defaultOrder[0] == 0);
    CHECK(defaultOrder[1] == 1);
    CHECK(defaultOrder[2] == 3);
    CHECK(defaultOrder[3] == 2);

    std::array<bool, core::kFileKindCount> rules = { true, true, true, true, false, false, false, false, true };
    const auto ruleOrder = core::computeDesktopOrder(items, 1, rules);
    CHECK(ruleOrder[0] == 0);
    CHECK(ruleOrder[1] == 2); // Document before Archive and Image
    CHECK(ruleOrder[2] == 1);
    CHECK(ruleOrder[3] == 3);
}

void testCategories()
{
    core::CategoryBook book;
    CHECK(book.categories().size() == 3);
    CHECK(book.categories()[2].folded == true);
    CHECK(book.renameCategory(0, L"我的文档"));
    CHECK(book.categories()[0].name == L"我的文档");
    CHECK(book.toggleLocked(0));
    CHECK(!book.renameCategory(0, L"不能改"));
    CHECK(!book.removeCategory(0));
    CHECK(book.addCategory(L"视频", core::kindBit(core::FileKind::Video)));
    CHECK(book.categories().size() == 4);

    const std::wstring data = book.serialize();
    core::CategoryBook restored;
    restored.parse(data);
    CHECK(restored.categories().size() == 4);
    CHECK(restored.categories()[0].name == L"我的文档");
    CHECK(restored.categories()[0].locked == true);
    CHECK(restored.categories()[3].name == L"视频");
    CHECK(restored.categories()[3].typeMask == core::kindBit(core::FileKind::Video));

    std::vector<core::DesktopItem> files(4);
    files[0].extension = L"docx";
    files[1].extension = L"png";
    files[2].extension = L"mp3";
    files[3].extension = L"txt";
    files[3].isSystem = true;
    CHECK(book.fileIndices(0, files).size() == 1);
    CHECK(book.fileIndices(1, files).size() == 1);
    const auto unclassified = book.unclassifiedFileIndices(files);
    CHECK(unclassified.size() == 1);
    CHECK(!unclassified.empty() && unclassified[0] == 2);
}

void testItems()
{
    core::ItemsStore store;
    const std::size_t initial = store.todos().size();
    CHECK(initial == 0);
    core::TodoItem& added = store.addTodo(L"写测试", core::makeDate(2026, 12, 22), true);
    const std::uint32_t id = added.id;
    CHECK(store.filterTodos(core::TodoFilter::Today, core::makeDate(2026, 12, 22)).size() == 1);
    CHECK(store.filterTodos(core::TodoFilter::Important, core::makeDate(2026, 12, 22)).size() == 1);
    CHECK(store.toggleTodoDone(id));
    CHECK(store.filterTodos(core::TodoFilter::Done, core::makeDate(2026, 12, 22)).size() == 1);
    CHECK(store.updateTodo(id, L"写测试2", core::makeDate(2026, 12, 22), core::TodoRepeat::Weekly, L"09:30", true));
    CHECK(core::todoMatchesDate(store.todos().back(), core::makeDate(2026, 12, 29)));

    const std::wstring todoText = store.serializeTodos();
    core::ItemsStore restored;
    restored.parseTodos(todoText);
    CHECK(restored.todos().size() == store.todos().size());
    CHECK(restored.todos().back().title == L"写测试2");
    CHECK(restored.todos().back().reminder == L"09:30");

    const std::size_t noteCount = restored.notes().size();
    core::NoteItem& note = restored.addNote();
    const std::uint32_t noteId = note.id;
    CHECK(restored.updateNote(noteId, L"标题\n换行", L"正文\x1f字段"));
    const std::wstring noteText = restored.serializeNotes();
    core::ItemsStore restoredNotes;
    restoredNotes.parseNotes(noteText);
    CHECK(restoredNotes.notes().size() == noteCount + 1);
    CHECK(restoredNotes.findNote(noteId) != nullptr);
    CHECK(restoredNotes.findNote(noteId)->title == L"标题\n换行");
    CHECK(restoredNotes.findNote(noteId)->body == L"正文\x1f字段");
    CHECK(restoredNotes.removeNote(noteId));
}

void testLunar()
{
    const core::LunarDate cny2024 = core::solarToLunar(2024, 2, 10);
    CHECK(cny2024.valid);
    CHECK(cny2024.year == 2024);
    CHECK(cny2024.month == 1);
    CHECK(cny2024.day == 1);
    CHECK(!cny2024.leapMonth);

    const core::LunarDate cny2025 = core::solarToLunar(2025, 1, 29);
    CHECK(cny2025.valid);
    CHECK(cny2025.month == 1 && cny2025.day == 1);

    const core::LunarDate cny2026 = core::solarToLunar(2026, 2, 17);
    CHECK(cny2026.valid);
    CHECK(cny2026.month == 1 && cny2026.day == 1);

    CHECK(core::lunarDateText(2026, 2, 17) == L"正月初一");
    CHECK(!core::lunarDateText(2026, 12, 22).empty());
    CHECK(core::lunarDayName(10) == L"初十");
    CHECK(core::lunarDayName(20) == L"二十");
    CHECK(core::lunarDayName(30) == L"三十");
}

void testHotkeySpec()
{
    const core::HotkeySpec spec = core::parseHotkey(L"Ctrl+Shift+A");
    CHECK(spec.valid);
    CHECK(spec.modifiers == (core::kHotkeyCtrl | core::kHotkeyShift));
    CHECK(spec.virtualKey == 'A');

    const core::HotkeySpec altDigit = core::parseHotkey(L" alt + 5 ");
    CHECK(altDigit.valid);
    CHECK(altDigit.modifiers == core::kHotkeyAlt);
    CHECK(altDigit.virtualKey == '5');

    const core::HotkeySpec functionKey = core::parseHotkey(L"Win+F12");
    CHECK(functionKey.valid);
    CHECK(functionKey.modifiers == core::kHotkeyWin);
    CHECK(functionKey.virtualKey == 0x7BU);

    CHECK(!core::parseHotkey(L"A").valid);            // missing modifier
    CHECK(!core::parseHotkey(L"Ctrl+Shift").valid);   // missing key
    CHECK(!core::parseHotkey(L"Ctrl+A+B").valid);     // only one key allowed
    CHECK(!core::parseHotkey(L"Ctrl+F13").valid);     // out of range
    CHECK(!core::parseHotkey(L"").valid);
}

} // namespace

void testPartitionBook()
{
    core::PartitionBook book;
    book.ensureDefaults(0, 0, 1920, 1040, 1.25f);
    CHECK(book.boxes.size() == 3);
    CHECK(book.boxes[0].name == L"文档");
    CHECK(book.boxes[0].width == 315 && book.boxes[0].height == 315);
    CHECK(book.boxes[2].x + book.boxes[2].width <= 1920);

    book.boxes[0].x = 123;
    book.boxes[0].collapsed = true;
    book.boxes[0].locked = true;
    book.boxes[0].viewMode = 1;
    const std::wstring text = book.serialize();
    core::PartitionBook parsed;
    CHECK(parsed.parse(text));
    CHECK(parsed.boxes.size() == 3);
    CHECK(parsed.boxes[0].x == 123 && parsed.boxes[0].collapsed && parsed.boxes[0].locked &&
          parsed.boxes[0].viewMode == 1);
    CHECK(!parsed.removeBox(0));
    CHECK(parsed.addBox(L"视频", core::kindBit(core::FileKind::Video), 0, 0, 1920, 1040, 1.25f));
    CHECK(parsed.boxes.size() == 4);
    CHECK(parsed.removeBox(1));
    parsed.resetGeometry(0, 0, 1920, 1040, 1.25f);
    CHECK(parsed.boxes[0].x != 123 && !parsed.boxes[0].collapsed);
}

void testFileSearchIndex()
{
    core::FileSearchIndex::Block block;
    block.add(L"C:\\Users\\测试\\Documents\\报告.docx", false, 1234, 10);
    block.add(L"D:\\Pictures\\Photo.PNG", false, 2048, 20);
    block.add(L"E:\\Projects", true, 0, 30);
    block.add(L"F:\\archive\\pack.zip", false, 4096, 40);

    std::vector<core::FileSearchIndex::Block> blocks;
    blocks.push_back(std::move(block));
    core::FileSearchIndex index;
    index.build(std::move(blocks));
    CHECK(index.entryCount() == 4);

    core::SearchQueryResult all = index.search(L"", 0, 10);
    CHECK(all.totalMatches == 4);
    CHECK(all.entries.size() == 4);

    core::SearchQueryResult doc = index.search(L"报告", 0, 10);
    CHECK(doc.totalMatches == 1);
    CHECK(doc.entries.size() == 1);
    if (doc.entries.size() == 1) {
        CHECK(doc.entries[0].name == L"报告.docx");
        CHECK(doc.entries[0].path == L"C:\\Users\\测试\\Documents\\报告.docx");
        CHECK(doc.entries[0].sizeBytes == 1234);
        CHECK(!doc.entries[0].isDirectory);
    }
    // Plain terms match names only; a term with a separator explicitly searches the path.
    CHECK(index.search(L"DOCUMENTS", 0, 10).totalMatches == 0);
    CHECK(index.search(L"documents\\报告", 0, 10).totalMatches == 1);

    core::SearchQueryResult photo = index.search(L"", 2, 10);
    CHECK(photo.totalMatches == 1);
    CHECK(photo.entries.size() == 1 && photo.entries[0].name == L"Photo.PNG");

    core::SearchQueryResult folder = index.search(L"", 6, 10);
    CHECK(folder.totalMatches == 1);
    CHECK(folder.entries.size() == 1 && folder.entries[0].isDirectory && folder.entries[0].name == L"Projects");

    core::SearchQueryResult docs = index.search(L"", 1, 10);
    CHECK(docs.totalMatches == 1 && docs.entries.size() == 1 && docs.entries[0].name == L"报告.docx");

    core::SearchQueryResult archive = index.search(L"", 3, 10);
    CHECK(archive.totalMatches == 1 && archive.entries.size() == 1 && archive.entries[0].name == L"pack.zip");

    core::SearchQueryResult capped = index.search(L"", 0, 1);
    CHECK(capped.totalMatches == 4);
    CHECK(capped.entries.size() == 1);

    core::SearchQueryResult none = index.search(L"not-present-term", 0, 10);
    CHECK(none.totalMatches == 0 && none.entries.empty());
}

void testMftSearchIndex()
{
    core::MftVolume volume;
    volume.root = L"C:\\";
    volume.addEntry(100, 5, L"Users", true, 10);   // root child directory
    volume.addEntry(101, 100, L"Alice", true, 11);
    volume.addEntry(102, 101, L"Report.TXT", false, 12);
    volume.addEntry(103, 101, L"Photo.PNG", false, 13);
    volume.addEntry(104, 101, L"App.lnk", false, 14);
    volume.addEntry(105, 101, L"pack.zip", false, 15);
    volume.addEntry(106, 101, L"Orphan.bin", false, 16); // no category match in Image
    volume.finalize();

    std::vector<core::MftVolume> volumes;
    volumes.push_back(std::move(volume));
    core::MftSearchIndex index;
    index.build(std::move(volumes));
    CHECK(index.entryCount() == 7);

    core::SearchQueryResult all = index.search(L"", 0, 100);
    CHECK(all.totalMatches == 7);
    CHECK(all.entries.size() == 7);

    core::SearchQueryResult byName = index.search(L"REPORT", 0, 100);
    CHECK(byName.totalMatches == 1);
    CHECK(byName.entries.size() == 1);
    if (byName.entries.size() == 1) {
        CHECK(byName.entries[0].name == L"Report.TXT");
        CHECK(byName.entries[0].path == L"C:\\Users\\Alice\\Report.TXT");
        CHECK(byName.entries[0].sizeBytes == core::kUnknownFileSize);
        CHECK(byName.entries[0].modifiedSinceEpoch == 12);
        CHECK(!byName.entries[0].isDirectory);
    }

    core::SearchQueryResult byParent = index.search(L"alice", 0, 100);
    // Searching a folder name returns the folder itself, not every descendant.
    CHECK(byParent.totalMatches == 1);
    CHECK(byParent.entries.size() == 1);
    if (byParent.entries.size() == 1) {
        CHECK(byParent.entries[0].name == L"Alice");
        CHECK(byParent.entries[0].isDirectory);
    }
    // An explicit path term searches the full path and can return descendants.
    CHECK(index.search(L"users\\alice", 0, 100).totalMatches == 6);
    CHECK(index.search(L"alice\\report", 0, 100).totalMatches == 1);

    core::SearchQueryResult images = index.search(L"", 2, 100);
    CHECK(images.totalMatches == 1);
    CHECK(images.entries.size() == 1 && images.entries[0].name == L"Photo.PNG");

    core::SearchQueryResult docs = index.search(L"", 1, 100);
    CHECK(docs.totalMatches == 1 && docs.entries[0].name == L"Report.TXT");

    core::SearchQueryResult dirs = index.search(L"", 6, 100);
    CHECK(dirs.totalMatches == 2); // "Users", "Alice"

    core::SearchQueryResult capped = index.search(L"", 0, 2);
    CHECK(capped.totalMatches == 7);
    CHECK(capped.entries.size() == 2);

    core::SearchQueryResult none = index.search(L"missing-term", 0, 100);
    CHECK(none.totalMatches == 0 && none.entries.empty());
}

void testMftFilterAndPaging()
{
    core::MftVolume volume;
    volume.root = L"C:\\";
    volume.addEntry(100, 5, L"Users", true, 10);
    volume.addEntry(101, 100, L"Alice", true, 11);
    volume.addEntry(102, 101, L"Report.TXT", false, 12);
    volume.addEntry(103, 101, L"Photo.PNG", false, 13);
    volume.addEntry(104, 5, L"$Recycle.Bin", true, 14);
    volume.addEntry(105, 104, L"S-1-5-21", true, 15);
    volume.addEntry(106, 105, L"$RABC.pdf", false, 16);
    volume.addEntry(108, 101, L"AppData", true, 17);
    volume.addEntry(109, 108, L"Local", true, 18);
    volume.addEntry(110, 109, L"Temp", true, 19);
    volume.addEntry(111, 110, L"scratch.tmp", false, 20);
    volume.addEntry(113, 101, L"hidden.txt", false, 21, true);
    volume.addEntry(114, 5, L"Windows", true, 22);
    volume.addEntry(115, 114, L"WinSxS", true, 23);
    volume.addEntry(116, 115, L"component.dll", false, 24);
    volume.addEntry(117, 101, L"normal.txt", false, 25);

    core::SearchIndexFilterOptions filter;
    filter.excludeJunkPaths = true;
    filter.excludeHiddenSystem = false;
    volume.finalize(filter);
    CHECK(volume.entryCount() == 16);
    CHECK(volume.visibleEntryCount() == 9);

    std::vector<core::MftVolume> volumes;
    volumes.push_back(std::move(volume));
    core::MftSearchIndex index;
    index.build(std::move(volumes));
    CHECK(index.entryCount() == 9);

    core::SearchQueryResult all = index.search(L"", 0, 100);
    CHECK(all.totalMatches == 9);
    CHECK(all.entries.size() == 9);
    CHECK(index.search(L"recycle", 0, 100).totalMatches == 0);
    CHECK(index.search(L"Scratch", 0, 100).totalMatches == 0);
    CHECK(index.search(L"WinSxS", 0, 100).totalMatches == 0);
    CHECK(index.search(L"hidden", 0, 100).totalMatches == 1);

    core::SearchQueryResult p1 = index.search(L"", 0, 0, 3);
    core::SearchQueryResult p2 = index.search(L"", 0, 3, 3);
    core::SearchQueryResult p3 = index.search(L"", 0, 6, 3);
    core::SearchQueryResult p9 = index.search(L"", 0, 8, 3);
    core::SearchQueryResult p10 = index.search(L"", 0, 9, 3);
    CHECK(p1.totalMatches == 9 && p1.entries.size() == 3);
    CHECK(p2.totalMatches == 9 && p2.entries.size() == 3);
    CHECK(p3.totalMatches == 9 && p3.entries.size() == 3);
    CHECK(p9.totalMatches == 9 && p9.entries.size() == 1);
    CHECK(p10.totalMatches == 9 && p10.entries.empty());

    core::MftVolume hiddenVolume;
    hiddenVolume.root = L"C:\\";
    hiddenVolume.addEntry(100, 5, L"Users", true, 10);
    hiddenVolume.addEntry(101, 100, L"Alice", true, 11);
    hiddenVolume.addEntry(113, 101, L"hidden.txt", false, 21, true);
    hiddenVolume.addEntry(117, 101, L"normal.txt", false, 25);
    core::SearchIndexFilterOptions excludeHidden;
    excludeHidden.excludeJunkPaths = true;
    excludeHidden.excludeHiddenSystem = true;
    hiddenVolume.finalize(excludeHidden);
    CHECK(hiddenVolume.visibleEntryCount() == 3);
    std::vector<core::MftVolume> hiddenVolumes;
    hiddenVolumes.push_back(std::move(hiddenVolume));
    core::MftSearchIndex hiddenIndex;
    hiddenIndex.build(std::move(hiddenVolumes));
    CHECK(hiddenIndex.search(L"hidden", 0, 100).totalMatches == 0);
    CHECK(hiddenIndex.search(L"normal", 0, 100).totalMatches == 1);
}

void testSearchQueryAndFilters()
{
    core::SearchQuery parsed = core::parseSearchQuery(L"\"annual report\" ext:txt,MD size:>10kb");
    CHECK(parsed.terms.size() == 1);
    if (parsed.terms.size() == 1) {
        CHECK(parsed.terms[0].text == L"annual report");
        CHECK(!parsed.terms[0].wildcard);
    }
    CHECK(parsed.extensions.size() == 2);
    if (parsed.extensions.size() == 2) {
        CHECK(parsed.extensions[0] == L"txt");
        CHECK(parsed.extensions[1] == L"md");
    }
    CHECK(parsed.hasSizeFilter);
    CHECK(parsed.sizeMin == 10ULL * 1024ULL + 1ULL);
    CHECK(parsed.sizeMax == 0xFFFFFFFFFFFFFFFFULL);

    core::SearchQuery wild = core::parseSearchQuery(L"rep*?.txt data");
    CHECK(wild.terms.size() == 2);
    if (wild.terms.size() == 2) {
        CHECK(wild.terms[0].wildcard);
        CHECK(wild.terms[1].text == L"data");
    }
    const std::vector<std::wstring> literals = core::queryHighlightLiterals(wild);
    CHECK(literals.size() == 3);
    if (literals.size() == 3) {
        CHECK(literals[0] == L"rep");
        CHECK(literals[1] == L".txt");
        CHECK(literals[2] == L"data");
    }

    CHECK(core::wildcardMatch(L"*.txt", 5, L"report.txt", 10));
    CHECK(!core::wildcardMatch(L"*.txt", 5, L"report.txt.bak", 14));
    CHECK(core::wildcardMatch(L"rep?rt.*", 8, L"report.txt", 10));
    CHECK(core::wildcardMatch(L"*report*", 8, L"annual_report_final.pdf", 24));

    core::SearchQuery upper = core::parseSearchQuery(L"size:<1mb date:2026-12-01 path:\"C:/Users/Alice\"");
    CHECK(upper.hasSizeFilter && upper.sizeMax == 1024ULL * 1024ULL - 1ULL);
    CHECK(upper.hasDateFilter && upper.dateMin > 0);
    CHECK(upper.pathPrefix == L"c:\\users\\alice\\");
    CHECK(core::queryExtensionMatches(upper, L"photo.png", 9, false));
    core::SearchQuery onlyTxt = core::parseSearchQuery(L"ext:.txt");
    CHECK(!core::queryExtensionMatches(onlyTxt, L"users", 5, true));
    CHECK(core::queryExtensionMatches(onlyTxt, L"report.txt", 10, false));
    CHECK(!core::queryExtensionMatches(onlyTxt, L"photo.png", 9, false));

    // Multi-term AND, wildcard, extension, path, size and date through the MFT index.
    core::MftVolume volume;
    volume.root = L"C:\\";
    // MFT records below 16 are reserved for root metadata, so use realistic ids.
    volume.addEntry(16, 5, L"Work", true, 1000);
    volume.addEntry(17, 16, L"Reports", true, 1001);
    volume.addEntry(18, 17, L"Annual Report.txt", false, 2000);
    volume.addEntry(19, 17, L"Annual Summary.txt", false, 2000);
    volume.addEntry(20, 17, L"Annual Report.png", false, 2000);
    volume.addEntry(21, 5, L"Other", true, 2001);
    volume.addEntry(22, 21, L"Annual Report - Copy.txt", false, 2000);
    volume.finalize();
    std::vector<core::MftVolume> volumes;
    volumes.push_back(std::move(volume));
    core::MftSearchIndex index;
    index.build(std::move(volumes));

    auto searchQ = [&index](const wchar_t* text) {
        return index.search(core::parseSearchQuery(text), 0, 0, 100);
    };
    CHECK(searchQ(L"work").totalMatches == 1);
    CHECK(searchQ(L"work\\reports\\").totalMatches == 3);
    CHECK(searchQ(L"work\\reports").totalMatches == 4);
    CHECK(searchQ(L"annual report").totalMatches == 3);
    CHECK(searchQ(L"annual ext:txt").totalMatches == 3);
    CHECK(searchQ(L"annual ext:txt path:\"C:\\Work\"").totalMatches == 2);
    CHECK(searchQ(L"annual *.png").totalMatches == 1);
    const core::SearchQuery sizeQuery = core::parseSearchQuery(L"annual size:>1kb");
    core::FileSizeResolver resolver = [](const std::wstring& path, unsigned long long& size) {
        size = path.find(L"Annual Report.txt") != std::wstring::npos ? 4096ULL : 512ULL;
        return true;
    };
    const core::SearchQueryResult sized = index.search(sizeQuery, 0, 0, 100, &resolver);
    CHECK(sized.totalMatches == 1);
    if (sized.entries.size() == 1) {
        CHECK(sized.entries[0].name == L"Annual Report.txt");
        CHECK(sized.entries[0].sizeBytes == 4096ULL);
    }
    CHECK(searchQ(L"annual date:>2030-01-01").totalMatches == 0);
}

void testSensitiveDetector()
{
    using core::SensitiveWordBox;
    auto word = [](std::wstring text, int left, int right) {
        SensitiveWordBox box;
        box.text = std::move(text);
        box.left = left;
        box.right = right;
        box.top = 10;
        box.bottom = 30;
        return box;
    };

    std::vector<std::vector<SensitiveWordBox>> lines;
    // Mobile number split across OCR words.
    lines.push_back({ word(L"电话", 0, 40), word(L"138", 50, 90), word(L"0013", 92, 132), word(L"8000", 134, 176) });
    // 18-char ID ending with X plus an unrelated date.
    lines.push_back({ word(L"证件", 0, 40), word(L"42010619900101123X", 50, 260), word(L"2026-12-22", 300, 430) });
    // E-mail split at the at-sign.
    lines.push_back({ word(L"邮箱", 0, 40), word(L"qingya.studio", 50, 190), word(L"@", 190, 202),
                      word(L"example.com", 202, 340) });
    // Dashed bank card.
    lines.push_back({ word(L"6222-0202-0000-1234", 10, 300) });
    // Not sensitive: short numbers, a version and a plain decimal.
    lines.push_back({ word(L"第12章", 0, 70), word(L"v2.3.1", 80, 140), word(L"3.14159", 150, 230) });

    const std::vector<core::SensitiveRect> regions = core::detectSensitiveRegions(lines);
    CHECK(regions.size() == 4);
    if (regions.size() == 4) {
        bool hasPhone = false;
        bool hasId = false;
        bool hasEmail = false;
        bool hasBank = false;
        for (const core::SensitiveRect& rect : regions) {
            if (rect.top == 10 && rect.left == 50 && rect.right == 176) {
                hasPhone = true;
            } else if (rect.top == 10 && rect.left == 50 && rect.right == 260) {
                hasId = true;
            } else if (rect.top == 10 && rect.left == 50 && rect.right == 340) {
                hasEmail = true;
            } else if (rect.top == 10 && rect.left == 10 && rect.right == 300) {
                hasBank = true;
            }
        }
        CHECK(hasPhone);
        CHECK(hasId);
        CHECK(hasEmail);
        CHECK(hasBank);
    }
}

int main()
{
    testSettings();
    testDesktopOrder();
    testCategories();
    testItems();
    testLunar();
    testHotkeySpec();
    testPartitionBook();
    testFileSearchIndex();
    testMftSearchIndex();
    testMftFilterAndPaging();
    testSearchQueryAndFilters();
    testSensitiveDetector();
    if (g_failures == 0) {
        std::printf("core_tests: all passed\n");
        return 0;
    }
    std::printf("core_tests: %d failure(s)\n", g_failures);
    return 1;
}