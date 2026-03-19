#include "bandwidth_monitor.h"
#include "../core/logger.h"
#include <sstream>
#include <iomanip>

BandwidthMonitor::BandwidthMonitor(double window_seconds)
    : window_seconds_(window_seconds) {
    start_time_ = std::chrono::steady_clock::now();
    window_start_ = start_time_;
}

void BandwidthMonitor::checkWindow() {
    // 注意：调用者必须已持有 mutex_，此方法内部不加锁
    // 每次有数据写入或读取报告时，都会调用 checkWindow()
    auto now = std::chrono::steady_clock::now();
    double elapsed = std::chrono::duration<double>(now - window_start_).count();

    if (elapsed >= window_seconds_) {
        // 窗口过期，快照当前窗口数据
        // 如果过期了：用 window_bytes / elapsed 算出这一秒的实际带宽 → 更新峰值 → 清零 window_bytes → 重置窗口起点
        for (auto& [type, stats] : channels_) { // 对所有传感器通道
            stats.current_bps = stats.window_bytes / elapsed;
            if (stats.current_bps > stats.peak_bps) {
                stats.peak_bps = stats.current_bps;
            }
            stats.window_bytes = 0;
        }
        window_start_ = now; // 重置窗口起点
    }
}

void BandwidthMonitor::recordBytes(SensorType type, size_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    checkWindow(); // 如果没过期：什么都不做，继续在 window_bytes 里累积

    ChannelStats& stats = channels_[type];
    stats.total_bytes += bytes;
    stats.window_bytes += bytes;
}

void BandwidthMonitor::recordFrame(SensorType type, uint32_t seq_num, size_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    checkWindow(); // 如果当前窗口没过期，什么都不做，直接返回

    // 累积字节数
    ChannelStats& stats = channels_[type];
    // 带宽统计（与 recordBytes 相同的逻辑）
    stats.total_bytes += bytes;
    stats.window_bytes += bytes;

    // 丢帧检测：基于序列号连续性
    if (stats.first_frame) {
        // 首帧：仅记录序列号，无法判断丢帧
        stats.first_frame = false;
    } else {
        // 计算期望序列号与实际序列号的差距
        uint32_t expected = stats.last_seq_num + 1;
        if (seq_num > expected) {
            uint32_t gap = seq_num - expected;
            stats.dropped_frames += gap;
            // 打印丢帧信息
            Logger::getInstance().warn(
                std::string(sensorTypeToString(type)) +
                " 丢帧检测: 期望 seq=" + std::to_string(expected) +
                ", 实际 seq=" + std::to_string(seq_num) +
                ", 丢失 " + std::to_string(gap) + " 帧");
        }
    }
    stats.last_seq_num = seq_num;
    stats.total_frames++;
}


std::string BandwidthMonitor::getReport() {
    std::lock_guard<std::mutex> lock(mutex_);
    checkWindow(); // 注意getreport也要检查窗口是否过期, cheakwindow只有过期才会计算current_bps,
    // 如果数据进来的时间和报告读取的时间之间，可能正好跨过了窗口边界，这个间隙里没有 recordFrame 来触发旋转，就只能靠 getReport 自己来补这一刀。
    auto now = std::chrono::steady_clock::now();
    double total_elapsed = std::chrono::duration<double>(now - start_time_).count();
    // 带宽单位自适应格式化
    auto formatBps = [](double bps) -> std::string {
        std::ostringstream oss;
        if (bps < 1024.0) {
            oss << std::fixed << std::setprecision(1) << bps << " B/s";
        } else if (bps < 1024.0 * 1024.0) {
            oss << std::fixed << std::setprecision(1) << (bps / 1024.0) << " KB/s";
        } else {
            oss << std::fixed << std::setprecision(2) << (bps / 1024.0 / 1024.0) << " MB/s";
        }
        return oss.str();
    };
    std::ostringstream oss;
    oss << "========== Bandwidth Report ==========\n";
    oss << "Monitor uptime: " << std::fixed << std::setprecision(1)
        << total_elapsed << " s\n";
    double total_current = 0.0;
    double total_avg = 0.0;
    uint64_t total_frames_all = 0;
    uint64_t total_dropped_all = 0;
    for (const auto& [type, stats] : channels_) {
        double avg_bps = (total_elapsed > 0.0) ? (stats.total_bytes / total_elapsed) : 0.0;
        total_current += stats.current_bps;
        total_avg += avg_bps;
        total_frames_all += stats.total_frames;
        total_dropped_all += stats.dropped_frames;
        oss << "[" << sensorTypeToString(type) << "]\n";
        oss << "  Current:  " << formatBps(stats.current_bps) << "\n";
        oss << "  Average:  " << formatBps(avg_bps) << "\n";
        oss << "  Peak:     " << formatBps(stats.peak_bps) << "\n";
        oss << "  Total:    " << stats.total_bytes << " bytes\n";
        
        // 丢帧统计（仅当使用了 recordFrame 时才有意义）
        if (stats.total_frames > 0) {
            uint64_t expected_total = stats.total_frames + stats.dropped_frames;
            double drop_rate = (expected_total > 0)
                ? (static_cast<double>(stats.dropped_frames) / expected_total * 100.0)
                : 0.0;
            oss << "  Frames:   " << stats.total_frames << " received, "
                << stats.dropped_frames << " dropped"
                << " (" << std::fixed << std::setprecision(2) << drop_rate << "%)\n";
        }
    }
    oss << "[Total]\n";
    oss << "  Current:  " << formatBps(total_current) << "\n";
    oss << "  Average:  " << formatBps(total_avg) << "\n";
    if (total_frames_all > 0) {
        uint64_t expected_all = total_frames_all + total_dropped_all;
        double total_drop_rate = (expected_all > 0)
            ? (static_cast<double>(total_dropped_all) / expected_all * 100.0)
            : 0.0;
        oss << "  Frames:   " << total_frames_all << " received, "
            << total_dropped_all << " dropped"
            << " (" << std::fixed << std::setprecision(2) << total_drop_rate << "%)\n";
    }
    oss << "======================================\n";
    return oss.str();
}
void BandwidthMonitor::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    channels_.clear();
    start_time_ = std::chrono::steady_clock::now();
    window_start_ = start_time_;
}