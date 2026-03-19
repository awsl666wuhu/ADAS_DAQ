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

// Step 7.1 测试：BandwidthMonitor 带宽监控

int main() {
    Logger::getInstance().info("=== Step 7.1: BandwidthMonitor 带宽监控测试 ===");

    const int monitor_duration_s = 3;

    // 创建共享 RingBuffer 和 BandwidthMonitor
    auto buffer = std::make_shared<RingBuffer<SensorFrame>>(500);
    BandwidthMonitor monitor(1.0);  // 1秒窗口

    // 创建并启动传感器
    UltrasonicSensor ultrasonic(buffer);
    RadarSensor radar(buffer);
    CameraSensor camera(buffer);

    ultrasonic.start();
    radar.start();
    camera.start();

    Logger::getInstance().info("传感器已启动, 开始监控 " +
        std::to_string(monitor_duration_s) + " 秒...");

    // 消费者线程：从 buffer 取帧，记录带宽
    std::atomic<bool> running{true};
    std::atomic<uint64_t> total_frames{0};

    std::thread consumer([&]() {
        SensorFrame frame;
        while (running.load()) { // running.load() 是对 原子变量（std::atomic） 进行读取操作的标准方式。
            if (buffer->pop(frame)) {
                monitor.recordBytes(frame.sensor_type, frame.data.size());
                total_frames.fetch_add(1);
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        // 清空 buffer 中的残留帧
        while (buffer->pop(frame)) {
            monitor.recordBytes(frame.sensor_type, frame.data.size());
            total_frames.fetch_add(1);
        }
    });

    // 主线程：每秒打印一次报告
    for (int i = 1; i <= monitor_duration_s; ++i) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        Logger::getInstance().info("--- 第 " + std::to_string(i) + " 秒报告 ---");
        std::string report = monitor.getReport();
        Logger::getInstance().info("\n" + report);
    }

    // 停止传感器和消费者
    ultrasonic.stop();
    radar.stop();
    camera.stop();
    running.store(false); // 通知消费者退出循环
    consumer.join(); // 等待消费者线程退出,如果不 join 就让 main 结束，消费者线程会被强制终止，可能导致未定义行为。

    // 输出最终报告
    Logger::getInstance().info("--- 最终报告 ---");
    Logger::getInstance().info("总消费帧数: " + std::to_string(total_frames.load()));
    std::string final_report = monitor.getReport();
    Logger::getInstance().info("\n" + final_report);

    Logger::getInstance().info("=== Step 7.1 测试完成 ===");
    return 0;
}