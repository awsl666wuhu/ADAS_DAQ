# ADAS-DAQ: 多传感器数据采集模拟框架

C++17 纯标准库实现的 ADAS 多传感器数据采集模拟框架，零第三方依赖。覆盖多源异频传感器并发采集、CAN/以太网传输、时序同步、数据录制回放、带宽监控全链路。

## 架构

```
Sensor Threads                  Transport              Buffer           Consumer
+-----------------+
| Camera  (30Hz)  |──→ EthernetChannel ──→ [tx_queue_] ──→ ethernetRecvLoop ──┐
|  ~76KB/frame    |    MTU分片(52包/帧)     send/recv双线程     重组还原        │
+-----------------+                                                            ▼
+-----------------+                                              ┌──→ RingBuffer ──→ consumeLoop
| Radar   (20Hz)  |──→ VirtualCANBus ─────────────────────push──→│                     │
|  ~200B/frame    |    8B信号编解码                               │                     ├──→ DataRecorder
+-----------------+                                               │                     │     (.adaq文件)
+-----------------+                                               │                     └──→ BandwidthMonitor
| Ultrasonic(40Hz)|───────────────────────────────────────push──→─┘                           实时带宽+丢帧
|  ~64B/frame     |
+-----------------+

PipelineManager (Facade) — 统一编排所有组件的 init / start / stop 生命周期
```

- Camera 走以太网通道（76KB 帧无法塞入 CAN 的 8B 载荷），Radar/Ultrasonic 走 CAN 总线
- RingBuffer 满时丢弃新帧而非阻塞，避免传感器线程被反压
- 停机顺序 源头 → 中间 → 末端，逐级清空残留数据

## 核心模块

### 环形缓冲区

`core/ring_buffer.h` — 模板类，固定容量 FIFO，`std::mutex` + `std::lock_guard` 保护并发读写。多生产者-单消费者模型，零动态分配，延迟可预测。

### CAN 总线信号编解码

`transport/can_bus.h` — CAN 2.0B 标准帧结构。按 `start_bit` + `length` 将物理值通过量化公式 `raw = (physical - offset) / scale` 编码到 `data[8]` 的任意位域，支持 Intel 字节序。

### 以太网 MTU 分片/重组

`transport/ethernet_channel.h` — Camera 单帧 76KB 按 MTU=1500 拆为 52 个包，接收端按 `frame_id` 分组、按 `frag_index` 排序重组。支持乱序到达和去重。

### 时钟漂移与帧对齐

`sync/time_sync_manager.h` — 集中时间源 + 可配置时钟漂移模拟（bias + jitter）。`sync/frame_aligner.h` — 在 ±10ms 容差窗口内匹配多源帧，输出对齐帧组。

### 数据录制与回放

`data/data_format.h` — 自定义 `.adaq` 二进制格式：`[FileHeader(56B)] + [FrameHeader(17B) + Data]*`，`#pragma pack(1)` 紧凑布局。支持录制、变速回放（0.5x~2.0x）、文件完整性检查。

### 带宽监控

`monitor/bandwidth_monitor.h` — 滑动时间窗口统计各通道实时/平均/峰值带宽，序列号连续性检测实现丢帧告警。

## 构建与运行

```bash
# 构建（需要 C++17 编译器 + CMake）
cmake -B build && cmake --build build

# 录制数据（采集 10 秒传感器数据，写入 .adaq 文件）
./build/adas_daq record --output test.adaq --duration 10

# 检查文件（查看各传感器帧数、帧率、数据量统计）
./build/adas_daq inspect --input test.adaq

# 回放数据（按原始时间间隔逐帧回放，支持倍速）
./build/adas_daq play --input test.adaq --speed 2.0

# 实时监控（只监控带宽和丢帧，不录制）
./build/adas_daq monitor --duration 5

# 端到端测试（自动执行 record → inspect → play，10 项检查）
./build/adas_daq test --duration 3
```

所有参数可通过配置文件覆盖：

```bash
./build/adas_daq record --config config/default.conf --output test.adaq
```

## 项目结构

```
src/
├── main.cpp                    # CLI 入口，5 个子命令的参数解析与调度
├── core/
│   ├── types.h                 # SensorType 枚举、Timestamp、SensorFrame
│   ├── ring_buffer.h           # 线程安全环形缓冲区（模板类）
│   ├── logger.h/cpp            # 单例日志（Meyer's Singleton）
│   └── config.h/cpp            # 配置文件解析器
├── sensors/
│   ├── sensor_base.h/cpp       # 传感器基类（模板方法模式）
│   ├── ultrasonic_sensor.h/cpp # 超声波：8 路探头，40Hz
│   ├── radar_sensor.h/cpp      # 毫米波雷达：0~16 目标，20Hz
│   └── camera_sensor.h/cpp     # 摄像头：320x240 灰度图，30Hz
├── transport/
│   ├── can_bus.h/cpp           # CAN 2.0B 帧结构 + 信号编解码
│   └── ethernet_channel.h/cpp  # 以太网 MTU 分片/重组
├── sync/
│   ├── time_sync_manager.h/cpp # 集中时间源 + 时钟漂移模拟
│   └── frame_aligner.h/cpp     # 多传感器帧对齐器
├── data/
│   ├── data_format.h           # .adaq 二进制文件格式定义
│   ├── data_recorder.h/cpp     # 数据录制器
│   ├── data_player.h/cpp       # 数据回放器（支持变速）
│   └── data_inspector.h/cpp    # 文件完整性检查工具
├── monitor/
│   └── bandwidth_monitor.h/cpp # 带宽监控 + 丢帧检测
└── pipeline/
    └── pipeline_manager.h/cpp  # Facade 模式，统一编排
config/
└── default.conf                # 默认配置文件
tests/                          # 各阶段测试快照
notes/                          # 开发文档
```

## 技术要点

| 维度 | 实现 |
|------|------|
| **并发模型** | 3 传感器线程 + 以太网收发双线程 + 消费者线程，`std::mutex` / `std::atomic` 协调 |
| **设计模式** | Template Method、Singleton、Facade、RAII、依赖注入 |
| **通信协议** | CAN 2.0B 位级编解码 + 以太网 MTU 分片重组 |
| **数据格式** | `#pragma pack(1)` 紧凑二进制布局，`seekp` 回填帧数，时间戳相对化存储 |
| **生命周期** | 源→中→末逐级 join，清空各级缓冲区残留数据 |
| **内存管理** | `shared_ptr` 共享缓冲区、`unique_ptr` 独占传感器、`std::move` 零拷贝入队 |

## 数据指标

| 指标 | 数值 |
|------|------|
| 核心代码 | 2,700+ 行，34 个源文件 |
| 模块数 | 7 个功能模块 |
| 并发线程 | 6（3 传感器 + 2 以太网桥接 + 1 消费者） |
| Camera 分片 | 76KB/帧 → 52 包/帧 (MTU=1500) |
| 数据吞吐 | ~1.9 MB/s（Camera 单通道） |
| 端到端测试 | 10 项自动化检查 |

## 扩展到真实硬件

模拟层与处理层解耦，接入真实传感器：

1. 继承 `SensorBase`，`generateFrame()` 替换为驱动读取（V4L2 / SocketCAN）
2. `EthernetChannel` 改为真实 socket，`VirtualCANBus` 改为 SocketCAN
3. RingBuffer 替换为无锁实现，减少锁竞争

时间同步、数据录制、带宽监控、Pipeline 编排等模块无需修改。

## 技术栈

- **语言**: C++17
- **构建**: CMake
- **依赖**: 无（仅标准库）
- **平台**: macOS / Linux

## License

MIT
