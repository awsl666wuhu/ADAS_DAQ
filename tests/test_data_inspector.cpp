#include "core/types.h"
#include "core/logger.h"
#include "core/ring_buffer.h"
#include "sensors/ultrasonic_sensor.h"
#include "sensors/radar_sensor.h"
#include "sensors/camera_sensor.h"
#include "data/data_recorder.h"
#include "data/data_inspector.h"
#include <iostream>
#include <thread>
#include <chrono>

// Step 6.5 测试：DataInspector 数据检查工具

int main() {
    Logger::getInstance().info("=== Step 6.5: DataInspector 数据检查工具测试 ===");

    const std::string filename = "test_inspect.adaq";
    const int record_duration_ms = 1000;

    // ========== 第一阶段：用真实传感器模拟器录制数据 ==========
    Logger::getInstance().info("--- Phase 1: 启动传感器并录制 " +
        std::to_string(record_duration_ms) + "ms ---");

    auto buffer = std::make_shared<RingBuffer<SensorFrame>>(500);

    UltrasonicSensor ultrasonic(buffer);
    RadarSensor radar(buffer);
    CameraSensor camera(buffer);

    DataRecorder recorder;
    if (!recorder.open(filename, 3)) {
        Logger::getInstance().error("Failed to open recorder");
        return 1;
    }

    // 启动所有传感器
    ultrasonic.start();
    radar.start();
    camera.start();

    // 从 RingBuffer 消费数据并录制 
    // 生产者-消费者模式：传感器线程是生产者，不断往 RingBuffer 里推数据；这个 while 循环是消费者，不断从 RingBuffer 里取数据落盘。
    // RingBuffer 在中间起到解耦和缓冲的作用，防止生产和消费速率不匹配时丢帧或阻塞。
    auto start_time = std::chrono::steady_clock::now();
    while (true) {
        auto elapsed = std::chrono::steady_clock::now() - start_time;
        if (std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count() >= record_duration_ms) {
            break; // 每次循环开始，计算从 start_time 到现在经过了多少毫秒。一旦超过 record_duration_ms（预设的录制时长），就退出循环，停止录制。
        }

        SensorFrame frame; // 创建一个 SensorFrame 对象，用于存储从 RingBuffer 中弹出的数据。
        if (buffer->pop(frame)) {
            recorder.writeFrame(frame); // 如果成功弹出，就调用 recorder.writeFrame() 写入文件。
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1)); // 如果弹出失败，就休眠 1 毫秒，避免忙等。
        }
    }


    // 停止传感器
    ultrasonic.stop();
    radar.stop();
    camera.stop();

    // 把 buffer 中剩余的帧也录制进去
    SensorFrame frame;
    while (buffer->pop(frame)) {
        recorder.writeFrame(frame);
    }

    Logger::getInstance().info("录制完成, 总帧数: " + std::to_string(recorder.getFrameCount()));
    recorder.close();

    // ========== 第二阶段：用 DataInspector 检查文件 ==========
    Logger::getInstance().info("--- Phase 2: 检查文件 ---");

    InspectReport report;
    if (!DataInspector::inspect(filename, report)) {
        Logger::getInstance().error("Inspection failed");
        return 1;
    }

    // 输出格式化报告
    std::string report_text = DataInspector::formatReport(report);
    Logger::getInstance().info("Inspection report:\n" + report_text);

    // ========== 第三阶段：验证关键指标 ==========
    Logger::getInstance().info("--- Phase 3: 验证关键指标 ---");

    // 检查帧数一致性
    if (report.total_frames == report.scanned_frames) {
        Logger::getInstance().info("Frame count consistency: OK (" +
            std::to_string(report.total_frames) + " frames)");
    } else {
        Logger::getInstance().error("Frame count MISMATCH: header=" +
            std::to_string(report.total_frames) + " scanned=" +
            std::to_string(report.scanned_frames));
    }

    // 检查各传感器是否都有数据
    for (const auto& [type, stats] : report.sensor_stats) {
        Logger::getInstance().info(std::string(sensorTypeToString(type)) +
            ": " + std::to_string(stats.frame_count) + " frames, " +
            std::to_string(static_cast<int>(stats.avg_frame_rate)) + " Hz");
    }

    Logger::getInstance().info("=== Step 6.5 测试完成 ===");
    return 0;
}