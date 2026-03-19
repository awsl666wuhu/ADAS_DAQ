#include "sync/frame_aligner.h"
#include <cmath>

FrameAligner::FrameAligner(double tolerance_ms, std::set<SensorType> expected_types, 
    SensorType anchor_type)
    : tolerance_ms_(tolerance_ms)
    , expected_types_(std::move(expected_types))
    , anchor_type_(anchor_type)
{}

void FrameAligner::addFrame(const SensorFrame& frame) {
    pending_frames_[frame.sensor_type].push_back(frame);
}

// 遍历整个队列，找窗口内时间差最小的帧。为什么不直接取第一个在窗口内的？因为可能有多个帧都在窗口内，我们要最接近的那个。
int FrameAligner::findClosest(const std::deque<SensorFrame>& queue, Timestamp ref_time) {
    int best_idx = -1;
    double best_diff = 1e18;

    for (int i = 0; i < static_cast<int>(queue.size()); ++i) {
        double diff_ms = std::abs(
            std::chrono::duration<double, std::milli>(queue[i].timestamp - ref_time).count()
        );

        // 超出窗口，跳过
        if (diff_ms > tolerance_ms_) continue;

        // 找最接近的
        if (diff_ms < best_diff) {
            best_diff = diff_ms;
            best_idx = i;
        }
    }
    return best_idx; // -1 表示没找到
}

std::optional<AlignedFrameGroup> FrameAligner::tryAlign() {
    // 锚点队列为空，无法对齐
    auto& anchor_queue = pending_frames_[anchor_type_];
    if (anchor_queue.empty()) return std::nullopt;

    // 取锚点的最早一帧作为参考时间
    SensorFrame anchor_frame = anchor_queue.front();
    Timestamp ref_time = anchor_frame.timestamp;

    AlignedFrameGroup group;
    group.ref_time = ref_time;
    group.frames[anchor_type_] = anchor_frame;

    // 在其他传感器队列中寻找匹配帧
    for (auto type : expected_types_) {
        if (type == anchor_type_) continue;

        auto& queue = pending_frames_[type];
        int idx = findClosest(queue, ref_time);

        if (idx < 0) {
            // 某个传感器找不到匹配帧，对齐失败
            // 不弹出锚点帧，等更多数据到来后重试, 锚点帧保留在队列里
            return std::nullopt;
        }

        group.frames[type] = queue[idx];
    }

    // 所有传感器都匹配成功，弹出已使用的帧
    anchor_queue.pop_front();
    for (auto type : expected_types_) {
        if (type == anchor_type_) continue;
        auto& queue = pending_frames_[type];
        int idx = findClosest(queue, ref_time);
        if (idx >= 0) {
            queue.erase(queue.begin() + idx);
        }
    }

    return group;
}
