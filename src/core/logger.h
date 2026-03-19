#pragma once

#include <iostream>
#include <mutex>
#include <string>
#include <chrono>
#include <ctime>
#include <iomanip>

// 日志级别
enum class LogLevel { INFO, WARN, ERROR };

// 确保在整个程序运行期间，某个类只有一个实例，并提供一个全局访问点。
class Logger {
public:
    // 静态成员函数
    // 普通函数必须通过对象调用（如 myObj.func()），但静态函数可以直接通过类名调用：Logger::getInstance()
    static Logger& getInstance() {
        static Logger instance; // 这里的 static 是灵魂
        // instance 变量在程序生命周期内只会被初始化一次
        // 只有在第一次调用 getInstance() 时，这个对象才会被创建。如果从没用过它，它就不会占用内存。
        // 现代 C++ 规定，静态局部变量的初始化是线程安全的，不需要额外加锁来创建它。
        return instance;
    }

    Logger(const Logger&) = delete; // 禁止拷贝构造
    Logger& operator=(const Logger&) = delete; // 禁止赋值 Logger& 是为了支持连等操作

    // 核心日志方法
    void log(LogLevel level, const std::string& message) {
        std::lock_guard<std::mutex> lock(mutex_);  // RAII: 构造加锁，析构自动解锁

        // 获取当前墙钟时间（日志用 system_clock，人类可读）
        auto now = std::chrono::system_clock::now();
        auto time_t_now = std::chrono::system_clock::to_time_t(now); // 转换为 C 风格秒数
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()) % 1000; // 单独计算出那一秒内的毫秒余数

        std::tm* tm_now = std::localtime(&time_t_now); // 分解为年、月、日等字段

        std::cout << "[" 
                  << std::put_time(tm_now, "%Y-%m-%d %H:%M:%S")
                  << "." << std::setfill('0') << std::setw(3) << ms.count()
                  << "] [" << levelToString(level) << "] "
                  << message << std::endl;
    }

    // 便捷方法
    void info(const std::string& message)  { log(LogLevel::INFO, message); }
    void warn(const std::string& message)  { log(LogLevel::WARN, message); }
    void error(const std::string& message) { log(LogLevel::ERROR, message); }

private:
    Logger() = default; // 构造函数私有化
    std::mutex mutex_; // 互斥锁，确保同一时刻只有一个线程在写

    static const char* levelToString(LogLevel level) {
        switch (level) {
            case LogLevel::INFO:  return "INFO ";
            case LogLevel::WARN:  return "WARN ";
            case LogLevel::ERROR: return "ERROR";
            default:              return "?????";
        }
    }
};
