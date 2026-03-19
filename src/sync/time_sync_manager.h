#pragma once
#include "core/types.h"
#include <map>
#include <random>

// 漂移配置：每个传感器独立的时钟偏差参数
struct DriftConfig {
    double bias_us;      // 固定偏移（微秒），如 +500.0 表示始终快 0.5ms
    double jitter_us;    // 抖动幅度（微秒），如 200.0 表示 ±200μs 随机波动

    // mutable：因为随机数生成会改变内部状态，但我们希望 getTimestamp 是 const 的
    // 随机数生成器每次调用都会更新种子状态，这在技术上是"修改了成员变量"
    mutable std::mt19937 rng;
    mutable std::uniform_real_distribution<double> jitter_dist;

    DriftConfig()
        : bias_us(0), jitter_us(0), rng(std::random_device{}()),
          jitter_dist(0, 0) {}

    DriftConfig(double bias, double jitter)
        : bias_us(bias), jitter_us(jitter), rng(std::random_device{}()),
          jitter_dist(-jitter, jitter) {}
};


// 集中时间源 —— 单例模式
// 所有传感器从这里获取统一时间戳，而非各自调用 steady_clock::now()
class TimeSyncManager {
public:
    // 获取单例实例（Meyer's Singleton，线程安全）
    static TimeSyncManager& getInstance();

    // 获取当前统一时间戳
    Timestamp getTimestamp() const;

    // 获取带漂移的时间戳（传感器调用）
    Timestamp getTimestamp(SensorType type) const;

    // 注册传感器的漂移参数
    void registerSensor(SensorType type, double bias_us, double jitter_us);

    // 获取系统启动以来的运行时长（毫秒）
    double getElapsedMs() const;

    // 禁止拷贝和赋值（单例必须唯一）
    TimeSyncManager(const TimeSyncManager&) = delete;
    TimeSyncManager& operator=(const TimeSyncManager&) = delete;

private:
    TimeSyncManager();  // 私有构造，只能通过 getInstance() 访问

    Timestamp start_time_;  // 系统启动时间，用于计算运行时长

    mutable std::map<SensorType, DriftConfig> drift_configs_; // 存储每个传感器的漂移配置
};
