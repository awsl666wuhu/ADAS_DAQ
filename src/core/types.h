#pragma once

#include <cstdint>
#include <chrono>
#include <vector>

// 强类型枚举,不会隐式转换为 int,枚举值不会污染外层命名空间
enum class SensorType {
    Camera,
    Radar,
    Ultrasonic
};

using Timestamp = std::chrono::steady_clock::time_point; // 稳定时钟，单调递增

struct SensorFrame {
    Timestamp timestamp;
    SensorType sensor_type;
    uint32_t sequence_number;
    std::vector<uint8_t> data;  // 传感器原始数据
    // 用 vector<uint8_t> 存原始字节，不同传感器的数据格式不同，但统一用字节流传输——这是 ADAS 数据采集系统的常见做法。
};

// inline 告诉编译器将函数代码直接“内联”到调用处
inline const char* sensorTypeToString(SensorType type) {
    switch (type) {
        case SensorType::Camera:     return "Camera";
        case SensorType::Radar:      return "Radar";
        case SensorType::Ultrasonic: return "Ultrasonic";
        default:                     return "Unknown";
    }
}