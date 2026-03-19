#include "data_player.h"
#include "../core/logger.h"
#include <thread>
#include <chrono>

DataPlayer::~DataPlayer() {
    if (isOpen()) {
        close();
    }
}

bool DataPlayer::open(const std::string& filename) {
    if (file_.is_open()) {
        Logger::getInstance().warn("DataPlayer already open, closing previous file");
        close();
    }

    file_.open(filename, std::ios::binary | std::ios::in);
    if (!file_) {
        Logger::getInstance().error("Failed to open file: " + filename);
        return false;
    }

    // 读取 FileHeader
    file_.read(reinterpret_cast<char*>(&header_), sizeof(FileHeader));
    if (!file_) {
        Logger::getInstance().error("Failed to read FileHeader");
        file_.close();
        return false;
    }

    // 验证 magic number
    if (!header_.isValid()) {
        Logger::getInstance().error("Invalid ADAQ file: magic number mismatch");
        file_.close();
        return false;
    }

    // 记录回放基准时间
    base_timestamp_ = std::chrono::steady_clock::now();
    frames_read_ = 0;

    Logger::getInstance().info("DataPlayer opened: " + filename +
        ", version=" + std::to_string(header_.version) +
        ", sensors=" + std::to_string(header_.sensor_count) +
        ", total_frames=" + std::to_string(header_.total_frames));

    return true;
}

bool DataPlayer::readNextFrame(SensorFrame& frame) {
    if (!file_.is_open()) {
        return false;
    }

    // 读取 FrameHeader
    FrameHeader frame_header{};
    file_.read(reinterpret_cast<char*>(&frame_header), sizeof(FrameHeader));
    if (!file_) {
        // 读不满说明到达文件末尾（EOF）或出错
        return false;
    }

    // 读取帧数据
    std::vector<uint8_t> data(frame_header.data_size);
    if (frame_header.data_size > 0) {
        file_.read(reinterpret_cast<char*>(data.data()), frame_header.data_size); // 每次调用 file_.read() 后，这个指针会自动前_读取的字节数。
        if (!file_) {
            Logger::getInstance().error("Failed to read frame data, expected " +
                std::to_string(frame_header.data_size) + " bytes");
            return false;
        }
    }

    // 还原 SensorFrame
    frame.timestamp = usToTimestamp(frame_header.timestamp_us, base_timestamp_);
    frame.sensor_type = u8ToSensorType(frame_header.sensor_type);
    frame.sequence_number = frame_header.sequence_number;
    frame.data = std::move(data); // 移动语义，避免复制

    frames_read_++;
    return true;
}

uint64_t DataPlayer::play(FrameCallback callback, double speed) {
    if (!isOpen()) {
        Logger::getInstance().error("DataPlayer not open, cannot play");
        return 0;
    }
    if (speed <= 0.0) {
        Logger::getInstance().error("Invalid playback speed: " + std::to_string(speed));
        return 0;
    }

    SensorFrame frame;
    uint64_t played = 0;
    bool first_frame = true;
    Timestamp prev_timestamp;

    while (readNextFrame(frame)) {
        // 第一帧立即送出，不等待
        if (!first_frame) {
            // 计算与上一帧的时间差
            auto delta = frame.timestamp - prev_timestamp;
            // 按倍速调整等待时间
            auto delta_us = std::chrono::duration_cast<std::chrono::microseconds>(delta);
            auto sleep_us = std::chrono::microseconds(
                static_cast<int64_t>(delta_us.count() / speed)
            );
            std::this_thread::sleep_for(sleep_us);
        }

        // 调用回调，将帧交给使用者处理
        callback(frame);

        prev_timestamp = frame.timestamp;
        first_frame = false;
        played++;
    }

    return played;
}

void DataPlayer::close() {
    if (!file_.is_open()) return;

    Logger::getInstance().info("DataPlayer closed, frames read: " + std::to_string(frames_read_));

    file_.close();
    frames_read_ = 0;
    header_ = FileHeader{};
}