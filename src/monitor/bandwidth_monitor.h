#pragma once

#include "../core/types.h"
#include <map>
#include <mutex>
#include <string>
#include <chrono>

// 单个通道的带宽统计
struct ChannelStats {
    uint64_t total_bytes = 0;       // 从监控启动到现在的总字节数，用于计算全程平均带宽
    uint64_t window_bytes = 0;      // 当前时间窗口内累积的字节数，窗口关闭时被清零
    double current_bps = 0.0;       // 上一个完整窗口计算出的瞬时带宽（B/s）
    double peak_bps = 0.0;          // 历史最高带宽，只增不减

    // 丢帧检测
    uint64_t total_frames = 0;      // 收到的总帧数
    uint64_t dropped_frames = 0;    // 检测到的丢帧数
    uint32_t last_seq_num = 0;      // 上次收到的序列号
    bool first_frame = true;        // 是否为首帧（首帧无法判断丢帧）
};

// 带宽监控器：按传感器通道实时统计数据吞吐量
class BandwidthMonitor {
public:
    explicit BandwidthMonitor(double window_seconds = 1.0); // 显示构造，作用在仅有一个参数的构造函数，防止隐式转换。

    // 记录某通道传输的字节数（线程安全，仅统计带宽）
    void recordBytes(SensorType type, size_t bytes);
    
    // 记录一帧数据：同时统计带宽和检测丢帧（线程安全）
    void recordFrame(SensorType type, uint32_t seq_num, size_t bytes);

    // 获取格式化的带宽报告
    std::string getReport();

    // 重置所有统计数据
    void reset();

private:
    // 检查窗口是否过期，过期则旋转
    void checkWindow();

    std::map<SensorType, ChannelStats> channels_;   // 所有线程共享的成员变量，用于记录每个通道的统计数据
    Timestamp start_time_;                          // 监控起始时间
    Timestamp window_start_;                        // 当前窗口起始时间
    double window_seconds_;                         // 窗口大小（秒）
    std::mutex mutex_;
};