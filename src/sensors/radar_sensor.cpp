#include "radar_sensor.h"
#include <cstring>
#include "sync/time_sync_manager.h"

RadarSensor::RadarSensor(
    std::shared_ptr<RingBuffer<SensorFrame>> buffer)
    : SensorBase("Radar", SensorType::Radar,
                 std::chrono::milliseconds(50),   // 20Hz
                 std::move(buffer))
{}

SensorFrame RadarSensor::generateFrame() {
    SensorFrame frame;
    frame.sensor_type = SensorType::Radar;
    frame.timestamp = TimeSyncManager::getInstance().getTimestamp(SensorType::Radar); // 传感器的时间戳是带有漂移（drift）的
    frame.sequence_number = seq_++;

    // 随机目标数量
    int count = target_count_dist_(rng_);

    // 数据布局：[目标数量 4B] + [N 个 RadarTarget]
    frame.data.resize(sizeof(int) + count * sizeof(RadarTarget));

    // 每帧的目标数量不固定，需要把目标数量也编码进数据，否则接收端不知道有几个目标
    // 写入目标数量
    std::memcpy(frame.data.data(), &count, sizeof(int));

    // 写入每个目标
    for (int i = 0; i < count; ++i) {
        RadarTarget target;
        target.range = range_dist_(rng_);
        target.velocity = velocity_dist_(rng_);
        target.angle = angle_dist_(rng_);
        target.rcs = rcs_dist_(rng_);

        std::memcpy(frame.data.data() + sizeof(int) + i * sizeof(RadarTarget),
                    &target, sizeof(RadarTarget));
    }

    return frame;
}