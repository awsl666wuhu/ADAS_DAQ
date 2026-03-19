#include "sync/time_sync_manager.h"

TimeSyncManager::TimeSyncManager()
    : start_time_(std::chrono::steady_clock::now())  // 记录启动时间
{}

TimeSyncManager& TimeSyncManager::getInstance() {
    static TimeSyncManager instance;
    return instance;
}

Timestamp TimeSyncManager::getTimestamp() const {
    return std::chrono::steady_clock::now();
}

Timestamp TimeSyncManager::getTimestamp(SensorType type) const {
    auto now = std::chrono::steady_clock::now();

    auto it = drift_configs_.find(type);
    if (it == drift_configs_.end()) {
        // 未注册漂移的传感器，返回真实时间
        return now;
    }

    auto& config = it->second;
    // 漂移 = 固定偏移 + 随机抖动
    double drift_us = config.bias_us + config.jitter_dist(config.rng);
    return now + std::chrono::microseconds(static_cast<int64_t>(drift_us));
}

void TimeSyncManager::registerSensor(SensorType type, double bias_us, double jitter_us) {
    drift_configs_[type] = DriftConfig(bias_us, jitter_us);
}

double TimeSyncManager::getElapsedMs() const {
    auto now = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(now - start_time_).count();
}
