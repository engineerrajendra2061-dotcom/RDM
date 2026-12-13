#include "rdm/engine/segment_planner.hpp"

#include <gtest/gtest.h>

namespace {

using rdm::downloads::DownloadSegment;
using rdm::downloads::SegmentState;
using rdm::engine::SegmentPlanner;

TEST(SegmentPlannerTest, PlansExactPartitioningForLargeFile) {
    const auto segs = SegmentPlanner::PlanInitialSegments(10ULL * 1024ULL * 1024ULL, 8);
    ASSERT_EQ(segs.size(), 8U);
    EXPECT_EQ(segs.front().start_offset, 0ULL);
    EXPECT_EQ(segs.back().end_offset, 10ULL * 1024ULL * 1024ULL - 1ULL);

    std::uint64_t total_span = 0;
    for (std::size_t i = 0; i < segs.size(); ++i) {
        total_span += segs[i].TotalRangeBytes();
        if (i > 0) {
            EXPECT_EQ(segs[i].start_offset, segs[i - 1].end_offset + 1ULL);
        }
    }
    EXPECT_EQ(total_span, 10ULL * 1024ULL * 1024ULL);
}

TEST(SegmentPlannerTest, UsesSingleSegmentBelowThreshold) {
    const auto segs = SegmentPlanner::PlanInitialSegments(256ULL * 1024ULL, 8);
    ASSERT_EQ(segs.size(), 1U);
    EXPECT_EQ(segs[0].start_offset, 0ULL);
    EXPECT_EQ(segs[0].end_offset, 256ULL * 1024ULL - 1ULL);
}

TEST(SegmentPlannerTest, DynamicWorkStealingSplitsLargestActiveSegment) {
    auto segs = SegmentPlanner::PlanInitialSegments(4ULL * 1024ULL * 1024ULL, 2);
    ASSERT_EQ(segs.size(), 2U);
    segs[0].state = SegmentState::Completed;
    segs[0].current_offset = segs[0].end_offset + 1;
    segs[1].state = SegmentState::Downloading;
    segs[1].current_offset = segs[1].start_offset + 1024;

    const auto new_idx = SegmentPlanner::TrySplitLargestSegment(segs);
    ASSERT_TRUE(new_idx.has_value());
    EXPECT_EQ(*new_idx, 2U);
    EXPECT_EQ(segs[1].end_offset + 1ULL, segs[2].start_offset);
    EXPECT_EQ(segs[2].end_offset, 4ULL * 1024ULL * 1024ULL - 1ULL);
}

}  // namespace
