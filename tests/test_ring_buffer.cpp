#include <iostream>
#include <thread>
#include <vector>
#include "core/types.h"
#include "core/logger.h"
#include "core/ring_buffer.h"


int main() {
    std::cout << "" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "   ADAS-DAQ Simulator v0.1 Starting...  " << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "" << std::endl;

    auto& logger = Logger::getInstance();
    logger.info("系统初始化...");

    // 初始化环形缓冲区
    const size_t buf_capacity = 5;
    RingBuffer<int> buffer(buf_capacity);
    logger.info("创建容量为 " + std::to_string(buf_capacity) + " 的环形缓冲区");

    std::atomic<bool> running{true};     // 控制线程退出的标志位

    // 2. 生产者线程
    std::thread producer([&]() {
        int value = 0;
        while (running) {
            bool ok = buffer.push(value);

            if (ok) {
                logger.info("生产: " + std::to_string(value) + 
                           " | 缓冲区: " + std::to_string(buffer.size()));
            } else {
                logger.warn("丢弃: " + std::to_string(value) + " (缓冲区满)");
            }

            value++;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));  // 100Hz
        }
        logger.info("生产者线程退出");
    });

    // 收集消费到的数据，用于验证
    std::vector<int> consumed_data;

    // 3. 消费者线程
    std::thread consumer([&]() {
        int value;
        
        while (running || !buffer.empty()) {  // 注意这个条件，就算running为false，缓存区不为空，就不退出，确保排空缓冲区再退出。
            if (buffer.pop(value)) {
                consumed_data.push_back(value);  // 收集数据
                logger.info("消费: " + std::to_string(value) + 
                           " | 缓冲区: " + std::to_string(buffer.size()));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(15));  // 比生产者慢
        }
        logger.info("消费者线程退出，共消费: " + std::to_string(consumed_data.size()));
    });
    
    // 4. 让两个线程运行一段时间
    std::this_thread::sleep_for(std::chrono::seconds(1));
    
    // 5. 停止并等待
    running = false;
    producer.join();
    consumer.join();

    // 6. 数据完整性验证
    std::cout << "\n--- 数据完整性验证 ---" << std::endl;
    
    // 检查是否严格递增（无乱序、无重复）
    bool ordered = true;
    for (size_t i = 1; i < consumed_data.size(); ++i) {
        if (consumed_data[i] <= consumed_data[i - 1]) {
            ordered = false;
            logger.error("乱序! [" + std::to_string(i - 1) + "]=" + 
                        std::to_string(consumed_data[i - 1]) + " >= [" + 
                        std::to_string(i) + "]=" + std::to_string(consumed_data[i]));
            break;
        }
    }
    
    // 统计丢帧：consumed_data 中的最大值就是生产者生产的最后一个数
    // 生产了 0 ~ last_value，共 last_value+1 个，消费了 consumed_data.size() 个
    int total_produced = consumed_data.back() + 1;  // 最后消费到的值+1
    int total_consumed = consumed_data.size();
    int total_dropped = total_produced - total_consumed;
    double drop_rate = 100.0 * total_dropped / total_produced;
    
    std::cout << "顺序检查: " << (ordered ? "✅ 通过" : "❌ 失败") << std::endl;
    std::cout << "生产数量: " << total_produced << std::endl;
    std::cout << "消费数量: " << total_consumed << std::endl;
    std::cout << "丢弃数量: " << total_dropped << std::endl;
    std::cout << "丢帧率:   " << std::fixed << std::setprecision(1) << drop_rate << "%" << std::endl;

    logger.info("测试结束，缓冲区剩余: " + std::to_string(buffer.size()));
    
    return 0;
}