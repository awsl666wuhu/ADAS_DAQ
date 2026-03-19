#include "core/types.h"
#include "core/logger.h"
#include "data/data_recorder.h"
#include "data/data_player.h"
#include <iostream>
#include <vector>
#include <thread>
#include <chrono>
#include <cmath>

// Step 6.4 测试：带时间间隔的回放 + 倍速控制

SensorFrame createMockFrame(SensorType type, uint32_t seq, const std::vector<uint8_t>& data) {
    SensorFrame frame;
    frame.timestamp = std::chrono::steady_clock::now();
    frame.sensor_type = type;
    frame.sequence_number = seq;
    frame.data = data;
    return frame;
}

// 执行一次回放测试，返回实际耗时（毫秒）
double runPlaybackTest(const std::string& filename, double speed) {
    DataPlayer player;
    if (!player.open(filename)) {
        Logger::getInstance().error("Failed to open player");
        return -1.0;
    }

    uint64_t frame_count = 0;

    auto start = std::chrono::steady_clock::now();

    // 闭包的核心价值是将函数与它所需的上下文打包在一起，使得函数接口保持简洁通用，而每个使用者可以自由携带自己的额外状态。这也是回调模式、策略模式等设计中 lambda 比函数指针更强大的原因——函数指针无法捕获环境。
    uint64_t played = player.play([&frame_count](const SensorFrame& frame) {
        frame_count++;
        Logger::getInstance().info("  [" + std::to_string(frame_count) + "] " +
            sensorTypeToString(frame.sensor_type) +
            " seq=" + std::to_string(frame.sequence_number) +
            " size=" + std::to_string(frame.data.size()));
    }, speed);

    auto end = std::chrono::steady_clock::now();
    double elapsed_ms = std::chrono::duration<double, std::milli>(end - start).count();

    player.close();

    Logger::getInstance().info("Speed " + std::to_string(speed) + "x: played " +
        std::to_string(played) + " frames in " +
        std::to_string(static_cast<int>(elapsed_ms)) + " ms");

    return elapsed_ms;
}

int main() {
    Logger::getInstance().info("=== Step 6.4: 带时间间隔的回放测试 ===");

    const std::string filename = "test_playback.adaq";
    const int frame_count = 5;
    const int interval_ms = 50;

    // ========== 第一阶段：录制已知间隔的数据 ==========
    Logger::getInstance().info("--- Phase 1: 录制 " + std::to_string(frame_count) +
        " 帧, 间隔 " + std::to_string(interval_ms) + "ms ---");

    {
        DataRecorder recorder;
        if (!recorder.open(filename, 3)) {
            Logger::getInstance().error("Failed to open recorder");
            return 1;
        }

        for (uint32_t i = 0; i < frame_count; ++i) {
            std::vector<uint8_t> data(32);
            for (size_t j = 0; j < 32; ++j) {
                data[j] = static_cast<uint8_t>(i + j);
            }

            SensorType type;
            if (i % 3 == 0) type = SensorType::Ultrasonic;
            else if (i % 3 == 1) type = SensorType::Radar;
            else type = SensorType::Camera;

            SensorFrame frame = createMockFrame(type, i, data);
            recorder.writeFrame(frame);

            if (i < frame_count - 1) { 
                // 最后一帧后不 sleep
                std::this_thread::sleep_for(std::chrono::milliseconds(interval_ms));
            }
        }

        Logger::getInstance().info("录制完成, 总帧数: " + std::to_string(recorder.getFrameCount()));
        recorder.close();
    }

    double expected_ms = static_cast<double>((frame_count - 1) * interval_ms);
    Logger::getInstance().info("理论帧间总时长: " + std::to_string(static_cast<int>(expected_ms)) + " ms");

    // ========== 第二阶段：1.0x 原速回放 ==========
    Logger::getInstance().info("--- Phase 2: 1.0x 原速回放 ---");
    double time_1x = runPlaybackTest(filename, 1.0);

    // ========== 第三阶段：2.0x 倍速回放 ==========
    Logger::getInstance().info("--- Phase 3: 2.0x 倍速回放 ---");
    double time_2x = runPlaybackTest(filename, 2.0);

    // ========== 第四阶段：0.5x 慢速回放 ==========
    Logger::getInstance().info("--- Phase 4: 0.5x 慢速回放 ---");
    double time_05x = runPlaybackTest(filename, 0.5);

    // ========== 结果汇总 ==========
    Logger::getInstance().info("--- 结果汇总 ---");
    Logger::getInstance().info("录制帧间总时长: " + std::to_string(static_cast<int>(expected_ms)) + " ms");
    Logger::getInstance().info("1.0x 实际耗时: " + std::to_string(static_cast<int>(time_1x)) +
        " ms (预期 ~" + std::to_string(static_cast<int>(expected_ms)) + " ms)");
    Logger::getInstance().info("2.0x 实际耗时: " + std::to_string(static_cast<int>(time_2x)) +
        " ms (预期 ~" + std::to_string(static_cast<int>(expected_ms / 2.0)) + " ms)");
    Logger::getInstance().info("0.5x 实际耗时: " + std::to_string(static_cast<int>(time_05x)) +
        " ms (预期 ~" + std::to_string(static_cast<int>(expected_ms * 2.0)) + " ms)");

    Logger::getInstance().info("=== Step 6.4 测试完成 ===");
    return 0;
}