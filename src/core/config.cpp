#include "config.h"
#include "logger.h"
#include <fstream>
#include <sstream>
#include <algorithm>

// 去除字符串首尾空白
// static（文件作用域） trim 是内部实现细节，不需要暴露给外部，static 限制了它的可见范围仅限于 config.cpp 文件内。
static std::string trim(const std::string& str) {
    size_t start = str.find_first_not_of(" \t\r\n"); // 找到第一个不是空白字符的位置
    if (start == std::string::npos) return "";
    size_t end = str.find_last_not_of(" \t\r\n"); // find_last_not_of 找到最后一个。两者之间的子串就是去掉首尾空白后的结果。
    return str.substr(start, end - start + 1);
}

// 逐行读取
// trim 后跳过空行和 # 注释
// 找 = 号，左边是 key，右边是 value，都 trim
// 存入 map<string, string>
bool ConfigParser::loadFromFile(const std::string& filename,
                                std::map<std::string, std::string>& out) {
    std::ifstream file(filename);
    if (!file.is_open()) {
        Logger::getInstance().error("无法打开配置文件: " + filename);
        return false;
    }

    std::string line;
    int line_num = 0;
    while (std::getline(file, line)) {
        line_num++;
        line = trim(line);

        // 跳过空行和注释
        if (line.empty() || line[0] == '#') {
            continue;
        }

        // 查找 '=' 分隔符
        size_t pos = line.find('=');
        if (pos == std::string::npos) {
            Logger::getInstance().warn("配置文件第 " + std::to_string(line_num) +
                " 行格式错误, 缺少 '=': " + line);
            continue;
        }

        std::string key = trim(line.substr(0, pos));
        std::string value = trim(line.substr(pos + 1));

        if (key.empty()) {
            Logger::getInstance().warn("配置文件第 " + std::to_string(line_num) +
                " 行 key 为空");
            continue;
        }

        out[key] = value;
    }

    Logger::getInstance().info("配置文件加载成功: " + filename +
        " (" + std::to_string(out.size()) + " 项)");
    return true;
}

std::string ConfigParser::getString(const std::map<std::string, std::string>& config,
                                     const std::string& key,
                                     const std::string& default_value) {
    auto it = config.find(key);
    if (it != config.end()) {
        return it->second;
    }
    // 没找到，直接返回默认值
    Logger::getInstance().warn("配置项 '" + key + "' 不存在, 使用默认值 " +
        default_value);
    return default_value;
}

int ConfigParser::getInt(const std::map<std::string, std::string>& config,
                          const std::string& key,
                          int default_value) {
    auto it = config.find(key);
    if (it != config.end()) {
        try {
            return std::stoi(it->second);
        } catch (...) { // catch(...) 是 C++ 中捕获所有异常的语法
            Logger::getInstance().warn("配置项 '" + key +
                "' 值无法转为整数: " + it->second + ", 使用默认值 " +
                std::to_string(default_value)); // 转换失败，用默认值兜底
        }
    }
    // 没找到，直接返回默认值
    Logger::getInstance().warn("配置项 '" + key + "' 不存在, 使用默认值 " +
        std::to_string(default_value));
    return default_value; 
}

double ConfigParser::getDouble(const std::map<std::string, std::string>& config,
                                const std::string& key,
                                double default_value) {
    auto it = config.find(key);
    if (it != config.end()) {
        try {
            return std::stod(it->second);
        } catch (...) {
            Logger::getInstance().warn("配置项 '" + key +
                "' 值无法转为浮点数: " + it->second + ", 使用默认值 " +
                std::to_string(default_value));
        }
    }
    // 没找到，直接返回默认值
    Logger::getInstance().warn("配置项 '" + key + "' 不存在, 使用默认值 " +
        std::to_string(default_value));
    return default_value; 
}

bool ConfigParser::getBool(const std::map<std::string, std::string>& config,
                            const std::string& key,
                            bool default_value) {
    auto it = config.find(key);
    if (it != config.end()) {
        std::string val = it->second;
        // 转为小写以兼容 True/TRUE/true
        std::transform(val.begin(), val.end(), val.begin(), ::tolower);
        if (val == "true" || val == "1" || val == "yes") return true;
        if (val == "false" || val == "0" || val == "no") return false;
        Logger::getInstance().warn("配置项 '" + key +
            "' 值无法转为布尔: " + it->second + ", 使用默认值");
    }
    // 没找到，直接返回默认值
    Logger::getInstance().warn("配置项 '" + key + "' 不存在, 使用默认值 " +
        std::to_string(default_value));
    return default_value; // 没找到，直接返回默认值
}

PipelineConfig loadPipelineConfig(const std::string& filename) {
    PipelineConfig config;  // 使用结构体默认值

    std::map<std::string, std::string> raw;
    if (!ConfigParser::loadFromFile(filename, raw)) {
        Logger::getInstance().warn("使用全部默认配置");
        return config;
    }

    config.buffer_capacity = static_cast<size_t>(
        ConfigParser::getInt(raw, "buffer_capacity", 500));
    config.enable_camera =
        ConfigParser::getBool(raw, "enable_camera", true);
    config.enable_radar =
        ConfigParser::getBool(raw, "enable_radar", true);
    config.enable_ultrasonic =
        ConfigParser::getBool(raw, "enable_ultrasonic", true);
    config.enable_recording =
        ConfigParser::getBool(raw, "enable_recording", false);
    config.record_filename =
        ConfigParser::getString(raw, "record_filename", "");
    config.monitor_window_seconds =
        ConfigParser::getDouble(raw, "monitor_window_seconds", 1.0);
        config.enable_ethernet =
        ConfigParser::getBool(raw, "enable_ethernet", true);
    config.ethernet_mtu = static_cast<size_t>(
        ConfigParser::getInt(raw, "ethernet_mtu", 1500));
    // 先创建 PipelineConfig（使用结构体内联默认值），然后用 getter 逐项覆盖。
    // 如果配置文件中没有某个 key，getter 返回的默认值恰好就是结构体的默认值，两层默认值机制保证了鲁棒性。

    return config;
}