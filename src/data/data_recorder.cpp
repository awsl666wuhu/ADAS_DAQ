#include "data_recorder.h"
#include "../core/logger.h"
#include <iostream>

DataRecorder::~DataRecorder() {
    if (isOpen()) {
        close();
    }
}

// 创建文件并写入初始 FileHeader
bool DataRecorder::open(const std::string& filename, uint16_t sensor_count) {
    std::lock_guard<std::mutex> lock(mutex_); // RAII: 构造加锁，析构自动解锁
    
    // 如果已经打开，先关闭
    if (file_.is_open()) {
        Logger::getInstance().warn("DataRecorder already open, closing previous file");
        file_.close();
    }
    
    // 以二进制模式打开文件（ios::binary | ios::out） 二进制模式：文件内容直接按字节存储，不进行任何格式转换。
    file_.open(filename, std::ios::binary | std::ios::out);
    if (!file_) {
        Logger::getInstance().error("Failed to open file: " + filename);
        return false;
    }
    
    // 重置状态
    frame_count_ = 0;
    first_frame_ = true;
    sensor_count_ = sensor_count;  // 保存传感器数量

    // 写入初始 FileHeader（start_timestamp_us 暂时写 0，第一帧到来时更新）
    FileHeader header = FileHeader::create(sensor_count, 0); // 创建 FileHeader 对象，start_timestamp_us 暂时写 0，第一帧到来时更新
    file_.write(reinterpret_cast<const char*>(&header), sizeof(FileHeader));

    if (!file_) {
        Logger::getInstance().error("Failed to write FileHeader");
        file_.close();
        return false;
    }

    Logger::getInstance().info("DataRecorder opened: " + filename);
    return true;
}

// 写入一帧数据
bool DataRecorder::writeFrame(const SensorFrame& frame) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!file_.is_open()) {
        Logger::getInstance().error("DataRecorder not open");
        return false;
    }
    
    // 如果是第一帧，记录起始时间并回填 FileHeader
    if (first_frame_) {
        start_timestamp_ = frame.timestamp;
        first_frame_ = false;
        
        // 回到文件开头，更新 start_timestamp_us
        file_.seekp(0);
        uint64_t start_us = std::chrono::duration_cast<std::chrono::microseconds>(
            start_timestamp_.time_since_epoch()
        ).count();
        
        FileHeader header = FileHeader::create(sensor_count_, start_us);
        // writeFrame() 第一帧时会覆盖 FileHeader。但 open() 中的写入不是没有意义，而是一种占位机制, 如果 open() 后没有写入任何帧就 close()，文件仍然是有效的 .adaq 文件
        file_.write(reinterpret_cast<const char*>(&header), sizeof(FileHeader));
        
        // 回到文件末尾继续写入
        file_.seekp(0, std::ios::end);
    }
    
    // 计算相对时间偏移（微秒）
    uint64_t timestamp_offset = timestampToUs(frame.timestamp, start_timestamp_); // 记录此处触发的一个bug：传感器的时间戳是带有漂移，当第一帧恰好带了较大正向漂移，而后续某帧恰好带了较大负向漂移，负数被隐式转换为巨大的正数
    
    // 构造 FrameHeader
    FrameHeader frame_header = FrameHeader::create(
        timestamp_offset,
        sensorTypeToU8(frame.sensor_type),
        frame.sequence_number,
        static_cast<uint32_t>(frame.data.size())
    );
    
    // 写入 FrameHeader
    file_.write(reinterpret_cast<const char*>(&frame_header), sizeof(FrameHeader));
    
    // 写入帧数据
    if (!frame.data.empty()) {
        file_.write(reinterpret_cast<const char*>(frame.data.data()), frame.data.size());
    }
    
    if (!file_) {
        Logger::getInstance().error("Failed to write frame");
        return false;
    }
    
    frame_count_++;
    return true;
}

// 关闭文件并写入总帧数
void DataRecorder::close() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!file_.is_open()) {
        return;
    }
    
    // 回到文件开头，更新 total_frames 字段
    file_.seekp(0);
    
    uint64_t start_us = 0; // 如果第一帧还没来，start_us 就是 0
    if (!first_frame_) { // 如果第一帧已经来了，就更新 start_us
        start_us = std::chrono::duration_cast<std::chrono::microseconds>(
            start_timestamp_.time_since_epoch()
        ).count();
    }
    
    FileHeader header = FileHeader::create(sensor_count_, start_us);
    header.total_frames = frame_count_;  // 回填总帧数

    file_.write(reinterpret_cast<const char*>(&header), sizeof(FileHeader));
    file_.close();

    Logger::getInstance().info("DataRecorder closed, total frames: " + std::to_string(frame_count_));
}
