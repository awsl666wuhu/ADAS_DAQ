#pragma once
#include "core/types.h"
#include "core/ring_buffer.h"
#include <string>
#include <thread>
#include <atomic>
#include <chrono>
#include <memory>   // std::shared_ptr

class SensorBase {
public:
    // 构造函数：由子类调用，传入传感器特有的参数
    SensorBase(std::string name, SensorType type, 
            std::chrono::milliseconds interval,
            std::shared_ptr<RingBuffer<SensorFrame>> buffer);

    // 纯虚函数：子类必须实现，返回一帧传感器数据
    virtual SensorFrame generateFrame() = 0;

    // 虚析构函数：基类必须有，否则通过基类指针 delete 子类会内存泄漏
    virtual ~SensorBase();

    void start();              // 启动传感器线程
    void stop();               // 停止传感器线程
    SensorType type() const;   // 返回传感器类型 常量成员函数的声明 保证 type() 和 getName() 不会破坏 SensorBase 对象的状态。
    std::string getName() const; // 返回传感器名称
    // 通常只有在**返回引用（Reference）**时，返回值前的 const 才至关重要。

private:
    std::string name_;                           // 传感器名称，如 "Camera_Front"
    SensorType type_;                            // 来自 types.h 的枚举
    std::chrono::milliseconds interval_;         // 帧间隔（控制频率）
    std::shared_ptr<RingBuffer<SensorFrame>> buffer_;  // 输出缓冲区，多个传感器和消费者共享同一个 RingBuffer。用 shared_ptr 就不用纠结"谁最后负责释放"
    // shared_ptr 内部有一个计数器，记录"有几个人在用这个对象"，最后一个持有者销毁时，对象自动释放。不需要手动 delete，不怕顺序问题。
    std::thread thread_;                         // 工作线程
    std::atomic<bool> running_{false};           // 线程控制标志
};