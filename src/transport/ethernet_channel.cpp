#include "ethernet_channel.h"
#include "../core/logger.h"
#include <algorithm>

EthernetChannel::EthernetChannel(size_t mtu)
    : mtu_(mtu)
{}

void EthernetChannel::sendFrame(const SensorFrame& frame) {
    std::lock_guard<std::mutex> lock(mutex_);

    uint32_t frame_id = next_frame_id_++;

    // 缓存时间戳（time_point 无法序列化到包头，模拟中单独保存）
    timestamp_cache_[frame_id] = frame.timestamp; // 缓存时间戳

    const auto& data = frame.data;
    size_t total_size = data.size();

    // 计算分片数（向上取整）经典技巧，避免浮点运算：(total_size + mtu_ - 1) / mtu_
    // 比如数据 3200 字节，MTU 1500：(3200 + 1499) / 1500 = 3，刚好 3 片
    uint16_t frag_total = static_cast<uint16_t>((total_size + mtu_ - 1) / mtu_); 
    if (frag_total == 0) frag_total = 1;

    // 逐片切割数据并入队
    for (uint16_t i = 0; i < frag_total; ++i) {
        EthernetPacket pkt;
        pkt.frame_id = frame_id;
        pkt.frag_index = i;
        pkt.frag_total = frag_total;
        pkt.sensor_type = static_cast<uint8_t>(frame.sensor_type);
        pkt.sequence_number = frame.sequence_number;

        size_t offset = static_cast<size_t>(i) * mtu_;
        size_t length = std::min(mtu_, total_size - offset);
        pkt.payload.assign(data.begin() + offset, data.begin() + offset + length); // 从 data 中提取指定片的数据，赋值给 payload

        tx_queue_.push(std::move(pkt));
        packets_sent_++;
    }

    frames_sent_++;
}

bool EthernetChannel::receiveFrame(SensorFrame& frame) {
    std::lock_guard<std::mutex> lock(mutex_);

    // Step 1: 将队列中所有 packet 转移到重组缓冲区
    // 将队列中所有 packet 转移到重组缓冲区 reassembly_
    while (!tx_queue_.empty()) {
        EthernetPacket pkt = std::move(tx_queue_.front());
        tx_queue_.pop();
        packets_received_++;

        uint32_t fid = pkt.frame_id; // 帧 ID
        auto& entry = reassembly_[fid]; // 获取重组缓冲区中对应帧 ID 的条目

        // 首个分片初始化重组条目
        if (entry.frag_total == 0) {
            entry.frag_total = pkt.frag_total;
            entry.sensor_type = pkt.sensor_type;
            entry.sequence_number = pkt.sequence_number;
        }

        // 存入分片（去重：相同 frag_index 只存一次）
        if (entry.fragments.find(pkt.frag_index) == entry.fragments.end()) { // 如果分片索引不存在，则存入
            entry.fragments[pkt.frag_index] = std::move(pkt.payload); // 存入分片数据
            entry.received_count++; // 已收到分片的数量加1
        }
    }

    // Step 2: 检查哪个帧的分片已收齐
    // 遍历重组缓冲区，找到第一个已收齐所有分片的帧
    for (auto it = reassembly_.begin(); it != reassembly_.end(); ++it) {
        auto& entry = it->second; // 获取重组缓冲区中对应帧 ID 的 ReassemblyEntry
        if (entry.received_count == entry.frag_total) {
            // 按分片序号顺序拼接数据
            std::vector<uint8_t> reassembled;
            for (uint16_t i = 0; i < entry.frag_total; ++i) {
                auto& frag = entry.fragments[i];
                reassembled.insert(reassembled.end(), frag.begin(), frag.end()); // 将分片数据插入到 reassembled 中
            }

            // 还原 SensorFrame
            frame.sensor_type = static_cast<SensorType>(entry.sensor_type); // 还原传感器类型
            frame.sequence_number = entry.sequence_number; // 还原原始帧序列号
            frame.data = std::move(reassembled); // 还原分片数据

            // 还原时间戳
            auto ts_it = timestamp_cache_.find(it->first); // it->first 是帧 ID
            if (ts_it != timestamp_cache_.end()) { // 如果时间戳缓存中存在该帧 ID
                frame.timestamp = ts_it->second; // 还原时间戳
                timestamp_cache_.erase(ts_it); // 删除时间戳缓存中该帧 ID 的条目
            }

            reassembly_.erase(it); // 删除重组缓冲区中该帧 ID 的条目
            return true; // 返回 true，表示成功重组出一个完整帧
        }
    }

    return false; // 判断"分片不全"返回 false，持续累积分片，直到收到所有分片为止
}

size_t EthernetChannel::getPacketsSent() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return packets_sent_;
}

size_t EthernetChannel::getPacketsReceived() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return packets_received_;
}

size_t EthernetChannel::getFramesSent() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return frames_sent_;
}
