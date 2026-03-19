// src/transport/can_bus.cpp
#include "transport/can_bus.h"
#include <cstdint>

void encodeSignal(CANFrame& frame, const CANSignal& signal, double physical_value) {
    // 第1步：物理值 → 原始整数值
    // 公式：raw = (physical - offset) / scale
    uint64_t raw = static_cast<uint64_t>((physical_value - signal.offset) / signal.scale + 0.5); // 精度由 scale 决定,比如 scale=0.01,则精度为0.01

    // 第2步：用掩码限制 raw 不超过信号位长度能表示的最大值
    // 比如 length=12，mask = 0xFFF，raw 最大只能是 2^12−1=4095
    // 防御性编程。如果调用者传了个超大的物理值，算出的 raw 超过了 12 bit 能表示的范围，掩码会把多余的高位截掉，避免写入时污染相邻信号的 bit 位。
    uint64_t mask = (1ULL << signal.length) - 1;
    raw &= mask; 

    // 第3步：逐位写入 data[]（Intel 字节序），从右往左写入，data[0] = bit7..bit0
    for (uint8_t i = 0; i < signal.length; ++i) {
        int bit_pos  = signal.start_bit + i;  // 全局位编号
        int byte_idx = bit_pos / 8;           // 落在 data 的哪个字节
        int bit_idx  = bit_pos % 8;           // 字节内第几位

        if (raw & (1ULL << i)) {
            // raw 的第 i 位是 1 → 把 data 对应位置 1
            frame.data[byte_idx] |= (1 << bit_idx);
        } else {
            // raw 的第 i 位是 0 → 把 data 对应位清 0
            frame.data[byte_idx] &= ~(1 << bit_idx);
        }
    }
}

double decodeSignal(const CANFrame& frame, const CANSignal& signal) {
    // 第1步：逐位从 data[] 中提取原始值
    uint64_t raw = 0;
    for (uint8_t i = 0; i < signal.length; ++i) {
        int bit_pos  = signal.start_bit + i;
        int byte_idx = bit_pos / 8;
        int bit_idx  = bit_pos % 8;

        // 如果 data 对应位是 1，就把 raw 的第 i 位置 1
        if (frame.data[byte_idx] & (1 << bit_idx)) {
            raw |= (1ULL << i);
        }
    }

    // 第2步：原始整数值 → 物理值
    // 公式：physical = raw * scale + offset
    return static_cast<double>(raw) * signal.scale + signal.offset;
}

void VirtualCANBus::send(const CANFrame& frame) {
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.push(frame);

    // 触发所有已注册的回调（在发送者线程中同步执行）
    for (auto& cb : callbacks_) {
        cb(frame);
    }
}

bool VirtualCANBus::receive(CANFrame& frame) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (queue_.empty()) {
        return false;
    }
    frame = queue_.front();
    queue_.pop();
    return true;
}

void VirtualCANBus::onReceive(std::function<void(const CANFrame&)> callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    callbacks_.push_back(std::move(callback));
}

size_t VirtualCANBus::pending() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return queue_.size();
}