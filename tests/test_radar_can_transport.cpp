#include <iostream>
#include <iomanip>
#include <cstring>
#include <cmath>
#include <vector>
#include <thread>
#include <atomic>
#include <chrono>
#include "core/logger.h"
#include "sensors/radar_sensor.h"
#include "transport/can_bus.h"

// ── 雷达 CAN 信号定义（等价于 DBC 文件）──────────────
// 每个目标占一帧，CAN ID = 0x200 + target_index
// 4 个信号各 16 bit，共 64 bit = 8 字节
const uint32_t RADAR_BASE_ID = 0x200;

CANSignal sigRange()    { return {"Range",    0,  16, 0.01, 0.0,      false}; }
CANSignal sigVelocity() { return {"Velocity", 16, 16, 0.01, -327.68,  false}; }
CANSignal sigAngle()    { return {"Angle",    32, 16, 0.01, -327.68,  false}; }
CANSignal sigRCS()      { return {"RCS",      48, 16, 0.01, -327.68,  false}; }

// ── 编码：RadarTarget → CANFrame ─────────────────────
CANFrame encodeRadarTarget(const RadarTarget& target, int index) {
    CANFrame frame;
    frame.id  = RADAR_BASE_ID + index;
    frame.dlc = 8;
    std::memset(frame.data, 0, sizeof(frame.data));
    frame.timestamp = std::chrono::steady_clock::now();

    encodeSignal(frame, sigRange(),    target.range);
    encodeSignal(frame, sigVelocity(), target.velocity);
    encodeSignal(frame, sigAngle(),    target.angle);
    encodeSignal(frame, sigRCS(),      target.rcs);

    return frame;
}

// ── 解码：CANFrame → RadarTarget ─────────────────────
RadarTarget decodeRadarTarget(const CANFrame& frame) {
    RadarTarget target;
    target.range    = static_cast<float>(decodeSignal(frame, sigRange()));
    target.velocity = static_cast<float>(decodeSignal(frame, sigVelocity()));
    target.angle    = static_cast<float>(decodeSignal(frame, sigAngle()));
    target.rcs      = static_cast<float>(decodeSignal(frame, sigRCS()));
    return target;
}

// ── 打印辅助 ─────────────────────────────────────────
void printCANFrame(const CANFrame& frame) {
    std::cout << "  CAN ID : 0x" << std::hex << std::uppercase
              << std::setw(3) << std::setfill('0') << frame.id << std::dec
              << "  DLC: " << (int)frame.dlc << "  Data: [";
    for (int i = 0; i < frame.dlc; ++i) {
        if (i > 0) std::cout << " ";
        std::cout << std::hex << std::uppercase
                  << std::setw(2) << std::setfill('0') << (int)frame.data[i];
    }
    std::cout << std::dec << "]" << std::endl;
}

void printTarget(const std::string& label, const RadarTarget& t) {
    std::cout << "  " << label
              << " range=" << t.range << "m"
              << " vel=" << t.velocity << "m/s"
              << " angle=" << t.angle << "deg"
              << " rcs=" << t.rcs << "dBsm" << std::endl;
}

int main() {
    std::cout << "\n============================================" << std::endl;
    std::cout << "   ADAS-DAQ Step 4.4 雷达数据CAN传输测试"     << std::endl;
    std::cout << "============================================\n" << std::endl;

    auto& logger = Logger::getInstance();
    const double TOL = 0.01;  // 量化精度 = scale = 0.01
    int pass_count = 0, total = 0;

    // ── 测试1：单目标编解码闭环 ──────────────────────
    logger.info("测试 1：单目标编解码闭环");
    {
        RadarTarget original{50.25f, -12.34f, 30.56f, 5.67f};
        printTarget("[原始]", original);

        CANFrame frame = encodeRadarTarget(original, 0);
        printCANFrame(frame);

        RadarTarget decoded = decodeRadarTarget(frame);
        printTarget("[解码]", decoded);

        bool pass = std::fabs(decoded.range - original.range) <= TOL
                 && std::fabs(decoded.velocity - original.velocity) <= TOL
                 && std::fabs(decoded.angle - original.angle) <= TOL
                 && std::fabs(decoded.rcs - original.rcs) <= TOL;
        pass_count += pass; total++;
        std::cout << "  [" << (pass ? "PASS" : "FAIL")
                  << "] 单目标编解码一致" << std::endl;
    }

    // ── 测试2：多目标通过 VirtualCANBus 传输 ─────────
    logger.info("测试 2：多目标经 CAN 总线传输");
    {
        VirtualCANBus bus;

        // 构造 3 个雷达目标
        std::vector<RadarTarget> targets = {
            {120.50f,  -25.30f,  15.00f,  10.20f},
            {  5.00f,    0.50f, -45.00f,  -5.00f},
            {200.00f,   40.00f,  60.00f,  28.50f},
        };

        // 发送端：编码并 send
        for (int i = 0; i < (int)targets.size(); ++i) {
            bus.send(encodeRadarTarget(targets[i], i));
        }
        std::cout << "  发送 " << targets.size() << " 个目标到 CAN 总线" << std::endl;

        // 接收端：receive 并解码
        CANFrame frame;
        int idx = 0;
        bool all_pass = true;
        while (bus.receive(frame)) {
            RadarTarget decoded = decodeRadarTarget(frame);
            RadarTarget& orig = targets[idx];

            bool match = std::fabs(decoded.range - orig.range) <= TOL
                      && std::fabs(decoded.velocity - orig.velocity) <= TOL
                      && std::fabs(decoded.angle - orig.angle) <= TOL
                      && std::fabs(decoded.rcs - orig.rcs) <= TOL;

            std::cout << "  目标#" << idx << " CAN ID=0x"
                      << std::hex << frame.id << std::dec
                      << " → range=" << decoded.range
                      << "m [" << (match ? "OK" : "MISMATCH") << "]" << std::endl;

            if (!match) all_pass = false;
            idx++;
        }
        pass_count += all_pass; total++;
        std::cout << "  [" << (all_pass ? "PASS" : "FAIL")
                  << "] 多目标 CAN 传输一致" << std::endl;
    }

    // ── 测试3：多线程 — 雷达发送线程 + 回调接收 ──────
    logger.info("测试 3：多线程 — 发送线程 + 回调解码");
    {
        VirtualCANBus bus;
        const int TARGET_COUNT = 5;
        std::vector<RadarTarget> sent_targets;
        std::vector<RadarTarget> recv_targets;

        // 准备发送数据
        for (int i = 0; i < TARGET_COUNT; ++i) {
            sent_targets.push_back({
                10.0f + i * 20.0f,          // range: 10, 30, 50, 70, 90
                -10.0f + i * 5.0f,          // velocity: -10, -5, 0, 5, 10
                -20.0f + i * 10.0f,         // angle: -20, -10, 0, 10, 20
                static_cast<float>(i * 3.0)  // rcs: 0, 3, 6, 9, 12
            });
        }

        // 注册回调：收到帧就解码存入 recv_targets
        bus.onReceive([&recv_targets](const CANFrame& frame) {
            recv_targets.push_back(decodeRadarTarget(frame));
        });

        // 发送线程
        std::thread sender([&bus, &sent_targets]() {
            for (int i = 0; i < (int)sent_targets.size(); ++i) {
                bus.send(encodeRadarTarget(sent_targets[i], i));
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        });

        sender.join();

        // 验证
        bool pass = (recv_targets.size() == sent_targets.size());
        for (int i = 0; i < (int)sent_targets.size() && pass; ++i) {
            pass = std::fabs(recv_targets[i].range - sent_targets[i].range) <= TOL
                && std::fabs(recv_targets[i].velocity - sent_targets[i].velocity) <= TOL;
        }
        pass_count += pass; total++;
        std::cout << "  回调接收 " << recv_targets.size() << " 个目标 (期望 "
                  << TARGET_COUNT << ")" << std::endl;
        std::cout << "  [" << (pass ? "PASS" : "FAIL")
                  << "] 多线程回调解码一致" << std::endl;
    }

    // ── 汇总 ────────────────────────────────────────
    std::cout << "\n  结果: " << pass_count << "/" << total
              << " 测试通过" << std::endl;

    logger.info("Step 4.4 验证完成 — 雷达数据 CAN 传输正常");
    return (pass_count == total) ? 0 : 1;
}