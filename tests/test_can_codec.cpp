#include <iostream>
#include <iomanip>
#include <cstring>
#include <cmath>
#include "core/logger.h"
#include "transport/can_bus.h"

// 打印 CANFrame 的内容（十六进制格式）
void printCANFrame(const CANFrame& frame) {
    std::cout << "  CAN ID : 0x" << std::hex << std::uppercase
              << std::setw(3) << std::setfill('0') << frame.id << std::dec
              << "  DLC: " << (int)frame.dlc
              << "  Data: [";
    for (int i = 0; i < frame.dlc; ++i) {
        if (i > 0) std::cout << " ";
        std::cout << std::hex << std::uppercase
                  << std::setw(2) << std::setfill('0')
                  << (int)frame.data[i];
    }
    std::cout << std::dec << "]" << std::endl;
}

// 编解码闭环测试辅助函数
bool testSignal(const std::string& name, const CANSignal& sig,
                double input, double tolerance = 0.001) {
    CANFrame frame;
    frame.id = 0x200;
    frame.dlc = 8;
    std::memset(frame.data, 0, sizeof(frame.data));

    encodeSignal(frame, sig, input);
    double output = decodeSignal(frame, sig);

    bool pass = std::fabs(output - input) <= tolerance;
    std::cout << "  [" << (pass ? "PASS" : "FAIL") << "] "
              << name << ": 输入=" << input
              << " → 编码 → 解码=" << output;
    if (!pass) std::cout << " (误差=" << std::fabs(output - input) << ")";
    std::cout << std::endl;
    return pass;
}

int main() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "   ADAS-DAQ Step 4.2 CAN 信号编解码测试" << std::endl;
    std::cout << "========================================\n" << std::endl;

    auto& logger = Logger::getInstance();
    int pass_count = 0, total = 0;

    // ── 测试1：单信号编解码 ──────────────────────────
    logger.info("测试 1：单信号编解码闭环");

    CANSignal range_sig;
    range_sig.name = "Radar_Range";
    range_sig.start_bit = 0;
    range_sig.length = 12;
    range_sig.scale = 0.1;
    range_sig.offset = 0.0;
    range_sig.is_big_endian = false;

    // scale=0.1 → 精度 0.1m，所以 tolerance 设为 0.1
    pass_count += testSignal("距离=12.5m", range_sig, 12.5, 0.1);  total++;
    pass_count += testSignal("距离=0.0m",  range_sig, 0.0,  0.1);  total++;
    pass_count += testSignal("距离=409.5m", range_sig, 409.5, 0.1); total++;

    // ── 测试2：同一帧内多信号不互相干扰 ─────────────
    logger.info("测试 2：同一帧多信号编码");

    CANFrame multi_frame;
    multi_frame.id = 0x200;
    multi_frame.dlc = 8;
    std::memset(multi_frame.data, 0, sizeof(multi_frame.data));

    CANSignal vel_sig;
    vel_sig.name = "Radar_Velocity";
    vel_sig.start_bit = 12;
    vel_sig.length = 12;
    vel_sig.scale = 0.05;
    vel_sig.offset = -100.0;
    vel_sig.is_big_endian = false;

    // 先编码距离到 bit0~11，再编码速度到 bit12~23
    encodeSignal(multi_frame, range_sig, 25.0);
    encodeSignal(multi_frame, vel_sig, -30.0);

    std::cout << "  编码后帧内容：" << std::endl;
    printCANFrame(multi_frame);

    double decoded_range = decodeSignal(multi_frame, range_sig);
    double decoded_vel   = decodeSignal(multi_frame, vel_sig);

    std::cout << "  解码距离: " << decoded_range << "m (期望 25.0m)" << std::endl;
    std::cout << "  解码速度: " << decoded_vel << "km/h (期望 -30.0km/h)" << std::endl;

    bool multi_pass = (std::fabs(decoded_range - 25.0) <= 0.1)
                   && (std::fabs(decoded_vel - (-30.0)) <= 0.05);
    pass_count += multi_pass; total++;
    std::cout << "  [" << (multi_pass ? "PASS" : "FAIL")
              << "] 多信号互不干扰" << std::endl;

    // ── 汇总 ────────────────────────────────────────
    std::cout << "\n  结果: " << pass_count << "/" << total
              << " 测试通过" << std::endl;

    logger.info("Step 4.2 验证完成 — CAN 信号编解码正常");
    return (pass_count == total) ? 0 : 1;
}

// [FA 80 57 00 00 00 00 00] 是怎么算出来的
// 两个信号编码进同一帧，我们手算一遍：

// 信号A — 距离 25.0m（start_bit=0, length=12, scale=0.1, offset=0）


// raw = (25.0 - 0) / 0.1 = 250
// 250 的二进制（12位）= 0000 1111 1010

// 按 Intel 字节序逐位写入：
//   i=0~7  → bit_pos 0~7  → data[0] 的 bit0~7
//   i=8~11 → bit_pos 8~11 → data[1] 的 bit0~3

// data[0] = bit7..bit0 = 1111 1010 = 0xFA ✓
// data[1] 低4位       = 0000       （250 的高4位全是0）
// 信号B — 速度 -30.0 km/h（start_bit=12, length=12, scale=0.05, offset=-100）


// raw = (-30.0 - (-100.0)) / 0.05 = 70 / 0.05 = 1400
// 1400 的二进制（12位）= 0101 0111 1000

// 按 Intel 字节序，从 bit12 开始写入：
//   i=0~3  → bit_pos 12~15 → data[1] 的 bit4~7
//   i=4~11 → bit_pos 16~23 → data[2] 的 bit0~7

// 1400 低4位 = 1000 → data[1] bit4~7 = 1000
// 1400 高8位 = 0101 0111 → data[2] = 0101 0111 = 0x57
// 合并 data[1]：


//          bit7 bit6 bit5 bit4 | bit3 bit2 bit1 bit0
// 来自速度:   1    0    0    0  |  （不动）
// 来自距离:                      0    0    0    0
// data[1] = 1000 0000 = 0x80 ✓
// 完整结果：


// data: [FA] [80] [57] [00] [00] [00] [00] [00]
//        ↑    ↑    ↑
//     距离低8位 共享字节 速度高8位