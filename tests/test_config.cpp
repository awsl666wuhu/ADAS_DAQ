#include "core/config.h"
#include "core/logger.h"
#include "pipeline/pipeline_manager.h"
#include "data/data_inspector.h"
#include <thread>
#include <chrono>

// Step 8.2 测试：配置文件系统

int main() {
    Logger::getInstance().info("=== Step 8.2: 配置文件系统测试 ===");

    // ========== 测试 1：从默认配置文件加载 ==========
    Logger::getInstance().info("--- 测试 1: 加载 config/default.conf ---");
    {
        PipelineConfig config = loadPipelineConfig("config/default.conf");

        Logger::getInstance().info("buffer_capacity = " +
            std::to_string(config.buffer_capacity));
        Logger::getInstance().info("enable_camera = " +
            std::string(config.enable_camera ? "true" : "false"));
        Logger::getInstance().info("enable_radar = " +
            std::string(config.enable_radar ? "true" : "false"));
        Logger::getInstance().info("enable_ultrasonic = " +
            std::string(config.enable_ultrasonic ? "true" : "false"));
        Logger::getInstance().info("enable_recording = " +
            std::string(config.enable_recording ? "true" : "false"));
        Logger::getInstance().info("record_filename = " + config.record_filename);
        Logger::getInstance().info("monitor_window_seconds = " +
            std::to_string(config.monitor_window_seconds));

        PipelineManager pipeline;
        pipeline.init(config);
        pipeline.start();

        std::this_thread::sleep_for(std::chrono::seconds(2));
        pipeline.stop();
    }

    // ========== 测试 2：自定义配置（只开雷达 + 录制）==========
    Logger::getInstance().info("--- 测试 2: 加载 config/radar_only.conf ---");
    {
        PipelineConfig config = loadPipelineConfig("config/radar_only.conf");

        PipelineManager pipeline;
        pipeline.init(config);
        pipeline.start();

        std::this_thread::sleep_for(std::chrono::seconds(2));
        pipeline.stop();

        // 检查录制文件
        if (config.enable_recording && !config.record_filename.empty()) {
            InspectReport report;
            if (DataInspector::inspect(config.record_filename, report)) {
                Logger::getInstance().info("\n" +
                    DataInspector::formatReport(report));
            }
        }
    }

    // ========== 测试 3：配置文件不存在，降级为默认值 ==========
    Logger::getInstance().info("--- 测试 3: 加载不存在的文件 ---");
    {
        PipelineConfig config = loadPipelineConfig("config/nonexistent.conf");

        Logger::getInstance().info("降级后 buffer_capacity = " +
            std::to_string(config.buffer_capacity));
        Logger::getInstance().info("降级后 enable_camera = " +
            std::string(config.enable_camera ? "true" : "false"));
    }

    Logger::getInstance().info("=== Step 8.2 测试完成 ===");
    return 0;
}