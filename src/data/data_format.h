#pragma once

#include <cstdint>
#include <cstring>

// ============================================================
//  ADAQ 二进制文件格式定义
//  文件布局: [FileHeader] [FrameHeader + Data] [FrameHeader + Data] ...
// ============================================================

constexpr char ADAQ_MAGIC[4] = {'A', 'D', 'A', 'Q'};
constexpr uint16_t ADAQ_VERSION = 1;

// ---------- 文件头（每个 .adaq 文件开头写一次） ----------
#pragma pack(push, 1)

struct FileHeader {
    char     magic[4];            // 文件标识 "ADAQ" 4字节
    uint16_t version;             // 格式版本号，当前为 1 2字节
    uint16_t sensor_count;        // 传感器种类数 2字节
    uint64_t start_timestamp_us;  // 录制起始时间（微秒）8字节
    uint64_t total_frames;        // 总帧数（录制结束后回填）8字节
    uint8_t  reserved[32];        // 预留扩展空间 32字节

    // 初始化一个默认的文件头，静态工厂方法，封装复杂的初始化逻辑，防止用户填错字段，语义清晰
    // 返回值前加 static，表示这个方法属于类，而不是对象。这样可以直接通过类名调用，不需要创建对象。
    static FileHeader create(uint16_t sensors, uint64_t start_us) {
        FileHeader h{};
        std::memcpy(h.magic, ADAQ_MAGIC, 4);
        h.version = ADAQ_VERSION;
        h.sensor_count = sensors;
        h.start_timestamp_us = start_us;
        h.total_frames = 0;  // 录制结束后回填
        std::memset(h.reserved, 0, sizeof(h.reserved));
        return h;
    }

    // 验证 magic 是否正确
    bool isValid() const {
        return std::memcmp(magic, ADAQ_MAGIC, 4) == 0;
    }
};

#pragma pack(pop)

// ---------- 帧头（每一帧数据前写一次） ----------
#pragma pack(push, 1)

struct FrameHeader {
    uint64_t timestamp_us;       // 帧时间戳（相对于 start_timestamp_us 的微秒偏移，即SensorFrame.timestamp帧的绝对时间戳 - FileHeader.start_timestamp_us） 8字节
    uint8_t  sensor_type;        // 传感器类型（0=Camera, 1=Radar, 2=Ultrasonic） 1字节
    uint32_t sequence_number;    // 该传感器的帧序列号 4字节
    uint32_t data_size;          // 后续数据字节数 4字节

    static FrameHeader create(uint64_t ts_offset, uint8_t type, uint32_t seq, uint32_t size) {
        FrameHeader h{};
        h.timestamp_us = ts_offset;
        h.sensor_type = type;
        h.sequence_number = seq;
        h.data_size = size;
        return h;
    }
};

#pragma pack(pop)

// 编译期验证结构体大小
static_assert(sizeof(FileHeader) == 56, "FileHeader size must be 56 bytes");
static_assert(sizeof(FrameHeader) == 17, "FrameHeader size must be 17 bytes");

// ============================================================
//  辅助工具函数
// ============================================================

#include "../core/types.h"  // 引入 Timestamp 和 SensorType 定义
#include <chrono>

// ---------- Timestamp 与 uint64_t 互转 ----------

// 将 Timestamp 转换为相对于 base 的微秒偏移量
inline uint64_t timestampToUs(Timestamp ts, Timestamp base) {
    if (ts < base) return 0; // 如果 ts 小于 base，返回 0，避免负数被隐式转换为巨大的正数
    auto duration = ts - base;  // 计算时间差（duration 类型）
    return std::chrono::duration_cast<std::chrono::microseconds>(duration).count(); // 类型转换，把任意精度的 duration 转成微秒精度
}

// 将微秒偏移量转换回 Timestamp
inline Timestamp usToTimestamp(uint64_t offset_us, Timestamp base) {
    return base + std::chrono::microseconds(offset_us);
}

// ---------- SensorType 与 uint8_t 互转 ----------

// 枚举转整数
inline uint8_t sensorTypeToU8(SensorType type) {
    return static_cast<uint8_t>(type);
}

// 整数转枚举
inline SensorType u8ToSensorType(uint8_t value) {
    return static_cast<SensorType>(value);
}
