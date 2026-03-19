// src/transport/can_bus.h
#pragma once
#include "core/types.h"
#include <cstdint>
#include <string>
#include <queue>
#include <mutex>
#include <vector>
#include <functional>

// ── CANFrame ──────────────────────────────────────────
// 对应真实 CAN 2.0B 标准帧（扩展帧，29位ID）
struct CANFrame {
    uint32_t  id;           // CAN ID（0x000 ~ 0x1FFFFFFF）
    uint8_t   dlc;          // Data Length Code，数据长度（0~8 字节），告诉接收方"这帧里有几个字节是有效数据"。这帧用了几个字节，实际工程中 DLC 由信号定义决定——你的信号最高占到哪个字节，DLC 就设到哪
    uint8_t   data[8];      // 最多 8 字节有效载荷
    Timestamp timestamp;    // 帧到达时间戳
};

// ── CANSignal ─────────────────────────────────────────
// 描述帧中某一物理信号的位布局和量化参数
// 对应 DBC 文件中 SG_ 定义（汽车行业标准信号描述格式）
struct CANSignal {
    std::string name;         // 信号名称，如 "Radar_Range"
    uint8_t     start_bit;    // 信号起始位（从 bit0 算起）
    uint8_t     length;       // 信号位长度（1~32 bit） 因为单个物理量用 32 bit 已经能表示0-2^32-1的值了,对汽车传感器数据绰绰有余
    double      scale;        // 量化因子：physical = raw * scale + offset
    double      offset;       // 量化偏移
    bool        is_big_endian;// true=Motorola 字节序，false=Intel 字节序
};

// ── CAN 信号编解码函数 ───────────────────────────────
// 将物理值编码到 CAN 帧的 data[] 中（仅支持 Intel 字节序）
void encodeSignal(CANFrame& frame, const CANSignal& signal, double physical_value);

// 从 CAN 帧的 data[] 中解码出物理值（仅支持 Intel 字节序）
double decodeSignal(const CANFrame& frame, const CANSignal& signal);


// ── VirtualCANBus ────────────────────────────────────
// 模拟 CAN 总线通信通道：内部用 queue + mutex 实现线程安全收发
// 类比微信群：send = 发消息，receive = 查看消息，onReceive = 消息提醒
class VirtualCANBus {
    public:
        // 发送一帧到总线（线程安全）
        // 同时触发所有已注册的回调
        void send(const CANFrame& frame);
    
        // 从总线接收一帧（线程安全）
        // 返回 true 表示成功取出，false 表示队列为空
        bool receive(CANFrame& frame);
    
        // 注册接收回调，每次 send 时自动调用
        void onReceive(std::function<void(const CANFrame&)> callback);
    
        // 获取当前队列中待接收的帧数
        size_t pending() const;
    
    private:
        std::queue<CANFrame> queue_;                                    // 帧缓冲队列
        mutable std::mutex mutex_;                                      // 保护 queue_ 的互斥锁， pending() 是 const 方法，但加锁需要修改 mutex 的内部状态。mutable 允许在 const 方法中修改这个成员。
        std::vector<std::function<void(const CANFrame&)>> callbacks_;   // 回调列表
    };