#include "camera_sensor.h"
#include <cstring>
#include "sync/time_sync_manager.h"

CameraSensor::CameraSensor(
    std::shared_ptr<RingBuffer<SensorFrame>> buffer)
    : SensorBase("Camera", SensorType::Camera,
                 std::chrono::milliseconds(33),   // 30Hz ≈ 33ms
                 std::move(buffer))
{}

SensorFrame CameraSensor::generateFrame() {
    SensorFrame frame;
    frame.sensor_type = SensorType::Camera;
    frame.timestamp = TimeSyncManager::getInstance().getTimestamp(SensorType::Camera);
    frame.sequence_number = seq_++;

    // 数据布局：[CameraFrameMeta] + [width * height 像素数据]
    size_t pixel_count = WIDTH * HEIGHT;
    frame.data.resize(sizeof(CameraFrameMeta) + pixel_count);

    // 写入元数据
    CameraFrameMeta meta;
    meta.width = WIDTH;
    meta.height = HEIGHT;
    meta.frame_number = seq_ - 1;
    meta.exposure_time = exposure_dist_(rng_);
    std::memcpy(frame.data.data(), &meta, sizeof(CameraFrameMeta));

    // 填充像素数据（简单渐变模式，比纯随机更真实）
    uint8_t* pixels = frame.data.data() + sizeof(CameraFrameMeta);
    for (uint32_t y = 0; y < HEIGHT; ++y) {
        for (uint32_t x = 0; x < WIDTH; ++x) {
            // 生成水平渐变 + 随机噪声，模拟真实图像
            uint8_t base = static_cast<uint8_t>(255 * x / WIDTH);
            pixels[y * WIDTH + x] = base + (pixel_dist_(rng_) % 16) - 8;
        }
    }

    return frame;
}