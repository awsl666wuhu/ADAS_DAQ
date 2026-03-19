#include "ultrasonic_sensor.h"
#include <cstring>  // memcpy
#include "sync/time_sync_manager.h" // 头文件里没用到的东西，就不要在头文件里 include

UltrasonicSensor::UltrasonicSensor(
    std::shared_ptr<RingBuffer<SensorFrame>> buffer)
    : SensorBase("Ultrasonic", SensorType::Ultrasonic, 
                 std::chrono::milliseconds(25),    // 40Hz = 1000ms/25ms
                 std::move(buffer)) 
{}

SensorFrame UltrasonicSensor::generateFrame() {
    SensorFrame frame;
    frame.sensor_type = SensorType::Ultrasonic;
    frame.timestamp = TimeSyncManager::getInstance().getTimestamp(SensorType::Ultrasonic);
    frame.sequence_number = seq_++;
    
    // 8 个探头，每个一个 float（4 bytes），共 32 bytes
    const int probe_count = 8;
    frame.data.resize(probe_count * sizeof(float));
    
    for (int i = 0; i < probe_count; ++i) {
        float distance = dist_(rng_);
        // 将 float 写入 data 的对应位置，直接把 distance 变量在内存里的原始二进制位（Bit）原封不动地复制到 frame.data 对应的位置上
        // frame.data 是 uint8_t（1 字节）类型的容器，而 distance 是 float（4 字节）类型。直接赋值会导致数据被截断，只剩下 1 个字节，信息全丢了
        // 序列化：在 ADAS 系统中，需要把各种复杂的数据（浮点数、整数、结构体）都变成通用的字节序列。这样，负责发送数据的网络模块就不需要理解什么是“超声波距离”，它只需要知道：“有 32 个字节的数据要发出去”。
        std::memcpy(frame.data.data() + i * sizeof(float), 
                    &distance, sizeof(float));
    }
    
    return frame;
}