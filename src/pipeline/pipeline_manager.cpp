#include "pipeline_manager.h"
#include "../core/logger.h"
#include <chrono>

PipelineManager::~PipelineManager() {
    stop(); // 即使调用方忘了手动 stop，对象销毁时也会自动清理
    //  PipelineManager 持有一个正在运行的 consumer_thread_，如果不 join 就让对象销毁，程序会直接 std::terminate 崩溃。这是 C++ 线程管理的一个经典陷阱。
}

// 创建所有组件
bool PipelineManager::init(const PipelineConfig& config) {
    config_ = config;

    // 创建共享缓冲区
    buffer_ = std::make_shared<RingBuffer<SensorFrame>>(config.buffer_capacity);
    // make_shared 的好处是什么？它把控制块和对象内存分配合并为一次 new 调用，相比先 new T() 再包进 shared_ptr，减少了一次内存分配，对性能有轻微优势。

    // 重置监控器（用赋值替换旧的实例）
    monitor_ = std::make_unique<BandwidthMonitor>(config.monitor_window_seconds);

    // 按配置创建传感器
    sensors_.clear(); // init() 可能被多次调用（比如切换配置），需要清掉上一次的传感器
    // unique_ptr 在被从 vector 移除时会自动 delete 指向的对象，这就是智能指针的便利之处。
    if (config.enable_ultrasonic) {
        sensors_.push_back(std::make_unique<UltrasonicSensor>(buffer_));
    }
    if (config.enable_radar) {
        sensors_.push_back(std::make_unique<RadarSensor>(buffer_));
    }
    if (config.enable_camera) {
        if (config.enable_ethernet) {
            // Camera 走以太网通道：推入专用缓冲区，由桥接线程分片/重组后转发到主缓冲区
            camera_buffer_ = std::make_shared<RingBuffer<SensorFrame>>(config.buffer_capacity);
            // 创建以太网通道，MTU 默认 1500（标准以太网 MTU）
            ethernet_channel_ = std::make_unique<EthernetChannel>(config.ethernet_mtu);
            // 创建 CameraSensor，推入专用缓冲区
            sensors_.push_back(std::make_unique<CameraSensor>(camera_buffer_));
            Logger::getInstance().info("Camera 以太网通道已启用, MTU=" +
                std::to_string(config.ethernet_mtu));
        } else {
            // Camera 不走以太网通道：直接推入主缓冲区
            sensors_.push_back(std::make_unique<CameraSensor>(buffer_));
        }
    }

    Logger::getInstance().info("Pipeline 初始化完成: " +
        std::to_string(sensors_.size()) + " 个传感器, buffer 容量 " +
        std::to_string(config.buffer_capacity));

    return true;
}

bool PipelineManager::start() {
    if (running_.load()) {
        Logger::getInstance().warn("Pipeline 已在运行中");
        return false;
    }

    // 如果启用了录制，打开文件
    if (config_.enable_recording && !config_.record_filename.empty()) {
        uint16_t sensor_count = static_cast<uint16_t>(sensors_.size());
        if (!recorder_.open(config_.record_filename, sensor_count)) {
            Logger::getInstance().error("无法打开录制文件: " + config_.record_filename);
            return false;
        }
        Logger::getInstance().info("录制已启用: " + config_.record_filename);
    }

    // 先启动消费者线程，再启动传感器，避免帧堆积无人消费
    running_.store(true);
    consumed_frames_.store(0);
    // 这里用了成员函数指针 + this，是 C++ 中启动线程执行成员函数的标准写法。
    // &PipelineManager::consumeLoop 是函数指针，this 是调用该函数的对象。
    consumer_thread_ = std::thread(&PipelineManager::consumeLoop, this);

    // 如果启用了以太网通道，启动以太网发送和接收线程
    if (ethernet_channel_) {
        ethernet_send_thread_ = std::thread(&PipelineManager::ethernetSendLoop, this); // 成员函数传入多线程，需要用 this 指针
        ethernet_recv_thread_ = std::thread(&PipelineManager::ethernetRecvLoop, this);
    }
  
    // 启动所有传感器
    for (auto& sensor : sensors_) {
        sensor->start();
    }

    Logger::getInstance().info("Pipeline 已启动");
    return true;
}

// 安全关闭
void PipelineManager::stop() {
    if (!running_.load()) {
        return;
    }

    // 先停传感器（停止生产）
    for (auto& sensor : sensors_) {
        sensor->stop();
    }
    // 再停消费者（停止消费）
    running_.store(false);

    // 先等发送线程结束（它会把 camera_buffer_ 中残留帧全部 send 出去）
    if (ethernet_send_thread_.joinable()) {
        ethernet_send_thread_.join();
    }
    // 再等接收线程结束（此时 tx_queue_ 中的包已全部由发送线程放入，可安全重组）
    if (ethernet_recv_thread_.joinable()) {
        ethernet_recv_thread_.join();
    }

    // joinable() 检查很关键——如果 start() 从未被调用，consumer_thread_ 就没有关联线程，调用 join() 会崩溃。
    // 再等消费者线程结束（它会消费 main buffer 中所有残留帧）
    if (consumer_thread_.joinable()) {
        consumer_thread_.join();
    }

    // 关闭录制文件
    if (recorder_.isOpen()) {
        recorder_.close();
        Logger::getInstance().info("录制文件已关闭, 共 " +
            std::to_string(recorder_.getFrameCount()) + " 帧");
    }

    // 输出最终报告
    Logger::getInstance().info("总消费帧数: " +
        std::to_string(consumed_frames_.load()));
    Logger::getInstance().info("\n" + monitor_->getReport());

    // 输出以太网通道统计
    if (ethernet_channel_) {
        Logger::getInstance().info(
            "EthernetChannel 统计: MTU=" + std::to_string(ethernet_channel_->getMTU()) +
            ", 帧=" + std::to_string(ethernet_channel_->getFramesSent()) +
            ", 发包=" + std::to_string(ethernet_channel_->getPacketsSent()) +
            ", 收包=" + std::to_string(ethernet_channel_->getPacketsReceived()));
    }

    Logger::getInstance().info("Pipeline 已停止");
}

// 方法转发，封装——外部不应该知道 PipelineManager 内部用了 BandwidthMonitor，只需要知道"能拿到报告"就够了。
std::string PipelineManager::getMonitorReport() {
    return monitor_->getReport();
}

// 消费者线程的主循环
void PipelineManager::consumeLoop() {
    SensorFrame frame;
    while (running_.load()) {
        if (buffer_->pop(frame)) {
            // 带宽监控 + 丢帧检测
            monitor_->recordFrame(frame.sensor_type,
                                 frame.sequence_number,
                                 frame.data.size());
            // 数据录制（如果启用）
            if (recorder_.isOpen()) {
                recorder_.writeFrame(frame);
            }

            consumed_frames_.fetch_add(1);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            // 当 buffer 为空时，sleep_for(1ms) 避免空转消耗 CPU。
            // 1ms 是一个经验值——比传感器最小帧间隔（25ms for Ultrasonic）短很多，不会错过帧；同时又远比不 sleep 的忙等待省 CPU。
            // 在真实 ADAS 系统中，更优雅的做法是用条件变量（std::condition_variable）——生产者 push 后 notify，消费者 wait 直到有数据。
            // 但条件变量会增加 RingBuffer 的复杂度。
        }
    }

    // 退出前清空残留帧
    while (buffer_->pop(frame)) {
        monitor_->recordFrame(frame.sensor_type,
                             frame.sequence_number,
                             frame.data.size());
        if (recorder_.isOpen()) {
            recorder_.writeFrame(frame);
        }
        consumed_frames_.fetch_add(1);
    }
}

// void PipelineManager::ethernetBridgeLoop() {
//     SensorFrame raw_frame; // 原始帧
//     SensorFrame reassembled; // 重组后的完整帧

//     while (running_.load()) {
//         if (camera_buffer_->pop(raw_frame)) { // 从 Camera 专用缓冲区取帧
//             // 分片发送
//             ethernet_channel_->sendFrame(raw_frame); // 发送分片

//             // 接收重组后的完整帧，转发到主缓冲区
//             // 其实发送接收应该用两个线程，这里只是验证了分片重组算法的正确性
//             while (ethernet_channel_->receiveFrame(reassembled)) {
//                 buffer_->push(reassembled); // 所有传感器的数据最终都要汇聚到 buffer_，才能被统一录制和监控
//                 // 经典的扇入（Fan-in）模式：多路数据源 → 单一消费入口
//                 // buffer_ 是统一出口，所有数据在这里汇合交给消费者。两者不是同等级，而是串联的两个阶段。
//             }
//         } else {
//             std::this_thread::sleep_for(std::chrono::milliseconds(1));
//         }
//     }

//     // 退出前清空 Camera 专用缓冲区中的残留帧
//     while (camera_buffer_->pop(raw_frame)) {
//         ethernet_channel_->sendFrame(raw_frame);
//         while (ethernet_channel_->receiveFrame(reassembled)) {
//             buffer_->push(reassembled);
//         }
//     }
// }

// 以太网发送线程：从 camera_buffer_ 取帧，分片后放入 tx_queue_
// 这个线程只管"生产包"，不管重组，模拟网卡发送端
void PipelineManager::ethernetSendLoop() {
    SensorFrame raw_frame;

    while (running_.load()) {
        if (camera_buffer_->pop(raw_frame)) {
            ethernet_channel_->sendFrame(raw_frame);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    // 退出前清空 camera_buffer_ 中残留帧，确保所有帧都进入 tx_queue_
    while (camera_buffer_->pop(raw_frame)) {
        ethernet_channel_->sendFrame(raw_frame);
    }
}

// 以太网接收线程：从 tx_queue_ 取包，重组后推入主缓冲区
// 这个线程只管"消费包"，模拟网卡接收端
void PipelineManager::ethernetRecvLoop() {
    SensorFrame reassembled;

    while (running_.load()) {
        if (ethernet_channel_->receiveFrame(reassembled)) {
            buffer_->push(reassembled); // 所有传感器的数据最终都要汇聚到 buffer_，才能被统一录制和监控
            // 经典的扇入（Fan-in）模式：多路数据源 → 单一消费入口
            // buffer_ 是统一出口，所有数据在这里汇合交给消费者。两者不是同等级，而是串联的两个阶段。
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    // join 顺序保证：先等 sendLoop 结束（tx_queue_ 中所有包都已发送），再等 recvLoop 结束（tx_queue_ 中所有包都已重组）
    // 退出前清空 tx_queue_ 中所有剩余分片（此时 sendLoop 已结束，不会再有新包进来）
    while (ethernet_channel_->receiveFrame(reassembled)) {
        buffer_->push(reassembled);
    }
}