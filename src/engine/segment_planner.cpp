#include "rdm/engine/segment_planner.hpp"

#include <algorithm>

namespace rdm::engine {

std::vector<rdm::downloads::DownloadSegment> SegmentPlanner::PlanInitialSegments(
    std::uint64_t total_size,
    int max_connections,
    std::uint64_t min_segment_size) {
    std::vector<rdm::downloads::DownloadSegment> segments;
    if (total_size == 0) {
        return segments;
    }

    const int clamped_conn = std::clamp(max_connections, 1, 16);
    const std::uint64_t effective_min = std::max<std::uint64_t>(min_segment_size, 1024ULL);
    int num_segments = 1;
    if (clamped_conn > 1 && total_size >= effective_min * 2) {
        const std::uint64_t max_by_size = total_size / effective_min;
        num_segments = static_cast<int>(
            std::min<std::uint64_t>(static_cast<std::uint64_t>(clamped_conn), max_by_size));
        num_segments = std::max(num_segments, 1);
    }

    const std::uint64_t base_chunk = total_size / static_cast<std::uint64_t>(num_segments);
    const std::uint64_t remainder = total_size % static_cast<std::uint64_t>(num_segments);

    std::uint64_t cursor = 0;
    segments.reserve(static_cast<std::size_t>(num_segments));
    for (int i = 0; i < num_segments; ++i) {
        const std::uint64_t extra = (static_cast<std::uint64_t>(i) < remainder) ? 1ULL : 0ULL;
        const std::uint64_t chunk_len = base_chunk + extra;

        rdm::downloads::DownloadSegment seg;
        seg.index = static_cast<std::uint32_t>(i);
        seg.start_offset = cursor;
        seg.current_offset = cursor;
        seg.end_offset = cursor + chunk_len - 1;
        seg.state = rdm::downloads::SegmentState::Pending;
        segments.push_back(seg);

        cursor += chunk_len;
    }

    return segments;
}

std::optional<std::size_t> SegmentPlanner::TrySplitLargestSegment(
    std::vector<rdm::downloads::DownloadSegment>& segments,
    std::uint64_t min_split_remaining) {
    std::optional<std::size_t> best_idx;
    std::uint64_t best_remaining = 0;

    for (std::size_t i = 0; i < segments.size(); ++i) {
        const auto& seg = segments[i];
        if (seg.state != rdm::downloads::SegmentState::Downloading &&
            seg.state != rdm::downloads::SegmentState::Pending) {
            continue;
        }
        if (seg.current_offset > seg.end_offset) {
            continue;
        }
        const std::uint64_t remaining = seg.end_offset - seg.current_offset + 1;
        if (remaining >= min_split_remaining * 2 && remaining > best_remaining) {
            best_remaining = remaining;
            best_idx = i;
        }
    }

    if (!best_idx.has_value()) {
        return std::nullopt;
    }

    auto& victim = segments[*best_idx];
    const std::uint64_t remaining = victim.end_offset - victim.current_offset + 1;
    const std::uint64_t keep_len = remaining / 2;
    const std::uint64_t new_start = victim.current_offset + keep_len;
    const std::uint64_t old_end = victim.end_offset;

    if (new_start <= victim.current_offset || new_start > old_end) {
        return std::nullopt;
    }

    victim.end_offset = new_start - 1;

    rdm::downloads::DownloadSegment stolen;
    stolen.index = static_cast<std::uint32_t>(segments.size());
    stolen.start_offset = new_start;
    stolen.current_offset = new_start;
    stolen.end_offset = old_end;
    stolen.state = rdm::downloads::SegmentState::Pending;
    segments.push_back(stolen);

    return segments.size() - 1;
}

std::uint64_t SegmentPlanner::ComputeTotalDownloaded(
    const std::vector<rdm::downloads::DownloadSegment>& segments) noexcept {
    std::uint64_t sum = 0;
    for (const auto& seg : segments) {
        sum += seg.BytesDownloaded();
    }
    return sum;
}

bool SegmentPlanner::AllSegmentsCompleted(
    const std::vector<rdm::downloads::DownloadSegment>& segments) noexcept {
    if (segments.empty()) {
        return false;
    }
    for (const auto& seg : segments) {
        if (!seg.IsFinished()) {
            return false;
        }
    }
    return true;
}

}  // namespace rdm::engine
