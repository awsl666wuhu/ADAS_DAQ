#pragma once
#include "core/types.h"
#include <map>
#include <deque>
#include <optional>
#include <set>

// 对齐后的帧组：包含参考时间和各传感器的匹配帧
struct AlignedFrameGroup {
    Timestamp ref_time;
    std::map<SensorType, SensorFrame> frames;
};

// 帧对齐器：将多传感器的帧按时间窗口配对
class FrameAligner {
public:
    // tolerance_ms: 对齐窗口（毫秒），如 20.0 表示 ±20ms
    // expected_types: 需要凑齐哪些传感器才算一组
    FrameAligner(double tolerance_ms, std::set<SensorType> expected_types, 
        SensorType anchor_type);

    // 喂入一帧数据（来自任意传感器）
    void addFrame(const SensorFrame& frame);

    // 尝试对齐，成功返回一组，失败返回 nullopt
    std::optional<AlignedFrameGroup> tryAlign();

private:
    double tolerance_ms_; // 对齐窗口（毫秒），如 20.0 表示 ±20ms
    std::set<SensorType> expected_types_; // 需要凑齐哪些传感器才算一组 set:一组不重复的传感器类型
    SensorType anchor_type_;  // 锚点传感器类型（频率最低的）

    // 每个传感器的待对齐帧队列，用 deque 方便从前端弹出
    std::map<SensorType, std::deque<SensorFrame>> pending_frames_;

    // 在队列中找到时间戳最接近 ref_time 且在窗口内的帧
    // 返回该帧在 deque 中的索引，找不到返回 -1
    int findClosest(const std::deque<SensorFrame>& queue, Timestamp ref_time);
};
