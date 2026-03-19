#include "core/types.h"
#include "core/logger.h"
#include "data/data_recorder.h"
#include "data/data_player.h"
#include <iostream>
#include <vector>
#include <thread>
#include <chrono>

// Step 6.3 测试：DataPlayer 数据回放 + 录制回放一致性验证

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
    Logger::getInstance().info("=== Step 6.3: DataPlayer 回放 + 一致性验证 ===");

    const std::string filename = "test_recording.adaq";

    // ========== 第一阶段：录制 ==========
    Logger::getInstance().info("--- Phase 1: 录制数据 ---");

    std::vector<SensorFrame> original_frames;  // 保存原始帧，用于后续对比

    {
        DataRecorder recorder;
        if (!recorder.open(filename, 3)) {
            Logger::getInstance().error("Failed to open recorder");
            return 1;
        }

        for (uint32_t i = 0; i < 10; ++i) {
            SensorFrame frame;

            if (i % 3 == 0) {
                std::vector<uint8_t> data(32);
                for (size_t j = 0; j < 32; ++j) {
                    data[j] = static_cast<uint8_t>(i + j);
                }
                frame = createMockFrame(SensorType::Ultrasonic, i / 3, data);
            } else if (i % 3 == 1) {
                std::vector<uint8_t> data(64);
                for (size_t j = 0; j < 64; ++j) {
                    data[j] = static_cast<uint8_t>((i * 10 + j) % 256);
                }
                frame = createMockFrame(SensorType::Radar, i / 3, data);
            } else {
                std::vector<uint8_t> data(1024);
                for (size_t j = 0; j < 1024; ++j) {
                    data[j] = static_cast<uint8_t>((i + j) % 256);
                }
                frame = createMockFrame(SensorType::Camera, i / 3, data);
            }

            recorder.writeFrame(frame);
            original_frames.push_back(frame);  // 保留一份原件

            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }

        Logger::getInstance().info("录制完成，总帧数: " + std::to_string(recorder.getFrameCount()));
        recorder.close();
    }  // recorder 离开作用域，自动析构

    // ========== 第二阶段：回放 ==========
    Logger::getInstance().info("--- Phase 2: 回放数据 ---");

    DataPlayer player;
    if (!player.open(filename)) {
        Logger::getInstance().error("Failed to open player");
        return 1;
    }

    Logger::getInstance().info("文件头信息 - 传感器数: " + std::to_string(player.getSensorCount()) +
        ", 总帧数: " + std::to_string(player.getTotalFrames()));

    std::vector<SensorFrame> playback_frames;
    SensorFrame frame;
    while (player.readNextFrame(frame)) {
        playback_frames.push_back(frame);
        Logger::getInstance().info("读取帧 #" + std::to_string(player.getFramesRead()) +
            ": type=" + sensorTypeToString(frame.sensor_type) +
            ", seq=" + std::to_string(frame.sequence_number) +
            ", data_size=" + std::to_string(frame.data.size()));
    }

    player.close();

    // ========== 第三阶段：逐帧对比 ==========
    Logger::getInstance().info("--- Phase 3: 一致性验证 ---");

    if (original_frames.size() != playback_frames.size()) {
        Logger::getInstance().error("帧数不一致! 原始=" +
            std::to_string(original_frames.size()) + ", 回放=" +
            std::to_string(playback_frames.size()));
        return 1;
    }

    bool all_match = true;
    for (size_t i = 0; i < original_frames.size(); ++i) {
        const auto& orig = original_frames[i];
        const auto& play = playback_frames[i];

        bool type_ok = (orig.sensor_type == play.sensor_type);
        bool seq_ok = (orig.sequence_number == play.sequence_number);
        bool size_ok = (orig.data.size() == play.data.size());
        bool data_ok = size_ok && (orig.data == play.data);

        if (!type_ok || !seq_ok || !data_ok) {
            Logger::getInstance().error("Frame #" + std::to_string(i) + " MISMATCH:" +
                " type=" + std::to_string(type_ok) +
                " seq=" + std::to_string(seq_ok) +
                " data=" + std::to_string(data_ok));
            all_match = false;
        }
    }

    if (all_match) {
        Logger::getInstance().info("ALL " + std::to_string(original_frames.size()) +
            " frames verified: data integrity OK");
    } else {
        Logger::getInstance().error("Data integrity check FAILED");
        return 1;
    }

    Logger::getInstance().info("=== Step 6.3 测试完成 ===");
    return 0;
}