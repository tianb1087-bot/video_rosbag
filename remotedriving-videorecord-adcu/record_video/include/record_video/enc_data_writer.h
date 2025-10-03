#ifndef __ENC_DATA_WRITER_H__
#define __ENC_DATA_WRITER_H__

#include <queue>
#include <mutex>
#include <condition_variable>
#include <future>
#include <filesystem>
#include <cstring>
#include <vector>
#include <chrono>
#include <memory>
#include <string>

#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/compressed_image.hpp>
#include <std_msgs/msg/header.hpp>
#include <builtin_interfaces/msg/time.hpp>
#include <rosbag2_cpp/writer.hpp>
#include <rmw/rmw.h>

// ==== 工程依赖 ====
#include "utils/Log.h"
#include "tomlplusplus/toml.hpp"
#include "config_singleton.hpp"
#include "jetson_enc_listner.h"   // 定义 JetsonEncListner 接口

// ---- 小工具：时间处理 ----
inline int64_t time_to_ns(const builtin_interfaces::msg::Time& t)
{
    return static_cast<int64_t>(t.sec) * 1000000000LL + static_cast<int64_t>(t.nanosec);
}

inline double time_diff_sec(const builtin_interfaces::msg::Time& a,
                            const builtin_interfaces::msg::Time& b)
{
    return std::abs(double(time_to_ns(a) - time_to_ns(b)) / 1e9);
}

inline bool is_minute_mark_localtime(const builtin_interfaces::msg::Time& t)
{
    time_t sec = static_cast<time_t>(t.sec);
    struct tm tm_local{};
#if defined(_POSIX_THREAD_SAFE_FUNCTIONS)
    localtime_r(&sec, &tm_local);
#else
    tm* p = std::localtime(&sec);
    if (p) tm_local = *p;
#endif
    return (tm_local.tm_sec == 0);
}

class EncDataWriter : public JetsonEncListner
{
public:
    explicit EncDataWriter(const std::string& name);
    ~EncDataWriter() override;

    void PushHeader(const std_msgs::msg::Header& header);
    std::shared_ptr<sensor_msgs::msg::CompressedImage> GetCompressImage();

    // 接口回调：拿到一帧 Annex-B 压缩字节 -> 写入 rosbag2
    void OnJetsonEncData(unsigned char* data, int data_len) override;

private:
    // 计数/分包
    unsigned long long frame_index_{0};
    int video_split_frame_{3000};

    // 路径命名
    std::string name_;
    std::string video_dir_;
    std::string file_date_time_;
    std::string tmp_rosbag_path_;

    // writer & 异步任务
    std::unique_ptr<rosbag2_cpp::Writer> writer_;
    std::shared_future<void> future_;

    // header 队列
    std::queue<std_msgs::msg::Header> data_header_queue_;
    std::condition_variable cond_;
    mutable std::mutex mtx_;

    // 分包状态
    bool pending_split_{false};
    builtin_interfaces::msg::Time last_split_frame_time_{};

    // 最近一帧
    std::shared_ptr<sensor_msgs::msg::CompressedImage> current_msg_;
};

#endif  // __ENC_DATA_WRITER_H__

