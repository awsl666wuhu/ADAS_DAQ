#pragma once
#include <vector>
#include <mutex>

template <typename T>
class RingBuffer {
public:
    // 使用 explicit 防止隐式类型转换
    // 初始化列表，变量在创建的同时就用给定的参数初始化。一步到位，性能最高。
    // 如果在构造函数体内赋值，变量先通过默认构造函数创建（出生），然后再被赋值（改名）。对于复杂对象，这会导致两次操作，效率较低。
    explicit RingBuffer(size_t capacity) 
        : buffer_(capacity), capacity_(capacity) {}

    bool push(const T& item) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (count_ == capacity_) return false;  // 满了，拒绝写入

        buffer_[head_] = item;
        head_ = (head_ + 1) % capacity_; // 核心逻辑：下标回绕
        count_++;
        return true;
    }

    bool pop(T& item) {
        // item 输出参数，函数直接通过“地址”找到了外部的变量，像搬运工一样直接把数据填进去，没有中间商赚差价。
        std::lock_guard<std::mutex> lock(mutex_);
        if (count_ == 0) return false;  // 空了，无数据可读

        item = buffer_[tail_];
        tail_ = (tail_ + 1) % capacity_;
        count_--;
        return true;
    }

    // const 放在函数参数列表的后面，称为 常量成员函数
    // 这个函数承诺，它绝对不会修改这个对象里的任何‘业务数据’
    size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_); 
        // 如果 mutex_ 不加 mutable ，报错！因为 lock 会修改 mutex_ 的状态
        return count_;
    }

    bool full() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return count_ == capacity_;
    }

    bool empty() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return count_ == 0;
    }


private:
    std::vector<T> buffer_;
    size_t capacity_; // size_t 常用于计数、长度、索引
    size_t head_ = 0; // 写入位置，存入一个，head加一个
    size_t tail_ = 0; // 读取位置，读出一个，tail加一个，只要写入位置没有追上读取位置，就能一直循环下去
    size_t count_ = 0; // 当前元素数量
    mutable std::mutex mutex_; // mutable 可变的，告诉编译器：“即使是在 const 成员函数里，这个变量依然是可以被修改的。”
};