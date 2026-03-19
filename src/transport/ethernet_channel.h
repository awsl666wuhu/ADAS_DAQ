#pragma once

#include "../core/types.h"
#include <vector>
#include <queue>
#include <map>
#include <mutex>
#include <cstdint>

// 以太网数据包：模拟 MTU 分片后的单个传输单元
// 类比真实以太网帧，每个包的 payload 不超过 MTU
struct EthernetPacket {
    uint32_t frame_id;          // 帧标识（区分不同帧的分片，类似 IP 报文的 Identification）
    uint16_t frag_index;        // 分片序号（从 0 开始，类似 IP Fragment Offset）
    uint16_t frag_total;        // 该帧的总分片数
    uint8_t  sensor_type;       // 传感器类型
    uint32_t sequence_number;   // 原始帧序列号
    std::vector<uint8_t> payload;  // 分片载荷数据
};

// 虚拟以太网通道：模拟高带宽传输中的 MTU 分片与重组
// 发送端将大帧拆成多个 MTU 大小的包，接收端收集所有分片后重组为完整帧
class EthernetChannel {
public:
    // mtu: 最大传输单元（字节），默认 1500（标准以太网 MTU）
    explicit EthernetChannel(size_t mtu = 1500);

    // 发送一帧（内部自动按 MTU 分片为多个 EthernetPacket 并入队）
    void sendFrame(const SensorFrame& frame);

    // 接收一个完整帧（从 packet 队列读取分片并重组）
    // 返回 true 表示成功重组出一个完整帧，false 表示分片不足
    bool receiveFrame(SensorFrame& frame);

    // 查询统计
    size_t getPacketsSent() const; // 获取发送的包数
    size_t getPacketsReceived() const; // 获取接收的包数
    size_t getFramesSent() const; // 获取发送的帧数
    size_t getMTU() const { return mtu_; } // 获取 MTU

private:
    size_t mtu_;
    std::queue<EthernetPacket> tx_queue_;   // 传输队列（模拟网线上的数据流）queue 是 FIFO（先入先出），模拟网线上数据包按顺序流动。
    mutable std::mutex mutex_;
    uint32_t next_frame_id_ = 0;           // 帧 ID 分配器（全局递增）
    size_t packets_sent_ = 0;
    size_t packets_received_ = 0;
    size_t frames_sent_ = 0;

    // 帧时间戳缓存（Timestamp 是 time_point 类型，不便放入网络包头）
    // Timestamp 是 std::chrono::time_point 类型，它本质上是一个高精度时间结构，无法直接序列化为字节流放入网络包头（真实网络也是这样，时间戳不通过 IP 头传递，而是通过 PTP/IEEE 1588 协议单独同步）。
    // 所以设计为：发送时把时间戳存到 map，重组完成后再取回还原。这是对真实系统的一个合理近似。
    std::map<uint32_t, Timestamp> timestamp_cache_;

    // 重组缓冲区：按 frame_id 分组收集分片
    struct ReassemblyEntry {
        uint16_t frag_total = 0; // 该帧的总分片数
        uint16_t received_count = 0; // 已收到分片的数量
        uint8_t sensor_type = 0; // 传感器类型
        uint32_t sequence_number = 0; // 原始帧序列号
        std::map<uint16_t, std::vector<uint8_t>> fragments;  // frag_index -> payload // 分片索引 -> 分片数据
    };
    std::map<uint32_t, ReassemblyEntry> reassembly_; // 重组缓冲区，按 frame_id 分组收集分片
};