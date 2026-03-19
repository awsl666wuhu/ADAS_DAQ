#pragma once
#include "sensor_base.h"
#include <random>

// 摄像头帧元数据，放在 data 最前面
struct CameraFrameMeta {
    uint32_t width;
    uint32_t height;
    uint32_t frame_number;
    float exposure_time;   // 曝光时间 (ms)
};

// 摄像头传感器模拟器：320x240 灰度图，30Hz
class CameraSensor : public SensorBase {
public:
    CameraSensor(std::shared_ptr<RingBuffer<SensorFrame>> buffer);

protected:
    SensorFrame generateFrame() override;

private:
    uint32_t seq_ = 0;
    static constexpr uint32_t WIDTH = 320; // static constexpr：编译期常量，比 const 更强——编译器在编译时就替换成具体数值，零运行时开销。
    static constexpr uint32_t HEIGHT = 240;

    std::mt19937 rng_{std::random_device{}()};
    std::uniform_int_distribution<uint8_t> pixel_dist_{0, 255};
    std::uniform_real_distribution<float> exposure_dist_{10.0f, 33.0f};  // 10~33ms
};