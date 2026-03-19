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
#include <vector>
#include <cstdio>

// 打印使用帮助
void printUsage(const char* program) {
    std::cout << "用法: " << program << " <command> [options]\n\n"
              << "命令:\n"
              << "  record   录制传感器数据到文件\n"
              << "  play     回放录制文件\n"
              << "  inspect  检查录制文件统计信息\n"
              << "  monitor  实时带宽监控\n"
              << "  test     端到端集成测试\n\n"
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
              << "  --duration <sec>   监控时长/秒 (默认: 5)\n\n"
              << "test 参数:\n"
              << "  --config <file>    配置文件路径 (默认: config/default.conf)\n"
              << "  --duration <sec>   录制时长/秒 (默认: 3)\n";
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

// ========== test 子命令 ==========
// 单条测试结果
struct TestResult {
    std::string name;    // 测试项编号+名称
    bool passed;         // 通过/失败
    std::string detail;  // 具体数值，方便诊断
};

//  传感器采集 → RingBuffer → 消费者线程 → 二进制录制 → 文件检查 → 逐帧回放
// 1. 录制传感器数据到文件
// 2. 检查文件的统计信息
// 3. 回放文件，验证帧数、数据完整性、时序单调性
// 4. 汇总报告
// 5. 清理临时测试文件
// 6. 返回测试结果
// 7. 如果测试失败，返回 1，否则返回 0
int cmdTest(const std::map<std::string, std::string>& args) {
    std::string config_file = "config/default.conf";
    auto it_config = args.find("config");
    if (it_config != args.end()) config_file = it_config->second;

    int duration = 3;
    auto it_dur = args.find("duration");
    if (it_dur != args.end()) {
        try { duration = std::stoi(it_dur->second); }
        catch (...) { Logger::getInstance().warn("duration 参数无效, 使用默认值 3"); }
    }

    std::string test_file = "_e2e_test.adaq";
    std::vector<TestResult> results;

    Logger::getInstance().info("========================================");
    Logger::getInstance().info("      End-to-End Integration Test");
    Logger::getInstance().info("========================================");
    Logger::getInstance().info("配置: " + config_file);
    Logger::getInstance().info("时长: " + std::to_string(duration) + "s");
    Logger::getInstance().info("文件: " + test_file);

    // ============================================================
    //  Phase A: 录制
    //  启动完整 pipeline，运行 duration 秒，产出 .adaq 文件
    // ============================================================
    Logger::getInstance().info("");
    Logger::getInstance().info("-------- Phase A: 录制 --------");

    PipelineConfig config = loadPipelineConfig(config_file);
    config.enable_recording = true;
    config.record_filename = test_file;

    PipelineManager pipeline;
    pipeline.init(config);
    pipeline.start();

    std::this_thread::sleep_for(std::chrono::seconds(duration));

    pipeline.stop();
    Logger::getInstance().info("录制完成");

    // ============================================================
    //  Phase B: 文件检查
    //  用 DataInspector 扫描 .adaq 文件，验证统计信息
    // ============================================================
    Logger::getInstance().info("");
    Logger::getInstance().info("-------- Phase B: 文件检查 --------");

    InspectReport report;
    bool inspect_ok = DataInspector::inspect(test_file, report);

    // B1: 文件是否可读可扫描
    results.push_back({"B1-文件可读", inspect_ok,
        inspect_ok ? "成功" : "无法读取"});

    if (inspect_ok) {
        // B2: 实际扫描到的帧数是否大于 0
        results.push_back({"B2-帧数非零", report.scanned_frames > 0,
            "扫描帧数=" + std::to_string(report.scanned_frames)});

        // B3: 文件头记录的 total_frames 是否与实际扫描帧数一致
        //     (验证 DataRecorder::close 的回填逻辑)
        bool header_ok = (report.total_frames == report.scanned_frames);
        results.push_back({"B3-头部一致", header_ok,
            "头部=" + std::to_string(report.total_frames) +
            " 扫描=" + std::to_string(report.scanned_frames)});

        // B4: 所有启用的传感器都有数据帧
        bool coverage_ok = true;
        std::string cov_detail;
        auto checkSensor = [&](bool enabled, SensorType type) {
            if (!enabled) return;
            auto it = report.sensor_stats.find(type);
            uint64_t count = (it != report.sensor_stats.end()) ? it->second.frame_count : 0;
            if (count == 0) coverage_ok = false;
            cov_detail += std::string(sensorTypeToString(type)) + ":" +
                          std::to_string(count) + " ";
        };
        checkSensor(config.enable_camera, SensorType::Camera);
        checkSensor(config.enable_radar, SensorType::Radar);
        checkSensor(config.enable_ultrasonic, SensorType::Ultrasonic);
        results.push_back({"B4-传感器覆盖", coverage_ok, cov_detail});

        // B5: 录制时长是否接近预期 (允许 ±30% 容差)
        bool dur_ok = (report.duration_seconds >= duration * 0.7 &&
                       report.duration_seconds <= duration * 1.3);
        std::string dur_str = std::to_string(report.duration_seconds);
        dur_str = dur_str.substr(0, dur_str.find('.') + 3);
        results.push_back({"B5-时长合理", dur_ok,
            "期望~" + std::to_string(duration) + "s 实际=" + dur_str + "s"});

        // B6: 各传感器平均帧率是否在设计值的合理范围内 (±50%)
        bool rate_ok = true;
        std::string rate_detail;
        for (const auto& [type, stats] : report.sensor_stats) {
            double expected_rate = 0;
            switch (type) {
                case SensorType::Camera:     expected_rate = 30.0; break;
                case SensorType::Radar:      expected_rate = 20.0; break;
                case SensorType::Ultrasonic: expected_rate = 40.0; break;
            }
            bool ok = (stats.avg_frame_rate >= expected_rate * 0.5 &&
                       stats.avg_frame_rate <= expected_rate * 1.5);
            if (!ok) rate_ok = false;
            std::string r_str = std::to_string(stats.avg_frame_rate);
            r_str = r_str.substr(0, r_str.find('.') + 2);
            rate_detail += std::string(sensorTypeToString(type)) + ":" + r_str + "Hz ";
        }
        results.push_back({"B6-帧率合理", rate_ok, rate_detail});

        Logger::getInstance().info(DataInspector::formatReport(report));
    }

    // ============================================================
    //  Phase C: 回放验证
    //  用 DataPlayer 逐帧读取，验证帧数、数据完整性、时序单调性
    // ============================================================
    Logger::getInstance().info("");
    Logger::getInstance().info("-------- Phase C: 回放验证 --------");

    DataPlayer player;
    bool open_ok = player.open(test_file);
    results.push_back({"C1-回放打开", open_ok,
        open_ok ? "成功" : "失败"});

    if (open_ok) {
        uint64_t play_count = 0;
        uint64_t empty_count = 0;

        // 按传感器类型分别跟踪时间戳，验证同类型帧的时间单调性
        std::map<SensorType, Timestamp> last_ts; // 记录该类型「上一帧」的时间戳
        std::map<SensorType, bool> mono_flag; // 初始为 true，一旦发现时序倒退就置 false
        std::map<SensorType, bool> ts_init; // 标记该类型是否已经见到过「第一帧」（用来处理冷启动）

        for (auto t : {SensorType::Camera, SensorType::Radar, SensorType::Ultrasonic}) {
            mono_flag[t] = true;
            ts_init[t] = false;
        }

        SensorFrame frame;
        while (player.readNextFrame(frame)) {
            play_count++; // 每读到一帧，计数器加一

            if (frame.data.empty()) {
                empty_count++; // 空帧计数
            }

            // 同类型传感器的时间戳应当单调非递减
            SensorType st = frame.sensor_type;
            if (!ts_init[st]) {
                ts_init[st] = true; // 标记该类型已经见到过「第一帧」
                last_ts[st] = frame.timestamp; // 记录「第一帧」时间戳
            } else {
                if (frame.timestamp < last_ts[st]) {
                    mono_flag[st] = false; // 发现时序倒退，置 false
                }
                last_ts[st] = frame.timestamp; // 更新「上一帧」时间戳
            }
        }

        player.close();

        // C2: 回放帧数 == 检查帧数
        bool cnt_ok = (play_count == report.scanned_frames);
        results.push_back({"C2-帧数匹配", cnt_ok,
            "回放=" + std::to_string(play_count) +
            " 检查=" + std::to_string(report.scanned_frames)});

        // C3: 每一帧都有有效载荷 (data 非空)
        bool data_ok = (empty_count == 0);
        results.push_back({"C3-数据完整", data_ok,
            "空帧=" + std::to_string(empty_count) +
            "/" + std::to_string(play_count)});

        // C4: 同类型传感器帧的时间戳单调递增
        bool all_mono = true;
        std::string mono_detail;
        for (auto t : {SensorType::Camera, SensorType::Radar, SensorType::Ultrasonic}) {
            if (ts_init[t]) {
                if (!mono_flag[t]) all_mono = false; // 只要某一个已初始化传感器的 mono_flag[t] 为 false，整体结果就置为失败。
                mono_detail += std::string(sensorTypeToString(t)) + ":" +
                               (mono_flag[t] ? "OK" : "FAIL") + " ";
            }
        }
        results.push_back({"C4-时序单调", all_mono, mono_detail});

        Logger::getInstance().info("回放完成, 共 " + std::to_string(play_count) + " 帧");
    }

    // ============================================================
    //  汇总报告
    // ============================================================
    Logger::getInstance().info("");
    Logger::getInstance().info("======== 测试结果汇总 ========");

    int pass_count = 0;
    int fail_count = 0;
    for (const auto& r : results) {
        if (r.passed) pass_count++; else fail_count++;
        std::string status = r.passed ? "[PASS]" : "[FAIL]";
        Logger::getInstance().info(status + " " + r.name + " -- " + r.detail);
    }

    Logger::getInstance().info("");
    Logger::getInstance().info("通过: " + std::to_string(pass_count) +
                              "  失败: " + std::to_string(fail_count));

    if (fail_count == 0) {
        Logger::getInstance().info("========== ALL TESTS PASSED ==========");
    } else {
        Logger::getInstance().error("========== SOME TESTS FAILED ==========");
    }

    // 清理临时测试文件
    std::remove(test_file.c_str());
    Logger::getInstance().info("临时文件已清理: " + test_file);

    return (fail_count == 0) ? 0 : 1;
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
    } else if (command == "test") {
        return cmdTest(args);
    } else {
        Logger::getInstance().error("未知命令: " + command);
        printUsage(argv[0]);
        return 1;
    }
}