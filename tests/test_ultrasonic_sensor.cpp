#include <iostream>
#include <iomanip>
#include <thread>
#include <chrono>
#include <memory>
#include <cstring>
#include "core/types.h"
#include "core/logger.h"
#include "core/ring_buffer.h"
#include "sensors/ultrasonic_sensor.h"

int main() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "   ADAS-DAQ Step 3.2 超声波传感器测试" << std::endl;
    std::cout << "========================================\n" << std::endl;

    auto& logger = Logger::getInstance();

    // 1. 创建共享缓冲区（容量足够大，避免丢帧干扰测试）
    auto buffer = std::make_shared<RingBuffer<SensorFrame>>(100);

    // 2. 创建超声波传感器并启动
    UltrasonicSensor sensor(buffer);
    logger.info(sensor.getName() + " 传感器启动，运行 2 秒...");
    sensor.start();

    // 3. 运行 2 秒
    std::this_thread::sleep_for(std::chrono::seconds(2));

    // 4. 停止
    sensor.stop();

    // 5. 读取并解析数据
    std::cout << "\n--- 超声波数据解析 ---" << std::endl;
    SensorFrame frame;
    int count = 0;

    while (buffer->pop(frame)) {
        // 解码：从字节流还原出 8 个 float
        const int probe_count = 8;
        std::cout << "帧 #" << std::setw(3) << frame.sequence_number << " | 距离(m): ";
        
        for (int i = 0; i < probe_count; ++i) {
            float distance;
            std::memcpy(&distance, frame.data.data() + i * sizeof(float), sizeof(float));
            std::cout << std::fixed << std::setprecision(2) << distance;
            if (i < probe_count - 1) std::cout << ", ";
        }
        std::cout << std::endl;
        count++;
    }

    logger.info("共收到 " + std::to_string(count) + " 帧 (预期约 80 帧 @ 40Hz x 2s)");
    return 0;
}