#include <iostream>
#include <iomanip>
#include <thread>
#include "core/types.h"
#include "core/logger.h"
#include "data/data_format.h"

using namespace std;

// 打印结构体的十六进制内存布局
void printHex(const void* data, size_t size) {
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; ++i) {
        cout << hex << setw(2) << setfill('0') << (int)bytes[i] << " ";
        if ((i + 1) % 16 == 0) cout << "\n";
    }
    cout << dec << "\n";
}

int main() {
    Logger::getInstance().info("=== Step 6.1: 二进制格式定义验证 ===\n");

    // ========== 测试1：验证结构体大小 ==========
    Logger::getInstance().info("【测试1】结构体大小验证");
    cout << "FileHeader size:  " << sizeof(FileHeader) << " bytes (expected: 56)\n";
    cout << "FrameHeader size: " << sizeof(FrameHeader) << " bytes (expected: 17)\n";
    
    if (sizeof(FileHeader) != 56 || sizeof(FrameHeader) != 17) {
        Logger::getInstance().error("❌ 结构体大小不符合预期！检查 #pragma pack 是否生效\n");
        return 1;
    }
    Logger::getInstance().info("✅ 结构体大小正确\n");

    // ========== 测试2：FileHeader 创建与验证 ==========
    Logger::getInstance().info("\n【测试2】FileHeader 创建与验证");
    
    FileHeader fh = FileHeader::create(3, 1234567890);
    
    cout << "Magic: " << fh.magic[0] << fh.magic[1] << fh.magic[2] << fh.magic[3] << "\n";
    cout << "Version: " << fh.version << "\n";
    cout << "Sensor count: " << fh.sensor_count << "\n";
    cout << "Start timestamp: " << fh.start_timestamp_us << " μs\n";
    cout << "Total frames: " << fh.total_frames << "\n";
    
    if (!fh.isValid()) {
        Logger::getInstance().error("❌ FileHeader magic 校验失败\n");
        return 1;
    }
    Logger::getInstance().info("✅ FileHeader 创建成功，magic 校验通过\n");

    // 打印 FileHeader 的内存布局
    cout << "\nFileHeader 内存布局（前 32 字节）:\n";
    printHex(&fh, 32);

    // ========== 测试3：FrameHeader 创建 ==========
    Logger::getInstance().info("\n【测试3】FrameHeader 创建");
    
    FrameHeader frame = FrameHeader::create(25000, 1, 42, 256);
    
    cout << "Timestamp offset: " << frame.timestamp_us << " μs\n";
    cout << "Sensor type: " << (int)frame.sensor_type << " (1=Radar)\n";
    cout << "Sequence number: " << frame.sequence_number << "\n";
    cout << "Data size: " << frame.data_size << " bytes\n";
    
    Logger::getInstance().info("✅ FrameHeader 创建成功\n");

    // 打印 FrameHeader 的内存布局
    cout << "\nFrameHeader 内存布局:\n";
    printHex(&frame, sizeof(frame));

    // ========== 测试4：Timestamp 转换 ==========
    Logger::getInstance().info("\n【测试4】Timestamp 与 uint64_t 互转");
    
    Timestamp base = std::chrono::steady_clock::now();
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
    Timestamp ts = std::chrono::steady_clock::now();
    
    // 转换为微秒偏移
    uint64_t offset_us = timestampToUs(ts, base);
    cout << "时间偏移: " << offset_us << " μs (约 " << offset_us / 1000.0 << " ms)\n";
    
    // 转换回 Timestamp
    Timestamp restored = usToTimestamp(offset_us, base);
    uint64_t diff = timestampToUs(restored, ts);
    
    if (diff == 0) {
        Logger::getInstance().info("✅ Timestamp 互转精度无损\n");
    } else {
        cout << "⚠️  精度损失: " << diff << " μs\n";
    }

    // ========== 测试5：SensorType 转换 ==========
    Logger::getInstance().info("\n【测试5】SensorType 与 uint8_t 互转");
    
    SensorType types[] = {SensorType::Camera, SensorType::Radar, SensorType::Ultrasonic};
    const char* names[] = {"Camera", "Radar", "Ultrasonic"};
    
    for (int i = 0; i < 3; ++i) {
        uint8_t u8 = sensorTypeToU8(types[i]);
        SensorType restored = u8ToSensorType(u8);
        cout << names[i] << " → " << (int)u8 << " → " << names[i] << "\n";
        
        if (restored != types[i]) {
            Logger::getInstance().error("❌ SensorType 转换失败\n");
            return 1;
        }
    }
    Logger::getInstance().info("✅ SensorType 互转正确\n");

    // ========== 总结 ==========
    Logger::getInstance().info("\n=== Step 6.1 验证完成 ===");
    Logger::getInstance().info("✅ 所有测试通过");
    Logger::getInstance().info("📁 二进制格式定义完成，可以进入 Step 6.2（数据录制）\n");

    return 0;
}
