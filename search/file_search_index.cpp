#include "search/file_search_index.h"

#include <cwctype>

#include "desktop/desktop_rules.h"

namespace core {

void FileSearchIndex::Block::reserve(std::size_t entryCount, std::size_t charCount)
{
    entries.reserve(entryCount);
    paths.reserve(charCount);
    lowerPaths.reserve(charCount);
}

void FileSearchIndex::Block::add(std::wstring_view path, bool isDirectory, std::uint64_t sizeBytes,
                                 std::int64_t modifiedEpoch)
{
    if (path.size() > 0xFFFFFFFFULL) {
        return;
    }
    const std::uint32_t offset = static_cast<std::uint32_t>(paths.size());
    const std::uint32_t length = static_cast<std::uint32_t>(path.size());
    paths.insert(paths.end(), path.begin(), path.end());
    lowerPaths.resize(lowerPaths.size() + length);
    for (std::uint32_t i = 0; i < length; ++i) {
        lowerPaths[offset + i] = static_cast<wchar_t>(std::towlower(path[i]));
    }
    const std::size_t slash = path.find_last_of(L"\\/");
    const std::wstring_view name = slash == std::wstring_view::npos ? path : path.substr(slash + 1);
    const FileKind kind = classifyFileName(name, isDirectory);

    EntryRef ref;
    ref.pathOffset = offset;
    ref.pathLength = length;
    ref.sizeBytes = sizeBytes;
    ref.modifiedEpoch = modifiedEpoch;
    ref.kind = static_cast<std::uint8_t>(kind);
    ref.isDirectory = isDirectory ? 1 : 0;
    entries.push_back(ref);
}

void FileSearchIndex::build(std::vector<Block>&& blocks)
{
    blocks_ = std::move(blocks);
    entryCount_ = 0;
    for (const Block& block : blocks_) {
        entryCount_ += block.entries.size();
    }
}

SearchQueryResult FileSearchIndex::search(const SearchQuery& query, std::uint32_t category, std::size_t offset,
                                          std::size_t maxResults) const
{
    SearchQueryResult result;
    std::size_t skipRemaining = offset;
    for (const Block& block : blocks_) {
        const wchar_t* lower = block.lowerPaths.data();
        const wchar_t* original = block.paths.data();
        for (const EntryRef& ref : block.entries) {
            const FileKind kind = static_cast<FileKind>(ref.kind);
            if (!kindMatchesSearchCategory(kind, category)) {
                continue;
            }
            const bool isDirectory = ref.isDirectory != 0;
            const wchar_t* lowerFull = lower + ref.pathOffset;
            const std::wstring_view lowerFullView(lowerFull, ref.pathLength);
            if (!query.pathPrefix.empty() && !lowerStartsWith(lowerFullView, query.pathPrefix)) {
                continue;
            }
            if (!queryDateMatches(query, ref.modifiedEpoch)) {
                continue;
            }
            if (query.hasSizeFilter) {
                if (isDirectory || ref.sizeBytes < query.sizeMin || ref.sizeBytes > query.sizeMax) {
                    continue;
                }
            }
            const wchar_t* slashPtr = nullptr;
            for (std::size_t i = ref.pathLength; i > 0; --i) {
                if (lowerFull[i - 1] == L'\\' || lowerFull[i - 1] == L'/') {
                    slashPtr = lowerFull + i - 1;
                    break;
                }
            }
            const wchar_t* lowerName = slashPtr != nullptr ? slashPtr + 1 : lowerFull;
            const std::size_t nameLength =
                slashPtr != nullptr ? static_cast<std::size_t>((lowerFull + ref.pathLength) - lowerName) : ref.pathLength;
            if (!queryExtensionMatches(query, lowerName, nameLength, isDirectory)) {
                continue;
            }
            if (!queryTextMatches(query, std::wstring_view(lowerName, nameLength), lowerFullView)) {
                continue;
            }
            ++result.totalMatches;
            if (skipRemaining > 0) {
                --skipRemaining;
                continue;
            }
            if (result.entries.size() >= maxResults) {
                continue;
            }
            const std::wstring path(original + ref.pathOffset, ref.pathLength);
            const std::size_t slash = path.find_last_of(L"\\/");
            FileEntry entry;
            entry.name = slash == std::wstring::npos ? path : path.substr(slash + 1);
            entry.path = path;
            entry.isDirectory = isDirectory;
            entry.sizeBytes = ref.sizeBytes;
            entry.modifiedSinceEpoch = ref.modifiedEpoch;
            result.entries.push_back(std::move(entry));
        }
    }
    return result;
}

SearchQueryResult FileSearchIndex::search(const std::wstring& query, std::uint32_t category, std::size_t offset,
                                          std::size_t maxResults) const
{
    return search(parseSearchQuery(query), category, offset, maxResults);
}

} // namespace core