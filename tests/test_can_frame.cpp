#include <iostream>
#include <iomanip>
#include <cstring>
#include "core/types.h"
#include "core/logger.h"
#include "transport/can_bus.h"

// 打印 CANFrame 的内容（十六进制格式，模拟总线抓包工具显示）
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

int main() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "   ADAS-DAQ Step 4.1 CAN 帧结构测试"    << std::endl;
    std::cout << "========================================\n" << std::endl;

    auto& logger = Logger::getInstance();

    // ── 测试1：构造一个基础 CANFrame ──────────────────────
    logger.info("测试 1：构造并打印 CANFrame");

    CANFrame frame1;
    frame1.id  = 0x200;           // 雷达常用 ID 段
    frame1.dlc = 4;               // 使用前 4 字节
    std::memset(frame1.data, 0, sizeof(frame1.data));
    frame1.data[0] = 0xAF;        // 模拟编码后的原始字节
    frame1.data[1] = 0x02;
    frame1.data[2] = 0x7B;
    frame1.data[3] = 0x00;
    frame1.timestamp = std::chrono::steady_clock::now();

    printCANFrame(frame1);

    // ── 测试2：构造一个 CANSignal，描述信号布局 ──────────
    logger.info("测试 2：构造并打印 CANSignal");

    CANSignal sig;
    sig.name         = "Radar_Range";
    sig.start_bit    = 0;
    sig.length       = 12;       // 12 bit，可表示原始值 0~4095
    sig.scale        = 0.01;     // 物理值 = raw * 0.01，精度 0.01m
    sig.offset       = 0.0;
    sig.is_big_endian = false;   // Intel 字节序（小端）

    std::cout << "  信号名: " << sig.name << std::endl;
    std::cout << "  起始位: bit" << (int)sig.start_bit
              << "  长度: " << (int)sig.length << " bits" << std::endl;
    std::cout << "  量化: physical = raw × " << sig.scale
              << " + " << sig.offset << std::endl;
    std::cout << "  字节序: " << (sig.is_big_endian ? "Motorola(大端)" : "Intel(小端)")
              << std::endl;
    std::cout << "  可表示范围: "
              << sig.offset << "m ~ "
              << ((1 << sig.length) - 1) * sig.scale + sig.offset
              << "m" << std::endl;

    // ── 测试3：构造多帧，模拟不同传感器的 ID 分配 ────────
    logger.info("测试 3：模拟多传感器 CAN ID 分配");

    struct SensorCANInfo {
        const char* name;
        uint32_t    base_id;
        uint8_t     dlc;
    };

    SensorCANInfo sensors[] = {
        {"Ultrasonic_Front", 0x100, 8},  // 8探头，每探头用1字节
        {"Radar_Target1",    0x200, 8},  // 目标1：range+velocity+angle
        {"Radar_Target2",    0x201, 8},  // 目标2
        {"Camera_Meta",      0x300, 4},  // 摄像头元数据（帧号+曝光）
    };

    for (auto& s : sensors) {
        CANFrame f;
        f.id  = s.base_id;
        f.dlc = s.dlc;
        std::memset(f.data, 0xAA, sizeof(f.data));  // 0xAA = 占位数据
        f.timestamp = std::chrono::steady_clock::now();
        std::cout << "  [" << s.name << "] ";
        printCANFrame(f);
    }

    logger.info("Step 4.1 验证完成 — CANFrame & CANSignal 结构正常");
    return 0;
}