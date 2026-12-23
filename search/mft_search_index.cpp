#include "search/mft_search_index.h"

#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <limits>
#include <utility>

#include "desktop/desktop_rules.h"

namespace core {

namespace {

bool containsSubstring(const wchar_t* haystack, std::size_t hayLength, const wchar_t* needle,
                       std::size_t needleLength)
{
    if (needleLength == 0) {
        return true;
    }
    if (needleLength > hayLength) {
        return false;
    }
    const wchar_t first = needle[0];
    const std::size_t limit = hayLength - needleLength;
    for (std::size_t i = 0; i <= limit; ++i) {
        if (haystack[i] == first &&
            (needleLength == 1 || std::wmemcmp(haystack + i, needle, needleLength) == 0)) {
            return true;
        }
    }
    return false;
}

wchar_t toLower(wchar_t ch)
{
    if (ch >= L'A' && ch <= L'Z') {
        return static_cast<wchar_t>(ch - L'A' + L'a');
    }
    if (ch < 128) {
        return ch;
    }
    return static_cast<wchar_t>(std::towlower(ch));
}

} // namespace

std::vector<std::wstring> splitSearchTerms(const std::wstring& query)
{
    std::vector<std::wstring> terms;
    std::wstring current;
    for (wchar_t ch : query) {
        if (std::iswspace(ch) != 0) {
            if (!current.empty()) {
                terms.push_back(std::move(current));
                current.clear();
            }
        } else {
            current.push_back(toLower(ch));
        }
    }
    if (!current.empty()) {
        terms.push_back(std::move(current));
    }
    return terms;
}

void MftVolume::addEntry(std::uint32_t recordNumber, std::uint32_t parentRecord, std::wstring_view name,
                         bool isDirectory, std::int64_t modifiedEpoch, bool hiddenSystem)
{
    if (name.empty() || name.size() > 0xFFFFu) {
        return;
    }
    const std::uint32_t offset = static_cast<std::uint32_t>(names_.size());
    const std::size_t length = name.size();
    names_.resize(names_.size() + length);
    lowerNames_.resize(lowerNames_.size() + length);
    wchar_t* nameDst = names_.data() + offset;
    wchar_t* lowerDst = lowerNames_.data() + offset;
    for (std::size_t i = 0; i < length; ++i) {
        const wchar_t ch = name[i];
        nameDst[i] = ch;
        lowerDst[i] = toLower(ch);
    }
    MftEntry entry;
    entry.recordNumber = recordNumber;
    entry.parentRecord = parentRecord;
    entry.nameOffset = offset;
    entry.nameLength = static_cast<std::uint16_t>(name.size());
    entry.modifiedEpoch = modifiedEpoch;
    entry.isDirectory = isDirectory ? 1 : 0;
    entry.kind = static_cast<std::uint8_t>(classifyFileName(name, isDirectory));
    entry.hiddenSystem = hiddenSystem ? 1 : 0;
    entries_.push_back(entry);
    if (recordNumber > maxRecord_) {
        maxRecord_ = recordNumber;
    }
}

std::size_t MftVolume::visibleEntryCount() const
{
    std::size_t count = 0;
    for (const MftEntry& entry : entries_) {
        if (entry.excluded == 0) {
            ++count;
        }
    }
    return count;
}

void MftVolume::reserveEntries(std::size_t entryCount)
{
    entries_.reserve(entryCount);
    names_.reserve(entryCount * 16);
    lowerNames_.reserve(entryCount * 16);
}

bool MftVolume::entryAt(std::size_t index, MftEntryView& out) const
{
    if (index >= entries_.size()) {
        return false;
    }
    const MftEntry& entry = entries_[index];
    out.recordNumber = entry.recordNumber;
    out.parentRecord = entry.parentRecord;
    out.name = names_.data() + entry.nameOffset;
    out.nameLength = entry.nameLength;
    out.modifiedEpoch = entry.modifiedEpoch;
    out.isDirectory = entry.isDirectory != 0;
    out.hiddenSystem = entry.hiddenSystem != 0;
    return true;
}

bool MftVolume::applyUsnChanges(const std::vector<MftUsnChange>& changes, const SearchIndexFilterOptions& filter)
{
    if (changes.empty()) {
        return true;
    }
    constexpr std::uint32_t kMaxDirectMapRecord = 50000000u;
    if (!mapsBuilt_) {
        if (maxRecord_ > kMaxDirectMapRecord) {
            return false;
        }
        recordToEntry_.assign(static_cast<std::size_t>(maxRecord_) + 1u, -1);
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            const MftEntry& entry = entries_[i];
            std::int32_t& slot = recordToEntry_[entry.recordNumber];
            if (slot < 0 ||
                (entries_[static_cast<std::size_t>(slot)].isDirectory == 0 && entry.isDirectory != 0)) {
                slot = static_cast<std::int32_t>(i);
            }
        }
    }
    for (const MftUsnChange& change : changes) {
        if (change.recordNumber == 0 || change.recordNumber > kMaxDirectMapRecord) {
            return false;
        }
        if (change.recordNumber > maxRecord_) {
            maxRecord_ = change.recordNumber;
        }
        if (recordToEntry_.size() <= change.recordNumber) {
            recordToEntry_.resize(static_cast<std::size_t>(change.recordNumber) + 1u, -1);
        }
        std::int32_t& slot = recordToEntry_[change.recordNumber];
        if (change.deleted) {
            if (slot >= 0) {
                const std::size_t index = static_cast<std::size_t>(slot);
                const std::size_t last = entries_.size() - 1;
                if (index != last) {
                    entries_[index] = entries_[last];
                    recordToEntry_[entries_[index].recordNumber] = static_cast<std::int32_t>(index);
                }
                entries_.pop_back();
                if (recordToEntry_.size() > change.recordNumber) {
                    recordToEntry_[change.recordNumber] = -1;
                }
                if (!entries_.empty() && index < entries_.size() &&
                    entries_[index].recordNumber == change.recordNumber) {
                    recordToEntry_[change.recordNumber] = static_cast<std::int32_t>(index);
                }
            }
            continue;
        }
        if (change.name.empty() || change.name.size() > 0xFFFFu) {
            continue;
        }
        if (slot >= 0) {
            MftEntry& entry = entries_[static_cast<std::size_t>(slot)];
            const std::uint32_t offset = static_cast<std::uint32_t>(names_.size());
            const std::size_t length = change.name.size();
            names_.resize(names_.size() + length);
            lowerNames_.resize(lowerNames_.size() + length);
            for (std::size_t i = 0; i < length; ++i) {
                names_[offset + i] = change.name[i];
                lowerNames_[offset + i] = toLower(change.name[i]);
            }
            entry.parentRecord = change.parentRecord;
            entry.nameOffset = offset;
            entry.nameLength = static_cast<std::uint16_t>(length);
            entry.modifiedEpoch = change.modifiedEpoch;
            entry.isDirectory = change.isDirectory ? 1 : 0;
            entry.kind = static_cast<std::uint8_t>(classifyFileName(change.name, change.isDirectory));
            entry.hiddenSystem = change.hiddenSystem ? 1 : 0;
        } else {
            addEntry(change.recordNumber, change.parentRecord, change.name, change.isDirectory,
                     change.modifiedEpoch, change.hiddenSystem);
            recordToEntry_[change.recordNumber] = static_cast<std::int32_t>(entries_.size() - 1);
        }
    }
    mapsBuilt_ = false;
    finalize(filter);
    return true;
}

void MftVolume::finalize(const SearchIndexFilterOptions& filter)
{
    if (entries_.empty()) {
        dirPaths_.clear();
        std::wstring rootLower = root;
        for (wchar_t& ch : rootLower) {
            ch = toLower(ch);
        }
        if (!rootLower.empty() && rootLower.back() != L'\\') {
            rootLower.push_back(L'\\');
        }
        dirPaths_.push_back(DirPath{ 0, static_cast<std::uint32_t>(rootLower.size()), 0 });
        dirPathChars_.assign(rootLower.begin(), rootLower.end());
        return;
    }
    // Guard against an implausibly sparse record space; normal NTFS volumes stay
    // well under this bound (the largest volume here peaks around 1.4M records).
    constexpr std::uint32_t kMaxDirectMapRecord = 50000000u;
    if (maxRecord_ > kMaxDirectMapRecord) {
        mapsBuilt_ = false;
        return;
    }

    std::vector<std::int32_t> recordToEntry(static_cast<std::size_t>(maxRecord_) + 1u, -1);
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        const MftEntry& entry = entries_[i];
        std::int32_t& slot = recordToEntry[entry.recordNumber];
        if (slot < 0 || (entries_[static_cast<std::size_t>(slot)].isDirectory == 0 && entry.isDirectory != 0)) {
            slot = static_cast<std::int32_t>(i);
        }
    }
    recordToEntry_ = std::move(recordToEntry);
    recordToDirId_.assign(static_cast<std::size_t>(maxRecord_) + 1u, -1);

    // Root directory path id 0. `root` is like L"C:\\".
    std::wstring rootLower = root;
    for (wchar_t& ch : rootLower) {
        ch = toLower(ch);
    }
    if (!rootLower.empty() && rootLower.back() != L'\\') {
        rootLower.push_back(L'\\');
    }
    dirPaths_.clear();
    dirPathChars_.clear();
    dirPaths_.reserve(entries_.size() / 8 + 8);
    dirPathChars_.reserve(entries_.size() * 4 + rootLower.size());
    for (wchar_t ch : rootLower) {
        dirPathChars_.push_back(ch);
    }
    dirPaths_.push_back(DirPath{ 0, static_cast<std::uint32_t>(rootLower.size()), 0 });

    for (const MftEntry& entry : entries_) {
        if (entry.isDirectory != 0) {
            buildDirectoryPath(entry.recordNumber, 0, filter);
        }
    }

    for (MftEntry& entry : entries_) {
        const MftEntry* parent = nullptr;
        if (entry.parentRecord <= maxRecord_ && entry.parentRecord != entry.recordNumber) {
            const std::int32_t index = recordToEntry_[entry.parentRecord];
            if (index >= 0) {
                parent = &entries_[static_cast<std::size_t>(index)];
            }
        }
        if (parent != nullptr && parent->isDirectory != 0 && parent->recordNumber <= maxRecord_) {
            const std::int32_t dirId = recordToDirId_[parent->recordNumber];
            entry.dirId = dirId >= 0 ? static_cast<std::uint32_t>(dirId) : 0u;
        } else {
            entry.dirId = 0;
        }
        if (entry.isDirectory != 0) {
            const std::int32_t ownDir = recordToDirId_[entry.recordNumber];
            entry.excluded = ownDir >= 0 ? dirPaths_[static_cast<std::size_t>(ownDir)].excluded : 0;
        } else {
            bool excluded = entry.dirId < dirPaths_.size() && dirPaths_[entry.dirId].excluded != 0;
            if (!excluded && filter.excludeJunkPaths) {
                excluded = isExcludedJunkFileName(lowerNames_.data() + entry.nameOffset, entry.nameLength);
            }
            if (!excluded && filter.excludeHiddenSystem) {
                excluded = entry.hiddenSystem != 0;
            }
            entry.excluded = excluded ? 1 : 0;
        }
    }
    mapsBuilt_ = true;
}

std::uint32_t MftVolume::buildDirectoryPath(std::uint32_t recordNumber, int depth,
                                            const SearchIndexFilterOptions& filter)
{
    if (recordNumber > maxRecord_ || depth > 128) {
        return 0;
    }
    const std::int32_t existing = recordToDirId_[recordNumber];
    if (existing >= 0) {
        return static_cast<std::uint32_t>(existing);
    }
    const std::int32_t entryIndex = recordToEntry_[recordNumber];
    if (entryIndex < 0) {
        return 0;
    }
    const MftEntry& entry = entries_[static_cast<std::size_t>(entryIndex)];
    if (entry.isDirectory == 0) {
        return 0;
    }
    std::uint32_t parentId = 0;
    if (entry.parentRecord != recordNumber && entry.parentRecord != 0 && entry.parentRecord != 5u &&
        entry.parentRecord <= maxRecord_) {
        parentId = buildDirectoryPath(entry.parentRecord, depth + 1, filter);
    }
    const DirPath parentPath = dirPaths_[parentId];
    const std::uint32_t offset = static_cast<std::uint32_t>(dirPathChars_.size());
    for (std::uint32_t i = 0; i < parentPath.length; ++i) {
        dirPathChars_.push_back(dirPathChars_[parentPath.offset + i]);
    }
    for (std::uint16_t i = 0; i < entry.nameLength; ++i) {
        dirPathChars_.push_back(lowerNames_[entry.nameOffset + i]);
    }
    dirPathChars_.push_back(L'\\');
    const std::uint32_t length = static_cast<std::uint32_t>(dirPathChars_.size()) - offset;
    bool excluded = parentPath.excluded != 0;
    if (!excluded && filter.excludeHiddenSystem && entry.hiddenSystem != 0) {
        excluded = true;
    }
    if (!excluded && filter.excludeJunkPaths) {
        excluded = isExcludedJunkDirectoryPath(dirPathChars_.data() + offset, length);
    }
    const std::uint32_t id = static_cast<std::uint32_t>(dirPaths_.size());
    dirPaths_.push_back(DirPath{ offset, length, excluded ? static_cast<std::uint8_t>(1) : static_cast<std::uint8_t>(0) });
    recordToDirId_[recordNumber] = static_cast<std::int32_t>(id);
    return id;
}

std::wstring MftVolume::buildFullPath(const MftEntry& entry) const
{
    struct Segment {
        std::uint32_t offset;
        std::uint16_t length;
    };
    std::vector<Segment> segments;
    segments.reserve(12);
    segments.push_back(Segment{ entry.nameOffset, entry.nameLength });
    if (mapsBuilt_) {
        std::uint32_t record = entry.parentRecord;
        for (int depth = 0; depth < 128 && record <= maxRecord_; ++depth) {
            if (record < 16u) {
                break;
            }
            const std::int32_t index = recordToEntry_[record];
            if (index < 0) {
                break;
            }
            const MftEntry& parent = entries_[static_cast<std::size_t>(index)];
            if (parent.recordNumber == record) {
                segments.push_back(Segment{ parent.nameOffset, parent.nameLength });
                if (parent.parentRecord == record || parent.parentRecord < 16u) {
                    break;
                }
                record = parent.parentRecord;
            } else {
                break;
            }
        }
    }
    std::wstring out = root;
    if (!out.empty() && out.back() != L'\\') {
        out.push_back(L'\\');
    }
    for (std::size_t i = segments.size(); i > 0; --i) {
        const Segment& segment = segments[i - 1];
        out.append(names_.data() + segment.offset, segment.length);
        if (i > 1) {
            out.push_back(L'\\');
        }
    }
    return out;
}

void MftVolume::search(const SearchQuery& query, std::uint32_t category, std::size_t& skipRemaining,
                       std::size_t maxResults, SearchQueryResult& result, const FileSizeResolver* sizeResolver) const
{
    if (!mapsBuilt_ && dirPaths_.empty()) {
        return;
    }
    const std::vector<QueryTerm>& terms = query.terms;

    for (const MftEntry& entry : entries_) {
        if (entry.excluded != 0) {
            continue;
        }
        if (!kindMatchesSearchCategory(static_cast<FileKind>(entry.kind), category)) {
            continue;
        }
        const wchar_t* lowerName = lowerNames_.data() + entry.nameOffset;
        const std::size_t nameLength = entry.nameLength;
        const bool isDirectory = entry.isDirectory != 0;
        if (!queryExtensionMatches(query, lowerName, nameLength, isDirectory)) {
            continue;
        }
        if (!queryDateMatches(query, entry.modifiedEpoch)) {
            continue;
        }
        const DirPath dirPath = dirPaths_[entry.dirId < dirPaths_.size() ? entry.dirId : 0u];
        const wchar_t* dirPtr = dirPath.length > 0 ? dirPathChars_.data() + dirPath.offset : L"";
        const std::wstring_view dirView(dirPtr, dirPath.length);
        if (!query.pathPrefix.empty() && !lowerStartsWith(dirView, query.pathPrefix)) {
            continue;
        }

        bool builtFull = false;
        std::wstring fullPath;
        std::wstring fullLower;
        auto ensureFull = [&]() -> const std::wstring& {
            if (!builtFull) {
                fullPath = buildFullPath(entry);
                fullLower.clear();
                appendLowerSearch(fullLower, fullPath);
                builtFull = true;
            }
            return fullPath;
        };

        bool matched = true;
        for (const QueryTerm& term : terms) {
            const bool pathTerm = term.text.find(L'\\') != std::wstring::npos ||
                                  term.text.find(L'/') != std::wstring::npos;
            if (pathTerm) {
                ensureFull();
                const bool pathMatched =
                    term.wildcard ? wildcardMatch(term.text.data(), term.text.size(), fullLower.data(), fullLower.size())
                                  : containsLower(fullLower, term.text);
                if (!pathMatched) {
                    matched = false;
                    break;
                }
                continue;
            }
            if (term.wildcard) {
                if (wildcardMatch(term.text.data(), term.text.size(), lowerName, nameLength)) {
                    continue;
                }
            } else if (containsSubstring(lowerName, nameLength, term.text.data(), term.text.size())) {
                continue;
            }
            matched = false;
            break;
        }
        if (!matched) {
            continue;
        }

        unsigned long long resolvedSize = kUnknownFileSize;
        if (query.hasSizeFilter) {
            if (isDirectory || sizeResolver == nullptr) {
                continue;
            }
            const std::wstring& path = ensureFull();
            unsigned long long size = 0;
            if (!(*sizeResolver)(path, size)) {
                continue;
            }
            if (size < query.sizeMin || size > query.sizeMax) {
                continue;
            }
            resolvedSize = size;
        }

        ++result.totalMatches;
        if (skipRemaining > 0) {
            --skipRemaining;
            continue;
        }
        if (result.entries.size() >= maxResults) {
            continue;
        }
        FileEntry file;
        file.name.assign(names_.data() + entry.nameOffset, entry.nameLength);
        file.path = builtFull ? std::move(fullPath) : buildFullPath(entry);
        file.isDirectory = isDirectory;
        file.sizeBytes = isDirectory ? 0ULL : resolvedSize;
        file.modifiedSinceEpoch = entry.modifiedEpoch;
        result.entries.push_back(std::move(file));
    }
}

void MftSearchIndex::build(std::vector<MftVolume>&& volumes)
{
    volumes_ = std::move(volumes);
    entryCount_ = 0;
    for (const MftVolume& volume : volumes_) {
        entryCount_ += volume.visibleEntryCount();
    }
}

SearchQueryResult MftSearchIndex::search(const SearchQuery& query, std::uint32_t category, std::size_t offset,
                                         std::size_t maxResults, const FileSizeResolver* sizeResolver) const
{
    SearchQueryResult result;
    std::size_t skipRemaining = offset;
    for (const MftVolume& volume : volumes_) {
        volume.search(query, category, skipRemaining, maxResults, result, sizeResolver);
    }
    return result;
}

SearchQueryResult MftSearchIndex::search(const std::wstring& query, std::uint32_t category, std::size_t offset,
                                         std::size_t maxResults) const
{
    return search(parseSearchQuery(query), category, offset, maxResults, nullptr);
}

} // namespace core