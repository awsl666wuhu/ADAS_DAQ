#include "sensor_base.h"
#include "../core/logger.h"

// 构造函数：使用 std::move 避免拷贝字符串，std::string 和 shared_ptr 内部有堆内存指针，move 可以避免昂贵的内存分配和复制。
SensorBase::SensorBase(std::string name, SensorType type,
                       std::chrono::milliseconds interval,
                       std::shared_ptr<RingBuffer<SensorFrame>> buffer)
    : name_(std::move(name))
    , type_(type)
    , interval_(interval) // move 对基本类型没有优化效果，因为它们没有"内脏"可偷。内部管理堆内存的类型，move 才有意义。
    , buffer_(std::move(buffer))    // shared_ptr 也用 move，转移所有权而非增加引用计数，计数不变
{}

void SensorBase::start() {
    if (running_) return;   // 防止重复启动
    running_ = true;
    
    // 启动工作线程
    // lambda 捕获 this 指针，就能访问所有成员变量和方法
    thread_ = std::thread([this]() {
        Logger::getInstance().info(name_ + " 传感器启动");
        
        while (running_) {
            // ① 调用子类实现的 generateFrame()
            SensorFrame frame = generateFrame();
            
            // ② push 到共享缓冲区
            if (!buffer_->push(frame)) {
                Logger::getInstance().warn(name_ + " 缓冲区满，丢弃帧 #" + 
                                          std::to_string(frame.sequence_number));
            }
            
            // ③ 按频率休眠
            std::this_thread::sleep_for(interval_);
        }
        
        Logger::getInstance().info(name_ + " 传感器停止");
    });
}

void SensorBase::stop() {
    if (!running_) return;  // 没在运行就不需要停止
    running_ = false;
    
    // joinable() 检查线程是否可以 join
    // 一个线程只能 join 一次，join 后 joinable() 返回 false
    if (thread_.joinable()) {
        thread_.join(); // std::thread 析构时如果线程还在运行，程序会 std::terminate 崩溃
    }
}

SensorBase::~SensorBase() {
    stop();  // 确保析构时线程已停止
}

SensorType SensorBase::type() const { // 调用这个函数绝对不会修改该对象的任何成员变量（除非某个变量被 mutable 关键字修饰）
    return type_;
}

std::string SensorBase::getName() const {
    return name_;
}