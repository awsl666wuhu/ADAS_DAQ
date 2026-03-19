#include <iostream>
#include <iomanip>
#include <thread>
#include <chrono>
#include <memory>
#include <cstring>
#include "core/types.h"
#include "core/logger.h"
#include "core/ring_buffer.h"
#include "sensors/camera_sensor.h"

int main() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "   ADAS-DAQ Step 3.4 摄像头传感器测试" << std::endl;
    std::cout << "========================================\n" << std::endl;

    auto& logger = Logger::getInstance();

    auto buffer = std::make_shared<RingBuffer<SensorFrame>>(100);

    CameraSensor sensor(buffer);
    logger.info(sensor.getName() + " 传感器启动，运行 2 秒...");
    sensor.start();

    std::this_thread::sleep_for(std::chrono::seconds(2));
    sensor.stop();

    // 解析数据
    std::cout << "\n--- 摄像头数据解析 ---" << std::endl;
    SensorFrame frame;
    int frame_count = 0;
    size_t total_bytes = 0;

    while (buffer->pop(frame)) {
        total_bytes += frame.data.size();

        // 解码元数据
        CameraFrameMeta meta;
        std::memcpy(&meta, frame.data.data(), sizeof(CameraFrameMeta));

        // 只详细打印前 3 帧
        if (frame_count < 3) {
            size_t pixel_count = meta.width * meta.height;
            uint8_t* pixels = frame.data.data() + sizeof(CameraFrameMeta);
            
            // 计算像素统计（模拟图像质量检查）
            uint8_t min_val = 255, max_val = 0;
            uint32_t sum = 0;
            for (size_t i = 0; i < pixel_count; ++i) {
                if (pixels[i] < min_val) min_val = pixels[i];
                if (pixels[i] > max_val) max_val = pixels[i];
                sum += pixels[i];
            }

            std::cout << "帧 #" << std::setw(3) << meta.frame_number
                      << " | " << meta.width << "x" << meta.height
                      << " | 曝光: " << std::fixed << std::setprecision(1) 
                      << meta.exposure_time << "ms"
                      << " | 像素范围: [" << (int)min_val << "," << (int)max_val << "]"
                      << " | 均值: " << sum / pixel_count
                      << " | 大小: " << frame.data.size() << " B" << std::endl;
        }
        frame_count++;
    }

    double total_kb = total_bytes / 1024.0;
    double bandwidth_kbps = total_kb / 2.0;  // 2 秒内的平均带宽

    std::cout << "\n--- 统计 ---" << std::endl;
    std::cout << "总帧数: " << frame_count << " (预期约 60 帧 @ 30Hz x 2s)" << std::endl;
    std::cout << "总数据量: " << std::fixed << std::setprecision(1) << total_kb << " KB" << std::endl;
    std::cout << "平均带宽: " << bandwidth_kbps << " KB/s" << std::endl;

    return 0;
}