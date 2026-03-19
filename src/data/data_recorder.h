#pragma once

#include "../core/types.h"
#include "data_format.h"
#include <fstream>
#include <mutex>
#include <string>

// ============================================================
//  DataRecorder — 数据录制器
//  功能：将传感器帧数据写入 .adaq 二进制文件
// ============================================================

class DataRecorder {
public:
    DataRecorder() = default;
    ~DataRecorder();

    // 禁止拷贝和赋值（文件句柄不可复制）
    DataRecorder(const DataRecorder&) = delete;
    DataRecorder& operator=(const DataRecorder&) = delete;

    // 打开文件，写入初始 FileHeader
    bool open(const std::string& filename, uint16_t sensor_count);

    // 写入一帧数据
    bool writeFrame(const SensorFrame& frame);

    // 关闭文件，回填 total_frames
    void close();

    // 查询状态
    bool isOpen() const { return file_.is_open(); }
    uint64_t getFrameCount() const { return frame_count_; }

private:
    std::ofstream file_;              // 输出文件流
    std::mutex mutex_;                // 保护并发写入
    Timestamp start_timestamp_;       // 录制起始时间（第一帧的时间戳）关心的是传感器数据流之间的时序关系，而不是"录制器何时启动"。第一帧作为时间原点（t=0）是最自然的选择。
    uint64_t frame_count_ = 0;        // 已写入的帧数
    uint16_t sensor_count_ = 0;       // 传感器数量
    bool first_frame_ = true;         // 是否是第一帧（用于记录起始时间）
};
