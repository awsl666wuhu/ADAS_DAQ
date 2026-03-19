#pragma once

#include "../core/types.h"
#include "data_format.h"
#include <string>
#include <map>

// 每种传感器的统计信息
struct SensorStats {
    uint64_t frame_count = 0;          // 帧数
    uint64_t total_bytes = 0;          // 数据总字节数（不含帧头）
    uint64_t first_timestamp_us = 0;   // 第一帧的时间偏移（微秒）
    uint64_t last_timestamp_us = 0;    // 最后一帧的时间偏移（微秒）
    double avg_frame_rate = 0.0;       // 平均帧率（Hz）
};

// 文件检查结果
struct InspectReport {
    // 文件级信息
    uint16_t version = 0;
    uint16_t sensor_count = 0;
    uint64_t total_frames = 0;         // 文件头中记录的总帧数
    uint64_t scanned_frames = 0;       // 实际扫描到的帧数（用于校验）
    uint64_t total_data_bytes = 0;     // 所有帧数据的总字节数
    uint64_t file_size_bytes = 0;      // 文件总大小
    double duration_seconds = 0.0;     // 录制总时长（秒）

    // 各传感器的独立统计
    std::map<SensorType, SensorStats> sensor_stats;
};

// 数据检查工具：扫描 .adaq 文件并输出统计摘要
class DataInspector {
public:
    // 扫描文件，填充统计报告
    static bool inspect(const std::string& filename, InspectReport& report);

    // 将报告格式化为可读字符串
    static std::string formatReport(const InspectReport& report);
};