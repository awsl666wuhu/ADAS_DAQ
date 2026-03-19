#include "sync/time_sync_manager.h"
#include "sensors/ultrasonic_sensor.h"
#include "sensors/radar_sensor.h"
#include "sensors/camera_sensor.h"
#include "core/ring_buffer.h"
#include <iostream>
#include <iomanip>
#include <thread>
#include <cmath>

int main() {
    auto& tsm = TimeSyncManager::getInstance();

    std::cout << "===== Step 5.2: 模拟时钟漂移测试 =====\n\n";

    // 注册漂移参数（单位：微秒）
    // 摄像头：固定快 500μs（0.5ms），抖动 ±200μs
    // 雷达：  固定慢 300μs（-0.3ms），抖动 ±150μs
    // 超声波：固定快 100μs（0.1ms），抖动 ±50μs
    tsm.registerSensor(SensorType::Camera,     500.0, 200.0);
    tsm.registerSensor(SensorType::Radar,     -300.0, 150.0);
    tsm.registerSensor(SensorType::Ultrasonic,  100.0,  50.0);

    // --- 测试1：漂移差异可观测 ---
    std::cout << "[测试1] 不同传感器时间戳存在差异\n";
    Timestamp t_real = tsm.getTimestamp();
    Timestamp t_cam  = tsm.getTimestamp(SensorType::Camera);
    Timestamp t_rad  = tsm.getTimestamp(SensorType::Radar);
    Timestamp t_ult  = tsm.getTimestamp(SensorType::Ultrasonic);

    auto diffUs = [](Timestamp a, Timestamp b) {
        return std::chrono::duration<double, std::micro>(a - b).count();
    };

    double cam_diff = diffUs(t_cam, t_real);
    double rad_diff = diffUs(t_rad, t_real);
    double ult_diff = diffUs(t_ult, t_real);

    std::cout << "  摄像头 vs 真实: " << std::fixed << std::setprecision(1)
              << cam_diff << " μs（预期 ≈+500±200）\n";
    std::cout << "  雷达   vs 真实: " << rad_diff << " μs（预期 ≈-300±150）\n";
    std::cout << "  超声波 vs 真实: " << ult_diff << " μs（预期 ≈+100±50）\n";

    // 摄像头应该比真实时间快（正偏移），雷达应该慢（负偏移）
    bool test1 = (cam_diff > 0) && (rad_diff < 0) && (ult_diff > 0);
    std::cout << "  结果: " << (test1 ? "PASS" : "FAIL") << "\n\n";

    // --- 测试2：抖动范围验证 ---
    std::cout << "[测试2] 抖动范围验证（摄像头，采样100次）\n";
    double min_diff = 1e9, max_diff = -1e9;
    for (int i = 0; i < 100; ++i) {
        Timestamp real = tsm.getTimestamp();
        Timestamp cam  = tsm.getTimestamp(SensorType::Camera);
        double d = diffUs(cam, real);
        min_diff = std::min(min_diff, d);
        max_diff = std::max(max_diff, d);
    }
    std::cout << "  偏移范围: [" << std::fixed << std::setprecision(1)
              << min_diff << ", " << max_diff << "] μs\n";
    std::cout << "  预期范围: [300, 700] μs（bias=500 ± jitter=200）\n";

    // 允许一点误差（now() 调用本身有微小时间差）
    bool test2 = (min_diff > 200) && (max_diff < 800);
    std::cout << "  结果: " << (test2 ? "PASS" : "FAIL") << "\n\n";

    // --- 测试3：未注册传感器返回真实时间 ---
    std::cout << "[测试3] 向后兼容（无参数版本）\n";
    Timestamp ta = tsm.getTimestamp();
    Timestamp tb = tsm.getTimestamp();
    double no_drift_diff = std::abs(diffUs(tb, ta));
    std::cout << "  两次无参调用差: " << no_drift_diff << " μs（预期 <100μs）\n";
    bool test3 = (no_drift_diff < 100);
    std::cout << "  结果: " << (test3 ? "PASS" : "FAIL") << "\n\n";

    // --- 测试4：传感器集成测试 ---
    std::cout << "[测试4] 传感器集成 — 三传感器运行200ms\n";
    auto buf_u = std::make_shared<RingBuffer<SensorFrame>>(32);
    auto buf_r = std::make_shared<RingBuffer<SensorFrame>>(32);
    auto buf_c = std::make_shared<RingBuffer<SensorFrame>>(32);

    UltrasonicSensor ultrasonic(buf_u);
    RadarSensor radar(buf_r);
    CameraSensor camera(buf_c);

    ultrasonic.start();
    radar.start();
    camera.start();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    ultrasonic.stop();
    radar.stop();
    camera.stop();

    // 收集每个传感器的第一帧时间戳，验证它们之间有差异
    SensorFrame f_u, f_r, f_c;
    buf_u->pop(f_u);
    buf_r->pop(f_r);
    buf_c->pop(f_c);

    double ur_diff = std::abs(diffUs(f_u.timestamp, f_r.timestamp));
    double uc_diff = std::abs(diffUs(f_u.timestamp, f_c.timestamp));
    std::cout << "  超声波 vs 雷达 首帧时间差: " << std::fixed << std::setprecision(1)
              << ur_diff << " μs\n";
    std::cout << "  超声波 vs 摄像头 首帧时间差: " << uc_diff << " μs\n";

    // 帧之间的时间差应该存在（不完全相同）
    bool test4 = (ur_diff > 0) || (uc_diff > 0);
    std::cout << "  结果: " << (test4 ? "PASS" : "FAIL") << "\n\n";

    // --- 汇总 ---
    int passed = test1 + test2 + test3 + test4;
    std::cout << "===== 测试完成: " << passed << "/4 通过 =====\n";

    return 0;
}
