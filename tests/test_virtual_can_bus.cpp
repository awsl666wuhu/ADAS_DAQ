#include <iostream>
#include <iomanip>
#include <cstring>
#include <thread>
#include <atomic>
#include <chrono>
#include "core/logger.h"
#include "transport/can_bus.h"

// 打印 CANFrame（复用之前的）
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

// 构造一个测试用 CANFrame
CANFrame makeFrame(uint32_t id, uint8_t seq) {
    CANFrame f;
    f.id  = id;
    f.dlc = 8;
    std::memset(f.data, 0, sizeof(f.data)); // 把 CAN 帧的数据区全部清零
    f.data[0] = seq;  // 用第一个字节存序列号，方便验证顺序
    f.timestamp = std::chrono::steady_clock::now();
    return f;
}

int main() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "   ADAS-DAQ Step 4.3 虚拟CAN总线测试"    << std::endl;
    std::cout << "========================================\n" << std::endl;

    auto& logger = Logger::getInstance();

    // ── 测试1：单线程基础收发 ────────────────────────
    logger.info("测试 1：单线程基础收发");
    {
        VirtualCANBus bus;

        bus.send(makeFrame(0x100, 1));
        bus.send(makeFrame(0x200, 2));
        bus.send(makeFrame(0x300, 3));

        std::cout << "  发送 3 帧，队列待接收: " << bus.pending() << std::endl;

        CANFrame f;
        int count = 0;
        while (bus.receive(f)) {
            std::cout << "  接收第 " << ++count << " 帧: ";
            printCANFrame(f);
        }

        bool pass = (count == 3 && bus.pending() == 0);
        std::cout << "  [" << (pass ? "PASS" : "FAIL")
                  << "] 收发数量一致，队列已清空" << std::endl;
    }

    // ── 测试2：回调触发验证 ──────────────────────────
    logger.info("测试 2：onReceive 回调触发");
    {
        VirtualCANBus bus;
        int cb_count = 0;

        // 注册回调：每收到一帧就计数
        bus.onReceive([&cb_count](const CANFrame& frame) {
            cb_count++;
        });

        bus.send(makeFrame(0x100, 1));
        bus.send(makeFrame(0x200, 2));
        bus.send(makeFrame(0x300, 3));

        bool pass = (cb_count == 3);
        std::cout << "  回调触发次数: " << cb_count << " (期望 3)" << std::endl;
        std::cout << "  [" << (pass ? "PASS" : "FAIL")
                  << "] 回调正确触发" << std::endl;
    }

    // ── 测试3：多线程收发 ────────────────────────────
    logger.info("测试 3：多线程 — 一个线程 send，一个线程 receive");
    {
        VirtualCANBus bus;
        const int TOTAL = 100;
        std::atomic<int> recv_count{0};
        std::atomic<bool> sender_done{false};

        // 发送线程：每 5ms 发一帧，共 100 帧
        std::thread sender([&bus, &sender_done, TOTAL]() {
            for (int i = 0; i < TOTAL; ++i) {
                bus.send(makeFrame(0x200, static_cast<uint8_t>(i)));
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            sender_done = true;
        });

        // 接收线程：循环 receive 直到发送完毕且队列清空
        std::thread receiver([&bus, &recv_count, &sender_done]() {
            CANFrame f;
            while (!sender_done || bus.pending() > 0) {
                if (bus.receive(f)) {
                    recv_count++;
                } else {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            }
        });

        sender.join();
        receiver.join();

        bool pass = (recv_count == TOTAL);
        std::cout << "  发送: " << TOTAL << " 帧，接收: "
                  << recv_count << " 帧" << std::endl;
        std::cout << "  [" << (pass ? "PASS" : "FAIL")
                  << "] 多线程收发无丢帧" << std::endl;
    }

    logger.info("Step 4.3 验证完成 — VirtualCANBus 收发正常");
    return 0;
}
