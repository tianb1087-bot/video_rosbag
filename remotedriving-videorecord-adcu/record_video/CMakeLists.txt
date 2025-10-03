cmake_minimum_required(VERSION 3.14)
project(record_video)

# C++ 标准 & 严格警告
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ===== ROS 依赖 =====
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(std_msgs REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(rosidl_generator_cpp REQUIRED)
find_package(rosidl_default_generators REQUIRED)
find_package(rosbag2_cpp REQUIRED)

# ===== 第三方依赖 =====
find_package(yaml-cpp REQUIRED)
find_package(PahoMqttCpp REQUIRED)       # 提供 PahoMqttCpp::paho-mqttpp3
find_package(jsoncpp REQUIRED)            # 通常提供 jsoncpp_lib 目标

# cxxopts.hpp（头-only），没有标准的 CMake 包，这里只检测头文件路径
find_path(CXXOPTS_INCLUDE_DIR "cxxopts.hpp"
  PATHS /usr/include /usr/local/include
)
if(NOT CXXOPTS_INCLUDE_DIR)
  message(FATAL_ERROR "cxxopts.hpp 未找到。请安装 libcxxopts-dev 或将头文件路径加入 CMAKE_INCLUDE_PATH。")
endif()

# ===== FFmpeg（用 pkg-config，避免硬编码架构路径） =====
find_package(PkgConfig REQUIRED)
pkg_check_modules(AVFORMAT   REQUIRED IMPORTED_TARGET libavformat)
pkg_check_modules(AVCODEC    REQUIRED IMPORTED_TARGET libavcodec)
pkg_check_modules(AVUTIL     REQUIRED IMPORTED_TARGET libavutil)
pkg_check_modules(SWSCALE    REQUIRED IMPORTED_TARGET libswscale)
pkg_check_modules(SWRESAMPLE REQUIRED IMPORTED_TARGET libswresample)
pkg_check_modules(AVDEVICE   REQUIRED IMPORTED_TARGET libavdevice)

# ===== 源码与头文件 =====
set(PROJ_INC
  ${PROJECT_SOURCE_DIR}/include
  ${PROJECT_SOURCE_DIR}/include/common
  ${PROJECT_SOURCE_DIR}/include/record_video
  ${CXXOPTS_INCLUDE_DIR}
)

set(PROJ_SRC
  #src/record_video/mp4_encoder.cpp
  #src/record_video/bag_encoder.cpp
  src/record_video/record_info.cpp
  src/record_video_node.cpp
)

add_executable(record_video ${PROJ_SRC})

target_include_directories(record_video PRIVATE ${PROJ_INC})

ament_target_dependencies(record_video
  rclcpp
  std_msgs
  sensor_msgs
  geometry_msgs
  rosbag2_cpp 
)

# 通过 pkg-config 的 IMPORTED_TARGET 链接 FFmpeg
target_link_libraries(record_video
  PkgConfig::AVFORMAT
  PkgConfig::AVCODEC
  PkgConfig::AVUTIL
  PkgConfig::SWSCALE
  PkgConfig::SWRESAMPLE
  PkgConfig::AVDEVICE
  yaml-cpp
  PahoMqttCpp::paho-mqttpp3
  jsoncpp_lib
)


# 可执行文件安装
install(TARGETS record_video
  DESTINATION lib/${PROJECT_NAME}
)

# 若你有 launch/ 目录，安装之
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/launch")
  install(DIRECTORY launch/
    DESTINATION share/${PROJECT_NAME}/launch)
endif()

ament_package()

