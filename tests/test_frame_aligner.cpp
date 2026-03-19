#include "sync/frame_aligner.h"
#include "sync/time_sync_manager.h"
#include "sensors/ultrasonic_sensor.h"
#include "sensors/radar_sensor.h"
#include "sensors/camera_sensor.h"
#include "core/ring_buffer.h"
#include <iostream>
#include <iomanip>
#include <thread>

// 辅助函数：创建一个指定时间戳和类型的 SensorFrame
SensorFrame makeFrame(SensorType type, Timestamp ts, uint32_t seq) {
    SensorFrame f;
    f.sensor_type = type;
    f.timestamp = ts;
    f.sequence_number = seq;
    return f;
}

// 辅助函数：基准时间 + 偏移毫秒
Timestamp offsetMs(Timestamp base, double ms) {
    return base + std::chrono::microseconds(static_cast<int64_t>(ms * 1000));
}

int main() {
    std::cout << "===== Step 5.3: FrameAligner 帧对齐器测试 =====\n\n";

    auto base = std::chrono::steady_clock::now();
    int passed = 0;
    int total = 4;

    // --- 测试1：基本对齐 ---
    std::cout << "[测试1] 基本对齐（3帧在窗口内）\n";
    {
        FrameAligner aligner(20.0,
            {SensorType::Ultrasonic, SensorType::Radar, SensorType::Camera},
            SensorType::Ultrasonic);

        // 超声波 t=100ms，雷达 t=112ms，摄像头 t=105ms → 都在 ±20ms 内
        aligner.addFrame(makeFrame(SensorType::Ultrasonic, offsetMs(base, 100), 1));
        aligner.addFrame(makeFrame(SensorType::Radar,      offsetMs(base, 112), 1));
        aligner.addFrame(makeFrame(SensorType::Camera,     offsetMs(base, 105), 1));

        auto result = aligner.tryAlign();
        bool ok = result.has_value() && result->frames.size() == 3;
        if (ok) {
            double ref_ms = std::chrono::duration<double, std::milli>(
                result->ref_time - base).count();
            std::cout << "  参考时间: " << std::fixed << std::setprecision(1)
                      << ref_ms << " ms（预期 ≈100）\n";
            for (auto& [type, frame] : result->frames) {
                double t = std::chrono::duration<double, std::milli>(
                    frame.timestamp - base).count();
                std::cout << "  " << sensorTypeToString(type) << ": t=" << t << " ms\n";
            }
        }
        std::cout << "  结果: " << (ok ? "PASS" : "FAIL") << "\n\n";
        passed += ok;
    }

    // --- 测试2：超出窗口导致对齐失败 ---
    std::cout << "[测试2] 超出窗口（摄像头偏移 50ms）\n";
    {
        FrameAligner aligner(20.0,
            {SensorType::Ultrasonic, SensorType::Radar, SensorType::Camera},
            SensorType::Ultrasonic);

        aligner.addFrame(makeFrame(SensorType::Ultrasonic, offsetMs(base, 100), 1));
        aligner.addFrame(makeFrame(SensorType::Radar,      offsetMs(base, 110), 1));
        aligner.addFrame(makeFrame(SensorType::Camera,     offsetMs(base, 150), 1)); // 差 50ms

        auto result = aligner.tryAlign();
        bool ok = !result.has_value();  // 应该失败
        std::cout << "  对齐结果: " << (result.has_value() ? "成功" : "失败（符合预期）") << "\n";
        std::cout << "  结果: " << (ok ? "PASS" : "FAIL") << "\n\n";
        passed += ok;
    }

    // --- 测试3：连续多组对齐 ---
    std::cout << "[测试3] 连续对齐多组\n";
    {
        FrameAligner aligner(20.0,
            {SensorType::Ultrasonic, SensorType::Radar, SensorType::Camera},
            SensorType::Ultrasonic);

        // 第一组：t≈100ms
        aligner.addFrame(makeFrame(SensorType::Ultrasonic, offsetMs(base, 100), 1));
        aligner.addFrame(makeFrame(SensorType::Radar,      offsetMs(base, 108), 1));
        aligner.addFrame(makeFrame(SensorType::Camera,     offsetMs(base, 103), 1));

        // 第二组：t≈200ms
        aligner.addFrame(makeFrame(SensorType::Ultrasonic, offsetMs(base, 200), 2));
        aligner.addFrame(makeFrame(SensorType::Radar,      offsetMs(base, 215), 2));
        aligner.addFrame(makeFrame(SensorType::Camera,     offsetMs(base, 207), 2));

        auto g1 = aligner.tryAlign();
        auto g2 = aligner.tryAlign();
        auto g3 = aligner.tryAlign();  // 应该没有第三组

        bool ok = g1.has_value() && g2.has_value() && !g3.has_value();
        if (g1) {
            double ref1 = std::chrono::duration<double, std::milli>(g1->ref_time - base).count();
            std::cout << "  组1 参考时间: " << std::fixed << std::setprecision(1)
                      << ref1 << " ms（预期 ≈100）\n";
        }
        if (g2) {
            double ref2 = std::chrono::duration<double, std::milli>(g2->ref_time - base).count();
            std::cout << "  组2 参考时间: " << ref2 << " ms（预期 ≈200）\n";
        }
        std::cout << "  第三次 tryAlign: " << (g3.has_value() ? "有值（异常）" : "nullopt（正确）") << "\n";
        std::cout << "  结果: " << (ok ? "PASS" : "FAIL") << "\n\n";
        passed += ok;
    }

    // --- 测试4：真实传感器集成测试 ---
    std::cout << "[测试4] 真实传感器集成（运行300ms）\n";
    {
        auto& tsm = TimeSyncManager::getInstance();
        tsm.registerSensor(SensorType::Ultrasonic, 100.0,  50.0);
        tsm.registerSensor(SensorType::Radar,     -300.0, 150.0);
        tsm.registerSensor(SensorType::Camera,     500.0, 200.0);

        auto buf_u = std::make_shared<RingBuffer<SensorFrame>>(64);
        auto buf_r = std::make_shared<RingBuffer<SensorFrame>>(64);
        auto buf_c = std::make_shared<RingBuffer<SensorFrame>>(64);

        UltrasonicSensor ultrasonic(buf_u);
        RadarSensor radar(buf_r);
        CameraSensor camera(buf_c);

        ultrasonic.start();
        radar.start();
        camera.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        ultrasonic.stop();
        radar.stop();
        camera.stop();

        // 把所有帧喂给对齐器（窗口 ±25ms）
        FrameAligner aligner(25.0,
            {SensorType::Ultrasonic, SensorType::Radar, SensorType::Camera},
            SensorType::Ultrasonic);

        SensorFrame f;
        while (buf_u->pop(f)) aligner.addFrame(f);
        while (buf_r->pop(f)) aligner.addFrame(f);
        while (buf_c->pop(f)) aligner.addFrame(f);

        // 尝试对齐所有组
        int group_count = 0;
        while (auto group = aligner.tryAlign()) {
            group_count++;
            double ref = std::chrono::duration<double, std::milli>(
                group->ref_time - base).count();
            std::cout << "  组" << group_count << ": ref=" << std::fixed
                      << std::setprecision(1) << ref << "ms, 传感器数="
                      << group->frames.size() << "\n";
        }

        bool ok = group_count > 0;
        std::cout << "  共对齐 " << group_count << " 组\n";
        std::cout << "  结果: " << (ok ? "PASS" : "FAIL") << "\n\n";
        passed += ok;
    }

    // --- 汇总 ---
    std::cout << "===== 测试完成: " << passed << "/" << total << " 通过 =====\n";
    return 0;
}