#pragma once
#include "sensor_base.h"
#include <random>

// 雷达检测到的单个目标
struct RadarTarget {
    float range;      // 距离 (m)
    float velocity;   // 相对速度 (m/s)，负=靠近
    float angle;      // 角度 (deg)
    float rcs;        // 雷达截面积 (dBsm)
};

// 毫米波雷达传感器模拟器：20Hz
class RadarSensor : public SensorBase {
public:
    RadarSensor(std::shared_ptr<RingBuffer<SensorFrame>> buffer);

protected:
    SensorFrame generateFrame() override;

private:
    uint32_t seq_ = 0;

    std::mt19937 rng_{std::random_device{}()};
    std::uniform_int_distribution<int> target_count_dist_{0, 16};
    std::uniform_real_distribution<float> range_dist_{1.0f, 200.0f};
    std::uniform_real_distribution<float> velocity_dist_{-40.0f, 40.0f};
    std::uniform_real_distribution<float> angle_dist_{-60.0f, 60.0f};
    std::uniform_real_distribution<float> rcs_dist_{-10.0f, 30.0f};
};