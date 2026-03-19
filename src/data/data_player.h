#pragma once

#include "../core/types.h"
#include "data_format.h"
#include <fstream>
#include <string>
#include <functional>

// 回放回调函数类型：每读取一帧后调用，回调函数需要自己实现帧的处理逻辑，回调函数内部只能"读"这个帧
using FrameCallback = std::function<void(const SensorFrame&)>;

// 数据回放器：从 .adaq 二进制文件中逐帧读取 SensorFrame
class DataPlayer {
public:
    DataPlayer() = default;
    ~DataPlayer();

    // 禁止拷贝（持有文件流资源）
    DataPlayer(const DataPlayer&) = delete;
    DataPlayer& operator=(const DataPlayer&) = delete;

    // 打开 .adaq 文件，读取并验证 FileHeader
    bool open(const std::string& filename);

    // 逐帧读取，返回 false 表示已到文件末尾或读取出错
    bool readNextFrame(SensorFrame& frame);

    // 按原始时间间隔回放，支持倍速控制，返回播放的帧数
    uint64_t play(FrameCallback callback, double speed = 1.0);

    // 关闭文件
    void close();

    // 查询接口
    bool isOpen() const { return file_.is_open(); }
    uint64_t getTotalFrames() const { return header_.total_frames; }
    uint16_t getSensorCount() const { return header_.sensor_count; }
    uint64_t getFramesRead() const { return frames_read_; }

private:
    std::ifstream file_;           // 输入文件流（注意是 ifstream）
    FileHeader header_{};          // 缓存的文件头信息
    Timestamp base_timestamp_;     // 回放时的时间基准（open 时记录）
    uint64_t frames_read_ = 0;    // 已读取的帧数
};