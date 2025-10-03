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
#include <unistd.h>  // ::sync()

#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/compressed_image.hpp>
#include <std_msgs/msg/header.hpp>
#include <builtin_interfaces/msg/time.hpp>

#include <rosbag2_cpp/writer.hpp>
#include <rmw/rmw.h>

// 可选：你的日志/配置工具
#include "utils/Log.h"
#include "tomlplusplus/toml.hpp"
#include "config_singleton.hpp"  // 里面是你的 ConfigSingleton

// ---- 小工具：时间处理 ----
//builtin_interfaces::msg::Time -> int64 纳秒
inline int64_t time_to_ns(const builtin_interfaces::msg::Time& t) {
  return static_cast<int64_t>(t.sec) * 1000000000LL + static_cast<int64_t>(t.nanosec);
}
//两个 ROS Time 的秒差（浮点）
inline double time_diff_sec(const builtin_interfaces::msg::Time& a,
                            const builtin_interfaces::msg::Time& b) {
  return std::abs(double(time_to_ns(a) - time_to_ns(b)) / 1e9);
}
//把 ROS 时间 t.sec 转本地时间（localtime_r 或 std::localtime），判断当前秒值是否为 0。按分钟卡点
inline bool is_minute_mark_localtime(const builtin_interfaces::msg::Time& t) {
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

//类
class EncDataWriter : public JetsonEncListner {
public:
  explicit EncDataWriter(const std::string& name) : name_(name) {
    auto cfg = config::ConfigSingleton::GetInstance().Config();
    int split_min = cfg["video_split_minute"].value_or(5);
    video_split_frame_ = split_min * 60 * 30; // 假设10fps；可改成你真实fps

    std::string video_data_path = cfg["video_data_path"].value_or("./video/");
    file_date_time_ = utils::NowString();
    video_dir_ = video_data_path + name_;
    std::filesystem::create_directories(video_dir_);

    writer_ = std::make_unique<rosbag2_cpp::Writer>();
    tmp_rosbag_path_ = video_dir_ + "/" + name_ + "_" + file_date_time_ + "_bag";
    writer_->open(tmp_rosbag_path_);
    writer_->create_topic({name_, "sensor_msgs/msg/CompressedImage",
                           rmw_get_serialization_format(), ""});

    pending_split_ = false;
    last_split_frame_time_.sec = 0;
    last_split_frame_time_.nanosec = 0;
    current_msg_ = std::make_shared<sensor_msgs::msg::CompressedImage>();
  }

  ~EncDataWriter() override {
    LOG_I("Close EncDataWriter");
    if (!data_header_queue_.empty()) {
      LOG_E("{} data_header_queue size:{}", name_, data_header_queue_.size());
      std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    if (future_.valid()) future_.wait();
    if (writer_) writer_->close();
  }

  void PushHeader(const std_msgs::msg::Header& header) {
    std::lock_guard<std::mutex> lk(mtx_);
    data_header_queue_.push(header);
    cond_.notify_one();
  }

  std::shared_ptr<sensor_msgs::msg::CompressedImage> GetCompressImage() {
    return current_msg_;
  }

  // 核心：拿到一帧 Annex-B 压缩字节 -> 写入 rosbag2
  void OnJetsonEncData(unsigned char* data, int data_len) override {
    auto msg = std::make_shared<sensor_msgs::msg::CompressedImage>();
    {
      std::unique_lock<std::mutex> lk(mtx_);
      cond_.wait(lk, [this]{ return !data_header_queue_.empty(); });
      msg->header = data_header_queue_.front();
      data_header_queue_.pop();
    }
    msg->format = "h264"; // 如果是H.265，改 "h265"
    msg->data.resize(static_cast<size_t>(data_len));
    std::memcpy(msg->data.data(), data, static_cast<size_t>(data_len));

    {
      std::lock_guard<std::mutex> lk(mtx_);
      current_msg_ = msg; // 直接共享，避免再复制一次大 buffer
    }

    writer_->write(*msg, name_, msg->header.stamp);
    frame_index_++;

    const bool minute_mark = is_minute_mark_localtime(msg->header.stamp);
    const bool aligned_gop = (frame_index_ % video_split_frame_ == 0); // 或者 %50

    if (minute_mark) {
      if (time_diff_sec(last_split_frame_time_, msg->header.stamp) > 5.0) {
        pending_split_ = true;
      }
    }

    if (pending_split_ && aligned_gop) {
      // 关闭当前包
      writer_->close();
      writer_.reset();

      const std::string closed_dir = video_dir_ + "/" + name_ + "_" + file_date_time_ + "_bag";
      const std::string db3 = closed_dir + "/" + name_ + "_" + file_date_time_ + "_bag_0.db3";
      auto async_task = [db3]() {
        ::sync();
        std::this_thread::sleep_for(std::chrono::seconds(1));
        TIME_PROFILER(ForbidFileCache);
        utils::ForbidFileCache(db3);
      };
      future_ = std::async(std::launch::async, std::move(async_task));

      // 打开新包
      writer_ = std::make_unique<rosbag2_cpp::Writer>();
      file_date_time_ = utils::NowString();
      tmp_rosbag_path_ = video_dir_ + "/" + name_ + "_" + file_date_time_ + "_bag";
      writer_->open(tmp_rosbag_path_);
      writer_->create_topic({name_, "sensor_msgs/msg/CompressedImage",
                             rmw_get_serialization_format(), ""});

      pending_split_ = false;
      frame_index_ = 0;
      last_split_frame_time_ = msg->header.stamp;
    }
  }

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

  // 最近一帧（供外部取用）
  std::shared_ptr<sensor_msgs::msg::CompressedImage> current_msg_;
};

