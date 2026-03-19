cmake_minimum_required(VERSION 3.16)   # 指定最低 CMake 版本
project(adas_daq)                       # 项目名称
set(CMAKE_CXX_STANDARD 17)             # 要求 C++17
set(CMAKE_CXX_STANDARD_REQUIRED ON)    # 如果编译器不支持 C++17，报错而不是降级

add_executable(adas_daq
    src/main.cpp
    src/sensors/sensor_base.cpp
    src/sensors/ultrasonic_sensor.cpp
    src/sensors/radar_sensor.cpp
    src/sensors/camera_sensor.cpp
    src/transport/can_bus.cpp
    src/sync/time_sync_manager.cpp
    src/sync/frame_aligner.cpp
    src/data/data_recorder.cpp
    src/data/data_player.cpp
    src/data/data_inspector.cpp
    src/monitor/bandwidth_monitor.cpp
    src/pipeline/pipeline_manager.cpp
    src/core/config.cpp
    src/transport/ethernet_channel.cpp
)

target_include_directories(adas_daq PRIVATE ${CMAKE_SOURCE_DIR}/src)
