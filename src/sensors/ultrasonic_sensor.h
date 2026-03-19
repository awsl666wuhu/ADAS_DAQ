#pragma once
#include "sensor_base.h"
#include <random>

// 超声波传感器模拟器：8 探头测距，40Hz
// 超声波的 8 个探头是一个传感器的内部结构——一颗超声波 ECU 一次性输出 8 路数据，打包在同一帧里。
class UltrasonicSensor : public SensorBase {
public:
    UltrasonicSensor(std::shared_ptr<RingBuffer<SensorFrame>> buffer);

protected:
    SensorFrame generateFrame() override;

private:
    uint32_t seq_ = 0;
    
    // 随机数生成器（每个传感器实例独立）
    std::mt19937 rng_{std::random_device{}()}; // 生成器
    std::uniform_real_distribution<float> dist_{0.2f, 5.0f};  // 随机数的分布方式 0.2~5.0 米，float distance = dist_(rng_);
};