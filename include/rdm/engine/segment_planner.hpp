#pragma once

#include "rdm/downloads/download_types.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace rdm::engine {

class SegmentPlanner {
public:
    static constexpr std::uint64_t kDefaultMinSegmentSize = 512ULL * 1024ULL;
    static constexpr std::uint64_t kDefaultMinSplitRemaining = 256ULL * 1024ULL;

    [[nodiscard]] static std::vector<rdm::downloads::DownloadSegment> PlanInitialSegments(
        std::uint64_t total_size,
        int max_connections,
        std::uint64_t min_segment_size = kDefaultMinSegmentSize);

    // Work-stealing: splits the active segment with the largest remaining byte count
    // and returns the index of the newly created Pending segment if a split occurred.
    [[nodiscard]] static std::optional<std::size_t> TrySplitLargestSegment(
        std::vector<rdm::downloads::DownloadSegment>& segments,
        std::uint64_t min_split_remaining = kDefaultMinSplitRemaining);

    [[nodiscard]] static std::uint64_t ComputeTotalDownloaded(
        const std::vector<rdm::downloads::DownloadSegment>& segments) noexcept;

    [[nodiscard]] static bool AllSegmentsCompleted(
        const std::vector<rdm::downloads::DownloadSegment>& segments) noexcept;
};

}  // namespace rdm::engine
