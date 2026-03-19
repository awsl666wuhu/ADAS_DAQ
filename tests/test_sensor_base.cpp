#include <iostream>
#include <iomanip>
#include <thread>
#include <atomic>
#include <chrono>
#include <memory>
#include "core/types.h"
#include "core/logger.h"
#include "core/ring_buffer.h"
#include "sensors/sensor_base.h"

// 测试用的假传感器，直接定义在 main.cpp 里（不需要单独文件）
class DummySensor : public SensorBase {
public:
    // 调用基类构造函数，传入名称、类型、频率、缓冲区
    DummySensor(std::shared_ptr<RingBuffer<SensorFrame>> buffer)
        : SensorBase("Dummy", SensorType::Ultrasonic, 
                     std::chrono::milliseconds(50),   // 20Hz
                     buffer) {}

protected:
    // 实现纯虚函数：生成一帧假数据
    SensorFrame generateFrame() override {
        SensorFrame frame;
        frame.sensor_type = SensorType::Ultrasonic;
        frame.timestamp = std::chrono::steady_clock::now();
        frame.sequence_number = seq_++;
        frame.data = {0x01, 0x02, 0x03, 0x04};  // 4 字节假数据
        return frame;
    }

private:
    uint32_t seq_ = 0;
};

int main() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "   ADAS-DAQ Step 3.1 传感器基类测试" << std::endl;
    std::cout << "========================================\n" << std::endl;

    auto& logger = Logger::getInstance();

    // 1. 创建共享缓冲区
    auto buffer = std::make_shared<RingBuffer<SensorFrame>>(20); 
    // **std::make_shared<T>(args...)**：创建 shared_ptr 的推荐方式，一次内存分配同时创建对象和引用计数块，比 shared_ptr<T>(new T(args...)) 更高效。

    // 2. 创建传感器并启动
    DummySensor sensor(buffer);
    logger.info("传感器名称: " + sensor.getName());
    sensor.start();

    // 3. 运行 1 秒
    std::this_thread::sleep_for(std::chrono::seconds(1));

    // 4. 停止传感器
    sensor.stop();

    // 5. 读出缓冲区中的数据
    std::cout << "\n--- 缓冲区数据 ---" << std::endl;
    SensorFrame frame;
    int count = 0;
    while (buffer->pop(frame)) {
        std::cout << "帧 #" << frame.sequence_number 
                  << " | 数据大小: " << frame.data.size() << " bytes" << std::endl;
        count++;
    }

    logger.info("共收到 " + std::to_string(count) + " 帧 (预期约 20 帧 @ 20Hz x 1s)");
    return 0;
}