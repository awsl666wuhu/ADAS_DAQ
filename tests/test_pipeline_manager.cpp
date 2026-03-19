#include "pipeline/pipeline_manager.h"
#include "data/data_inspector.h"
#include "core/logger.h"
#include <thread>
#include <chrono>

// Step 8.1 测试：PipelineManager 一键管理全系统

int main() {
    Logger::getInstance().info("=== Step 8.1: PipelineManager 测试 ===");

    // ========== 测试 1：纯监控模式（不录制）==========
    Logger::getInstance().info("--- 测试 1: 纯监控模式 ---");
    {
        PipelineManager pipeline;

        PipelineConfig config;
        config.buffer_capacity = 500;
        config.enable_recording = false;

        pipeline.init(config);
        pipeline.start();

        // 运行 3 秒，每秒打印一次报告
        for (int i = 1; i <= 3; ++i) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            Logger::getInstance().info("--- 第 " + std::to_string(i) + " 秒 ---");
            Logger::getInstance().info("\n" + pipeline.getMonitorReport());
        }

        pipeline.stop();
    }

    Logger::getInstance().info("");

    // ========== 测试 2：监控 + 录制模式 ==========
    Logger::getInstance().info("--- 测试 2: 监控 + 录制模式 ---");
    {
        PipelineManager pipeline;

        PipelineConfig config;
        config.buffer_capacity = 500;
        config.enable_recording = true;
        config.record_filename = "pipeline_test.adaq";

        pipeline.init(config);
        pipeline.start();

        // 运行 2 秒
        for (int i = 1; i <= 2; ++i) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            Logger::getInstance().info("--- 第 " + std::to_string(i) + " 秒 ---");
            Logger::getInstance().info("\n" + pipeline.getMonitorReport());
        }

        pipeline.stop();

        // 用 DataInspector 检查录制文件
        Logger::getInstance().info("--- 检查录制文件 ---");
        InspectReport report;
        if (DataInspector::inspect("pipeline_test.adaq", report)) {
            Logger::getInstance().info("\n" +
                DataInspector::formatReport(report));
        }
    }

    Logger::getInstance().info("=== Step 8.1 测试完成 ===");
    return 0;
}