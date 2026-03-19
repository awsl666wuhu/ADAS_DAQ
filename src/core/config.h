#pragma once

#include "../pipeline/pipeline_manager.h"
#include <string>
#include <map>

// 通用配置解析器：将 key=value 格式的文件解析为 map
// Parser：解析器
// ConfigParser 本身不持有任何状态——它只是一组工具函数的命名空间。用 static 方法意味着不需要创建 ConfigParser 对象就能调用
class ConfigParser {
public:
    // 从文件加载配置
    static bool loadFromFile(const std::string& filename,
                             std::map<std::string, std::string>& out);

    // 从 map 中安全获取值（带默认值兜底）
    static std::string getString(const std::map<std::string, std::string>& config,
                                 const std::string& key,
                                 const std::string& default_value = "");

    static int getInt(const std::map<std::string, std::string>& config,
                      const std::string& key,
                      int default_value = 0);

    static double getDouble(const std::map<std::string, std::string>& config,
                            const std::string& key,
                            double default_value = 0.0);

    static bool getBool(const std::map<std::string, std::string>& config,
                        const std::string& key,
                        bool default_value = false);
};

// 从配置文件加载 PipelineConfig
PipelineConfig loadPipelineConfig(const std::string& filename);
// 依赖 PipelineConfig（定义在 pipeline_manager.h 中）
// ConfigParser 是通用工具，不应该和 pipeline 产生耦合。把它做成独立的自由函数，放在 config.cpp 中实现，实现了解析逻辑和业务逻辑的分离。