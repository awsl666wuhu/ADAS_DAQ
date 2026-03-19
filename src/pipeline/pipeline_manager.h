#pragma once

#include "../core/types.h"
#include "../core/ring_buffer.h"
#include "../sensors/sensor_base.h"
#include "../sensors/ultrasonic_sensor.h"
#include "../sensors/radar_sensor.h"
#include "../sensors/camera_sensor.h"
#include "../data/data_recorder.h"
#include "../monitor/bandwidth_monitor.h"
#include "../transport/ethernet_channel.h"
#include <memory>
#include <vector>
#include <thread>
#include <atomic>
#include <string>

// 管道配置参数
struct PipelineConfig {
    size_t buffer_capacity = 500;           // RingBuffer 容量
    bool enable_camera = true;              // 是否启用摄像头
    bool enable_radar = true;               // 是否启用雷达
    bool enable_ultrasonic = true;          // 是否启用超声波
    bool enable_recording = false;          // 是否启用录制
    std::string record_filename;            // 录制文件名
    double monitor_window_seconds = 1.0;    // 带宽监控窗口（秒）
    bool enable_ethernet = true;            // Camera 是否走以太网通道
    size_t ethernet_mtu = 1500;             // 以太网 MTU（字节）
};

// 管道管理器：统一编排传感器、缓冲区、录制器、监控器的生命周期
class PipelineManager {
public:
    PipelineManager() = default;
    ~PipelineManager();

    // 禁止拷贝（持有线程和文件句柄等不可复制资源）
    PipelineManager(const PipelineManager&) = delete;
    PipelineManager& operator=(const PipelineManager&) = delete;

    // 根据配置初始化所有组件
    bool init(const PipelineConfig& config);

    // 启动所有传感器和消费者线程
    bool start();

    // 停止所有组件，输出最终统计
    void stop();

    // 获取实时带宽报告（可在运行中调用）
    std::string getMonitorReport();

    // 查询运行状态
    bool isRunning() const { return running_.load(); }

private:
    // 消费者线程的工作函数
    void consumeLoop();

    void ethernetSendLoop();   // 以太网发送线程：camera_buffer_ → sendFrame → tx_queue_
    void ethernetRecvLoop();   // 以太网接收线程：tx_queue_ → receiveFrame → buffer_

    PipelineConfig config_;
    std::shared_ptr<RingBuffer<SensorFrame>> buffer_;
    std::vector<std::unique_ptr<SensorBase>> sensors_; // 传感器容器，独占所有权，PipelineManager 是传感器的唯一拥有者，析构时自动 delete
    // SensorBase 基类指针：多态容器，三种传感器统一存放在同一个 vector 中
    // 通过虚函数调用：sensor->start() / sensor->stop() 会自动调用正确的子类实现
    // 为什么用 unique_ptr 而不是 shared_ptr？因为传感器对象不需要被多方共享，PipelineManager 独占管理即可，unique_ptr 开销更小（无引用计数）。
    DataRecorder recorder_;
    std::unique_ptr<BandwidthMonitor> monitor_;

    // 以太网通道相关
    std::unique_ptr<EthernetChannel> ethernet_channel_;
    std::shared_ptr<RingBuffer<SensorFrame>> camera_buffer_;  // Camera 专用缓冲区
    // 以太网发送线程和接收线程
    std::thread ethernet_send_thread_;
    std::thread ethernet_recv_thread_;

    std::thread consumer_thread_; // 消费者线程
    std::atomic<bool> running_{false};
    std::atomic<uint64_t> consumed_frames_{0};
};