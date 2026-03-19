#include <iostream>
#include <iomanip>
#include <thread>
#include <chrono>
#include <memory>
#include <cstring>
#include "core/types.h"
#include "core/logger.h"
#include "core/ring_buffer.h"
#include "sensors/radar_sensor.h"

int main() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "   ADAS-DAQ Step 3.3 毫米波雷达测试" << std::endl;
    std::cout << "========================================\n" << std::endl;

    auto& logger = Logger::getInstance();

    auto buffer = std::make_shared<RingBuffer<SensorFrame>>(100);

    RadarSensor sensor(buffer);
    logger.info(sensor.getName() + " 传感器启动，运行 2 秒...");
    sensor.start();

    std::this_thread::sleep_for(std::chrono::seconds(2));
    sensor.stop();

    // 解析数据
    std::cout << "\n--- 雷达数据解析 ---" << std::endl;
    SensorFrame frame;
    int frame_count = 0;

    while (buffer->pop(frame)) {
        // 解码目标数量
        int target_count;
        std::memcpy(&target_count, frame.data.data(), sizeof(int));

        std::cout << "帧 #" << std::setw(3) << frame.sequence_number
                  << " | 目标数: " << target_count;

        // 只详细打印前 3 帧
        if (frame_count < 3) {
            std::cout << std::endl;
            for (int i = 0; i < target_count; ++i) {
                RadarTarget t;
                std::memcpy(&t, frame.data.data() + sizeof(int) + i * sizeof(RadarTarget),
                           sizeof(RadarTarget));
                std::cout << "    目标" << i << ": "
                          << std::fixed << std::setprecision(1)
                          << "距离=" << t.range << "m "
                          << "速度=" << t.velocity << "m/s "
                          << "角度=" << t.angle << "° "
                          << "RCS=" << t.rcs << "dBsm" << std::endl;
            }
        } else {
            std::cout << std::endl;
        }
        frame_count++;
    }

    logger.info("共收到 " + std::to_string(frame_count) + " 帧 (预期约 40 帧 @ 20Hz x 2s)");
    return 0;
}