#include "sync/time_sync_manager.h"
#include "sensors/ultrasonic_sensor.h"
#include "sensors/radar_sensor.h"
#include "sensors/camera_sensor.h"
#include "core/ring_buffer.h"
#include "core/logger.h"
#include <iostream>
#include <iomanip>
#include <thread>

int main() {
    auto& logger = Logger::getInstance();
    auto& tsm = TimeSyncManager::getInstance();

    std::cout << "===== Step 5.1: TimeSyncManager 集中时间源测试 =====\n\n";

    // --- 测试1：基本时间戳获取 ---
    std::cout << "[测试1] 基本时间戳获取\n";
    Timestamp t1 = tsm.getTimestamp();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    Timestamp t2 = tsm.getTimestamp();

    auto diff_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();
    std::cout << "  两次调用间隔: " << std::fixed << std::setprecision(2)
              << diff_ms << " ms（预期 ≈10ms）\n";
    std::cout << "  结果: " << (diff_ms >= 9.0 && diff_ms <= 15.0 ? "PASS" : "FAIL") << "\n\n";

    // --- 测试2：单例唯一性 ---
    std::cout << "[测试2] 单例唯一性\n";
    auto& tsm2 = TimeSyncManager::getInstance();
    bool same = (&tsm == &tsm2);
    std::cout << "  两次 getInstance() 地址相同: " << (same ? "是" : "否") << "\n";
    std::cout << "  结果: " << (same ? "PASS" : "FAIL") << "\n\n";

    // --- 测试3：getElapsedMs ---
    std::cout << "[测试3] 运行时长\n";
    double elapsed = tsm.getElapsedMs();
    std::cout << "  系统已运行: " << std::fixed << std::setprecision(2)
              << elapsed << " ms\n";
    std::cout << "  结果: " << (elapsed > 0 ? "PASS" : "FAIL") << "\n\n";

    // --- 测试4：传感器使用 TimeSyncManager 时间戳 ---
    std::cout << "[测试4] 传感器集成测试\n";
    auto buffer_u = std::make_shared<RingBuffer<SensorFrame>>(16);
    auto buffer_r = std::make_shared<RingBuffer<SensorFrame>>(16);
    auto buffer_c = std::make_shared<RingBuffer<SensorFrame>>(16);

    UltrasonicSensor ultrasonic(buffer_u);
    RadarSensor radar(buffer_r);
    CameraSensor camera(buffer_c);

    // 启动所有传感器，运行 200ms
    ultrasonic.start();
    radar.start();
    camera.start();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    ultrasonic.stop();
    radar.stop();
    camera.stop();

    // 读取各传感器的帧，检查时间戳是否单调递增
    auto checkMonotonic = [](auto& buf, const std::string& name) {
        SensorFrame frame;
        Timestamp prev{};
        int count = 0;
        bool monotonic = true;

        while (buf->pop(frame)) {
            if (count > 0 && frame.timestamp <= prev) {
                monotonic = false;
            }
            prev = frame.timestamp;
            count++;
        }
        std::cout << "  " << name << ": " << count << " 帧, 时间戳单调递增: "
                  << (monotonic ? "是" : "否") << "\n";
        return monotonic && count > 0;
    };

    bool ok_u = checkMonotonic(buffer_u, "超声波");
    bool ok_r = checkMonotonic(buffer_r, "雷达  ");
    bool ok_c = checkMonotonic(buffer_c, "摄像头");
    std::cout << "  结果: " << (ok_u && ok_r && ok_c ? "PASS" : "FAIL") << "\n\n";

    // --- 汇总 ---
    int total = 4;
    int passed = (diff_ms >= 9.0 && diff_ms <= 15.0) + same + (elapsed > 0) + (ok_u && ok_r && ok_c);
    std::cout << "===== 测试完成: " << passed << "/" << total << " 通过 =====\n";

    return 0;
}
