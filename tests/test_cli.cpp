#include "core/config.h"
#include "core/logger.h"
#include "pipeline/pipeline_manager.h"
#include "data/data_player.h"
#include "data/data_inspector.h"
#include <iostream>
#include <map>
#include <string>
#include <thread>
#include <chrono>

// 打印使用帮助
void printUsage(const char* program) {
    std::cout << "用法: " << program << " <command> [options]\n\n"
              << "命令:\n"
              << "  record   录制传感器数据到文件\n"
              << "  play     回放录制文件\n"
              << "  inspect  检查录制文件统计信息\n"
              << "  monitor  实时带宽监控\n\n"
              << "record 参数:\n"
              << "  --config <file>    配置文件路径 (默认: config/default.conf)\n"
              << "  --output <file>    输出文件路径 (必须)\n"
              << "  --duration <sec>   录制时长/秒 (默认: 10)\n\n"
              << "play 参数:\n"
              << "  --input <file>     输入文件路径 (必须)\n"
              << "  --speed <factor>   回放速度 (默认: 1.0)\n\n"
              << "inspect 参数:\n"
              << "  --input <file>     输入文件路径 (必须)\n\n"
              << "monitor 参数:\n"
              << "  --config <file>    配置文件路径 (默认: config/default.conf)\n"
              << "  --duration <sec>   监控时长/秒 (默认: 5)\n";
}

// 解析 --key value 参数对
std::map<std::string, std::string> parseArgs(int argc, char* argv[], int start) {
    std::map<std::string, std::string> args;
    for (int i = start; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg.size() > 2 && arg.substr(0, 2) == "--" && i + 1 < argc) {
            args[arg.substr(2)] = argv[i + 1];
            ++i;
        }
    }
    return args; // ./adas_daq inspect --input test.adaq → args = {"input": "test.adaq"}
}

// ========== record 子命令 ==========
// 采集传感器数据并录制到文件
int cmdRecord(const std::map<std::string, std::string>& args) {
    // 解析参数
    auto it_output = args.find("output");
    if (it_output == args.end()) {
        Logger::getInstance().error("record 命令缺少 --output 参数"); // 必须参数，没有会报错
        return 1;
    }

    std::string config_file = "config/default.conf";
    auto it_config = args.find("config");
    if (it_config != args.end()) config_file = it_config->second; 

    int duration = 10; // 可选参数，找不到用默认值
    auto it_dur = args.find("duration");
    if (it_dur != args.end()) {
        try { duration = std::stoi(it_dur->second); }
        catch (...) { Logger::getInstance().warn("duration 参数无效, 使用默认值 10"); }
    }

    std::string output = it_output->second;

    Logger::getInstance().info("=== Record Mode ===");
    Logger::getInstance().info("配置文件: " + config_file);
    Logger::getInstance().info("输出文件: " + output);
    Logger::getInstance().info("录制时长: " + std::to_string(duration) + " 秒");
    // 命令行参数的优先级高于配置文件

    // 加载配置并强制覆盖录制参数
    PipelineConfig config = loadPipelineConfig(config_file);
    config.enable_recording = true; // 命令行强制覆盖配置文件
    config.record_filename = output; // 命令行强制覆盖配置文件

    PipelineManager pipeline;
    pipeline.init(config);
    pipeline.start();

    for (int i = 1; i <= duration; ++i) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        Logger::getInstance().info("录制中... " + std::to_string(i) +
            "/" + std::to_string(duration) + " 秒");
        Logger::getInstance().info("\n" + pipeline.getMonitorReport());
    }

    pipeline.stop();
    Logger::getInstance().info("=== 录制完成 ===");
    return 0;
}

// ========== play 子命令 ==========
// 按时间间隔回放录制文件
int cmdPlay(const std::map<std::string, std::string>& args) {
    auto it_input = args.find("input");
    if (it_input == args.end()) {
        Logger::getInstance().error("play 命令缺少 --input 参数");
        return 1;
    }

    double speed = 1.0;
    auto it_speed = args.find("speed");
    if (it_speed != args.end()) {
        try { speed = std::stod(it_speed->second); }
        catch (...) { Logger::getInstance().warn("speed 参数无效, 使用默认值 1.0"); }
    }

    std::string input = it_input->second;

    Logger::getInstance().info("=== Play Mode ===");
    Logger::getInstance().info("输入文件: " + input);
    Logger::getInstance().info("回放速度: " + std::to_string(speed) + "x");

    DataPlayer player;
    if (!player.open(input)) {
        Logger::getInstance().error("无法打开文件: " + input);
        return 1;
    }

    Logger::getInstance().info("文件帧数: " + std::to_string(player.getTotalFrames()) +
        ", 传感器数: " + std::to_string(player.getSensorCount()));

    uint64_t count = 0;
    // player.play() 接收了一个 lambda，player.play(回调函数, speed);
    uint64_t played = player.play([&count](const SensorFrame& frame) {
        count++;
        Logger::getInstance().info(
            "[" + std::string(sensorTypeToString(frame.sensor_type)) +
            "] seq=" + std::to_string(frame.sequence_number) +
            " size=" + std::to_string(frame.data.size()) + " bytes");
    }, speed);

    player.close();
    Logger::getInstance().info("=== 回放完成, 共 " + std::to_string(played) + " 帧 ===");
    return 0;
}

// ========== inspect 子命令 ==========
// 查看录制文件的统计信息
int cmdInspect(const std::map<std::string, std::string>& args) {
    auto it_input = args.find("input");
    if (it_input == args.end()) {
        Logger::getInstance().error("inspect 命令缺少 --input 参数");
        return 1;
    }

    std::string input = it_input->second;

    Logger::getInstance().info("=== Inspect Mode ===");
    Logger::getInstance().info("检查文件: " + input);

    InspectReport report;
    if (!DataInspector::inspect(input, report)) {
        Logger::getInstance().error("无法检查文件: " + input);
        return 1;
    }

    std::cout << DataInspector::formatReport(report) << std::endl;

    Logger::getInstance().info("=== 检查完成 ===");
    return 0;
}

// ========== monitor 子命令 ==========
// 实时监控带宽和丢帧
int cmdMonitor(const std::map<std::string, std::string>& args) {
    std::string config_file = "config/default.conf";
    auto it_config = args.find("config");
    if (it_config != args.end()) config_file = it_config->second;

    int duration = 5;
    auto it_dur = args.find("duration");
    if (it_dur != args.end()) {
        try { duration = std::stoi(it_dur->second); }
        catch (...) { Logger::getInstance().warn("duration 参数无效, 使用默认值 5"); }
    }

    Logger::getInstance().info("=== Monitor Mode ===");
    Logger::getInstance().info("配置文件: " + config_file);
    Logger::getInstance().info("监控时长: " + std::to_string(duration) + " 秒");

    PipelineConfig config = loadPipelineConfig(config_file);
    config.enable_recording = false; // 监控模式下不录制数据

    PipelineManager pipeline;
    pipeline.init(config);
    pipeline.start();

    for (int i = 1; i <= duration; ++i) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        Logger::getInstance().info("--- 第 " + std::to_string(i) +
            "/" + std::to_string(duration) + " 秒 ---");
        Logger::getInstance().info("\n" + pipeline.getMonitorReport());
    }

    pipeline.stop();
    Logger::getInstance().info("=== 监控完成 ===");
    return 0;
}

// ========== main 入口 ==========
int main(int argc, char* argv[]) {
    // argc : argument count，参数数量
    // argv : argument vector，参数内容
    // ./adas_daq inspect --input test.adaq → argc = 4, argv = ["./adas_daq", "inspect", "--input", "test.adaq"]
    // 程序名本身（argv[0]）也算一个，所以 argc 永远至少是 1
    if (argc < 2) {
        printUsage(argv[0]);
        return 1;
    }
    // 一行一次只能执行一次子命令
    // 子命令在command
    // args是参数map

    std::string command = argv[1];
    auto args = parseArgs(argc, argv, 2);

    if (command == "record") {
        return cmdRecord(args);
    } else if (command == "play") {
        return cmdPlay(args);
    } else if (command == "inspect") {
        return cmdInspect(args);
    } else if (command == "monitor") {
        return cmdMonitor(args);
    } else {
        Logger::getInstance().error("未知命令: " + command);
        printUsage(argv[0]);
        return 1;
    }
}