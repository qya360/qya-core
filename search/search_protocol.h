#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "search/file_entry.h"

namespace infra::ipc {

enum class MessageType : std::uint16_t {
    BuildIndex = 1,
    Search = 2,
    Quit = 3,
    IndexReady = 101,
    SearchResult = 102,
    Error = 103,
    Ack = 104,
    IndexProgress = 105,
};

// --- Main process -> search service -----------------------------------------
struct BuildIndexRequest {
    // 0 = index every fixed drive with no entry cap.
    std::uint32_t maxEntries = 0;
    // bit0: exclude hidden/system attributes; default junk-path filter is always on.
    std::uint32_t flags = 0;
    // Explicit DB file path; empty uses the default local app data DB.
    std::wstring databasePath;
};

std::vector<std::uint8_t> encodeBuildIndex(const BuildIndexRequest& request);
bool decodeBuildIndex(const std::vector<std::uint8_t>& payload, BuildIndexRequest& out);

std::vector<std::uint8_t> encodeSearchRequest(std::uint32_t requestId, const std::wstring& query,
                                              std::uint32_t category = 0, std::uint32_t maxResults = 5000,
                                              std::uint32_t offset = 0);
bool decodeSearchRequest(const std::vector<std::uint8_t>& payload, std::uint32_t& requestId, std::wstring& query,
                         std::uint32_t& category, std::uint32_t& maxResults, std::uint32_t& offset);

// --- Search service -> main process -----------------------------------------
struct IndexReady {
    std::uint32_t totalEntries = 0;
    std::uint32_t buildMs = 0;
};

std::vector<std::uint8_t> encodeIndexReady(const IndexReady& ready);
bool decodeIndexReady(const std::vector<std::uint8_t>& payload, IndexReady& out);

struct IndexProgress {
    std::uint64_t scanned = 0;
};

std::vector<std::uint8_t> encodeIndexProgress(const IndexProgress& progress);
bool decodeIndexProgress(const std::vector<std::uint8_t>& payload, IndexProgress& out);

struct SearchResult {
    std::uint32_t requestId = 0;
    // Total matches in the service index; entries may be capped for transfer.
    std::uint64_t totalMatches = 0;
    std::vector<core::FileEntry> entries;
};

std::vector<std::uint8_t> encodeSearchResult(const SearchResult& result);
bool decodeSearchResult(const std::vector<std::uint8_t>& payload, SearchResult& out);

std::vector<std::uint8_t> encodeError(const std::wstring& message);
bool decodeError(const std::vector<std::uint8_t>& payload, std::wstring& message);

// Maximum entries accepted in one result frame; guards against corrupt payloads.
constexpr std::size_t kMaxEntriesPerFrame = 200000;

} // namespace infra::ipc