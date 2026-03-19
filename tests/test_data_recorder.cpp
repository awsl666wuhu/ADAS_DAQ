#include "core/types.h"
#include "core/logger.h"
#include "data/data_recorder.h"
#include <iostream>
#include <vector>
#include <thread>
#include <chrono>

// Step 6.2 测试：DataRecorder 数据录制功能

// 创建模拟的传感器帧数据
SensorFrame createMockFrame(SensorType type, uint32_t seq, const std::vector<uint8_t>& data) {
    SensorFrame frame;
    frame.timestamp = std::chrono::steady_clock::now();
    frame.sensor_type = type;
    frame.sequence_number = seq;
    frame.data = data;
    return frame;
}

int main() {
    Logger::getInstance().info("=== Step 6.2: DataRecorder 测试 ===");

    // 创建录制器
    DataRecorder recorder;

    // 打开文件（假设有 3 种传感器）
    if (!recorder.open("test_recording.adaq", 3)) {
        Logger::getInstance().error("Failed to open recorder");
        return 1;
    }

    Logger::getInstance().info("开始录制数据...");

    // 模拟录制 10 帧数据（3 种传感器交替）
    for (uint32_t i = 0; i < 10; ++i) {
        // 超声波传感器数据（8 个 float，每个 4 字节）
        if (i % 3 == 0) {
            std::vector<uint8_t> ultrasonic_data(32);  // 8 * 4 = 32 字节
            for (size_t j = 0; j < 32; ++j) {
                ultrasonic_data[j] = static_cast<uint8_t>(i + j);
            }
            SensorFrame frame = createMockFrame(SensorType::Ultrasonic, i / 3, ultrasonic_data);
            recorder.writeFrame(frame);
            Logger::getInstance().info("写入 Ultrasonic 帧 #" + std::to_string(i / 3));
        }

        // 雷达传感器数据（模拟目标数据）
        else if (i % 3 == 1) {
            std::vector<uint8_t> radar_data(64);  // 假设 64 字节
            for (size_t j = 0; j < 64; ++j) {
                radar_data[j] = static_cast<uint8_t>((i * 10 + j) % 256);
            }
            SensorFrame frame = createMockFrame(SensorType::Radar, i / 3, radar_data);
            recorder.writeFrame(frame);
            Logger::getInstance().info("写入 Radar 帧 #" + std::to_string(i / 3));
        }

        // 摄像头传感器数据（较大数据）
        else {
            std::vector<uint8_t> camera_data(1024);  // 1KB 模拟图像数据
            for (size_t j = 0; j < 1024; ++j) {
                camera_data[j] = static_cast<uint8_t>((i + j) % 256);
            }
            SensorFrame frame = createMockFrame(SensorType::Camera, i / 3, camera_data);
            recorder.writeFrame(frame);
            Logger::getInstance().info("写入 Camera 帧 #" + std::to_string(i / 3));
        }

        // 模拟传感器采样间隔
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    Logger::getInstance().info("录制完成，总帧数: " + std::to_string(recorder.getFrameCount()));

    // 关闭录制器
    recorder.close();

    Logger::getInstance().info("=== 测试完成 ===");
    Logger::getInstance().info("请使用以下命令查看二进制文件内容：");
    Logger::getInstance().info("  hexdump -C -v test_recording.adaq | head -n 30");
    Logger::getInstance().info("  ls -lh test_recording.adaq");

    return 0;
}
