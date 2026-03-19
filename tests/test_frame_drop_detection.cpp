#include "core/types.h"
#include "core/logger.h"
#include "core/ring_buffer.h"
#include "sensors/ultrasonic_sensor.h"
#include "sensors/radar_sensor.h"
#include "sensors/camera_sensor.h"
#include "monitor/bandwidth_monitor.h"
#include <iostream>
#include <thread>
#include <chrono>
#include <atomic>

// Step 7.2 测试：丢帧检测

int main() {
    Logger::getInstance().info("=== Step 7.2: 丢帧检测测试 ===");

    // ========== 测试 1：手动模拟丢帧 ==========
    Logger::getInstance().info("--- 测试 1: 手动模拟丢帧 ---");
    // 为什么两个测试要用大括号 {} 包裹？
    // 这是利用 C++ 的块作用域（block scope），让每个测试内的 monitor、buffer 等变量在块结束时自动析构，互不干扰。这是 RAII 思想在测试代码中的应用。
    {
        BandwidthMonitor monitor(1.0);

        // 模拟 Radar 通道：正常发送 seq 0,1,2，然后跳到 5（丢了 3,4）
        monitor.recordFrame(SensorType::Radar, 0, 100);
        monitor.recordFrame(SensorType::Radar, 1, 100);
        monitor.recordFrame(SensorType::Radar, 2, 100);
        // seq 3, 4 丢失
        monitor.recordFrame(SensorType::Radar, 5, 100);
        monitor.recordFrame(SensorType::Radar, 6, 100);

        // 模拟 Camera 通道：全部连续，无丢帧
        monitor.recordFrame(SensorType::Camera, 0, 1000);
        monitor.recordFrame(SensorType::Camera, 1, 1000);
        monitor.recordFrame(SensorType::Camera, 2, 1000);
        monitor.recordFrame(SensorType::Camera, 3, 1000);

        std::string report = monitor.getReport();
        Logger::getInstance().info("\n" + report);

        // 验证：Radar 应该 5 帧收到、2 帧丢失；Camera 4 帧收到、0 帧丢失
        Logger::getInstance().info("测试 1 预期: Radar 5 received / 2 dropped (28.57%), Camera 4 received / 0 dropped (0.00%)");
    }

    // ========== 测试 2：真实传感器 + recordFrame ==========
    Logger::getInstance().info("--- 测试 2: 真实传感器丢帧检测 ---");
    {
        const int monitor_duration_s = 3;

        auto buffer = std::make_shared<RingBuffer<SensorFrame>>(500);
        BandwidthMonitor monitor(1.0);

        UltrasonicSensor ultrasonic(buffer);
        RadarSensor radar(buffer);
        CameraSensor camera(buffer);

        ultrasonic.start();
        radar.start();
        camera.start();

        Logger::getInstance().info("传感器已启动, 监控 " +
            std::to_string(monitor_duration_s) + " 秒...");

        // 消费者线程：使用 recordFrame 替代 recordBytes
        std::atomic<bool> running{true};
        std::atomic<uint64_t> total_frames{0};

        std::thread consumer([&]() {
            SensorFrame frame;
            while (running.load()) {
                if (buffer->pop(frame)) {
                    monitor.recordFrame(frame.sensor_type,
                                        frame.sequence_number,
                                        frame.data.size());
                    total_frames.fetch_add(1);
                } else {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            }
            while (buffer->pop(frame)) {
                monitor.recordFrame(frame.sensor_type,
                                    frame.sequence_number,
                                    frame.data.size());
                total_frames.fetch_add(1);
            }
        });

        // 主线程：每秒打印报告
        for (int i = 1; i <= monitor_duration_s; ++i) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            Logger::getInstance().info("--- 第 " + std::to_string(i) + " 秒报告 ---");
            std::string report = monitor.getReport();
            Logger::getInstance().info("\n" + report);
        }

        ultrasonic.stop();
        radar.stop();
        camera.stop();
        running.store(false); // 通知消费者退出循环
        consumer.join(); // 等待消费者线程退出,如果不 join 就让 main 结束，消费者线程会被强制终止，可能导致未定义行为。

        // 最终报告
        Logger::getInstance().info("--- 最终报告 ---");
        Logger::getInstance().info("总消费帧数: " + std::to_string(total_frames.load()));
        std::string final_report = monitor.getReport();
        Logger::getInstance().info("\n" + final_report);

        Logger::getInstance().info("预期: 正常情况下所有通道丢帧率应为 0.00%");
    }

    Logger::getInstance().info("=== Step 7.2 测试完成 ===");
    return 0;
}