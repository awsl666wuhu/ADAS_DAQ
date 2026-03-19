#include "data_inspector.h"
#include "../core/logger.h"
#include <fstream>
#include <sstream>
#include <iomanip>

bool DataInspector::inspect(const std::string& filename, InspectReport& report) {
    std::ifstream file(filename, std::ios::binary | std::ios::in);
    if (!file) {
        Logger::getInstance().error("DataInspector: Failed to open file: " + filename);
        return false;
    }

    // 获取文件总大小
    file.seekg(0, std::ios::end); // 将文件指针移动到文件末尾
    report.file_size_bytes = static_cast<uint64_t>(file.tellg()); // 获取文件大小
    file.seekg(0, std::ios::beg); // 将文件指针移动到文件开头

    // 读取 FileHeader
    FileHeader header{};
    file.read(reinterpret_cast<char*>(&header), sizeof(FileHeader));
    if (!file || !header.isValid()) {
        Logger::getInstance().error("DataInspector: Invalid ADAQ file");
        return false;
    }

    report.version = header.version;
    report.sensor_count = header.sensor_count;
    report.total_frames = header.total_frames;
    report.scanned_frames = 0;
    report.total_data_bytes = 0;

    // 逐帧扫描 FrameHeader（跳过数据段）
    uint64_t max_timestamp_us = 0; // 记录最大时间戳

    while (true) {
        FrameHeader fh{}; // 读取 FrameHeader
        file.read(reinterpret_cast<char*>(&fh), sizeof(FrameHeader));
        if (!file) break;  // EOF 或读取错误

        // 更新全局统计
        report.scanned_frames++; // 扫描到的帧数加1
        report.total_data_bytes += fh.data_size; // 总数据字节数加上当前帧的数据字节数

        if (fh.timestamp_us > max_timestamp_us) {
            max_timestamp_us = fh.timestamp_us; // 更新最大时间戳
        }

        // 更新该传感器的统计
        SensorType type = u8ToSensorType(fh.sensor_type);
        SensorStats& stats = report.sensor_stats[type]; // 如果 key 不存在，会自动创建一个默认的 SensorStats 对象

        if (stats.frame_count == 0) {
            stats.first_timestamp_us = fh.timestamp_us; // 分传感器类型，记录每种传感器的第一帧时间戳，因为每种传感器都要计算自己的time span
            // 在adaq文件中，只有第一个帧的时间戳是0，并不是每个传感器的第一帧都是0
        }
        stats.last_timestamp_us = fh.timestamp_us; // 更新最后一帧时间戳
        stats.frame_count++; // 帧数加1
        stats.total_bytes += fh.data_size; // 总数据字节数加上当前帧的数据字节数

        // 跳过数据段（不读取实际数据）
        file.seekg(fh.data_size, std::ios::cur); // 跳过数据段
        if (!file) {
            Logger::getInstance().warn("DataInspector: Unexpected EOF while skipping frame data");
            break;
        }
    }

    // 计算录制总时长
    report.duration_seconds = max_timestamp_us / 1000000.0;

    // 计算各传感器的平均帧率
    for (auto& [type, stats] : report.sensor_stats) {
        if (stats.frame_count > 1) {
            double span_seconds = (stats.last_timestamp_us - stats.first_timestamp_us) / 1000000.0;
            if (span_seconds > 0.0) {
                stats.avg_frame_rate = (stats.frame_count - 1) / span_seconds; // N 帧之间有 N-1 个间隔
            }
        }
    }

    return true;
}

std::string DataInspector::formatReport(const InspectReport& report) {
    std::ostringstream oss;

    oss << "========================================\n";
    oss << "  ADAQ File Inspection Report\n";
    oss << "========================================\n";
    oss << "Format version:    " << report.version << "\n";
    oss << "Sensor count:      " << report.sensor_count << "\n";
    oss << "Total frames:      " << report.total_frames;
    if (report.total_frames != report.scanned_frames) {
        oss << " (scanned: " << report.scanned_frames << " MISMATCH!)";
    }
    oss << "\n";
    oss << "Duration:          " << std::fixed << std::setprecision(3)
        << report.duration_seconds << " s\n";
    oss << "File size:         " << report.file_size_bytes << " bytes\n";
    oss << "Data payload:      " << report.total_data_bytes << " bytes\n";
    oss << "Overhead:          "
        << (report.file_size_bytes - report.total_data_bytes) << " bytes"
        << " (headers + metadata)\n";

    oss << "----------------------------------------\n";
    oss << "  Per-Sensor Statistics\n";
    oss << "----------------------------------------\n";

    for (const auto& [type, stats] : report.sensor_stats) {
        oss << "[" << sensorTypeToString(type) << "]\n";
        oss << "  Frames:          " << stats.frame_count << "\n";
        oss << "  Data bytes:      " << stats.total_bytes << " bytes\n";
        oss << "  Avg frame size:  ";
        if (stats.frame_count > 0) {
            oss << (stats.total_bytes / stats.frame_count) << " bytes\n";
        } else {
            oss << "N/A\n";
        }
        oss << "  Time span:       "
            << std::fixed << std::setprecision(3)
            << (stats.last_timestamp_us - stats.first_timestamp_us) / 1000000.0
            << " s\n";
        oss << "  Avg frame rate:  ";
        if (stats.avg_frame_rate > 0.0) {
            oss << std::fixed << std::setprecision(1)
                << stats.avg_frame_rate << " Hz\n";
        } else {
            oss << "N/A\n";
        }
    }

    oss << "========================================\n";

    return oss.str();
}