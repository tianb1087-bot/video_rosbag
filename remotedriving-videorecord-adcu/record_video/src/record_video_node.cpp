// record_video_node.cpp
#include <chrono>
#include <string>
#include <iomanip>
#include <sstream>
#include <fstream>
#include <vector>
#include <memory>
#include <filesystem>
#include <iostream>

#include <yaml-cpp/yaml.h>

#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/compressed_image.hpp>

#include <rosbag2_cpp/writer.hpp>
#include <rmw/rmw.h>

namespace fs = std::filesystem;

// ======== 小工具：时间/字符串 ========

// 将 builtin_interfaces::msg::Time 转为 system_clock::time_point（保留纳秒）
inline std::chrono::system_clock::time_point
stamp_to_timepoint(const builtin_interfaces::msg::Time &t) {
  std::time_t sec = static_cast<std::time_t>(t.sec);
  return std::chrono::system_clock::from_time_t(sec)
       + std::chrono::nanoseconds(t.nanosec);
}

// 判断跨分钟（使用本地时区）
inline bool is_new_minute(const builtin_interfaces::msg::Time &prev,
                          const builtin_interfaces::msg::Time &cur) {
  if (prev.sec == 0 && prev.nanosec == 0) return true; // 初次
  std::time_t a = static_cast<std::time_t>(prev.sec);
  std::time_t b = static_cast<std::time_t>(cur.sec);
  std::tm ta{}, tb{};
#if defined(_POSIX_THREAD_SAFE_FUNCTIONS)
  localtime_r(&a, &ta);
  localtime_r(&b, &tb);
#else
  if (auto p = std::localtime(&a)) ta = *p;
  if (auto p = std::localtime(&b)) tb = *p;
#endif
  return ta.tm_min != tb.tm_min || ta.tm_hour != tb.tm_hour || ta.tm_mday != tb.tm_mday;
}

// 生成 <camera>_<YYYYMMDDTHHMMSS>_bag
inline std::string make_bag_basename(const std::chrono::system_clock::time_point &tp,
                                     const std::string &camera) {
  auto tt = std::chrono::system_clock::to_time_t(tp);
  std::stringstream ss;
  ss << camera << "_" << std::put_time(std::localtime(&tt), "%Y%m%dT%H%M%S") << "_bag";
  return ss.str();
}

// <base>/<YYYYMMDD>/<camera>
inline std::string make_bag_dir(const std::chrono::system_clock::time_point &tp,
                                const std::string &camera,
                                const std::string &base) {
  auto tt = std::chrono::system_clock::to_time_t(tp);
  std::stringstream ss_date;
  ss_date << std::put_time(std::localtime(&tt), "%Y%m%d");
  return (fs::path(base) / ss_date.str() / camera).string();
}

// ======== 业务节点 ========

class RecordVideoNode final : public rclcpp::Node {
public:
  enum class CodecType { H264, H265 };

  struct Instance {
    // 固定参数（来自 YAML）
    std::string camera_view_direction_;
    CodecType codec_type_{CodecType::H264};
    uint32_t width_{0}, height_{0}, fps_{0};

    // 订阅与话题名
    std::string topic_name_;
    rclcpp::Subscription<sensor_msgs::msg::CompressedImage>::SharedPtr sub_;

    // bag 状态
    std::unique_ptr<rosbag2_cpp::Writer> bag_writer_;
    bool bag_opened_{false};
    std::string bag_dir_path_;
    std::string bag_name_; // <camera>_<YYYYMMDDTHHMMSS>_bag
    builtin_interfaces::msg::Time last_split_time_{};
  };

  explicit RecordVideoNode(const std::string &config_path)
  : Node("record_video_node")
  {
    RCLCPP_INFO(get_logger(), "record_video_node starting. config: %s", config_path.c_str());
    YAML::Node config = YAML::LoadFile(config_path);

    bag_root_ = config["bag_root"] ? config["bag_root"].as<std::string>()
                                   : std::string("/home/auto/rosbags");

    if (!config["streams"] || !config["streams"].IsSequence()) {
      RCLCPP_FATAL(get_logger(), "YAML: 'streams' is missing or not a sequence.");
      throw std::runtime_error("Invalid YAML: streams");
    }

    const auto streams = config["streams"];
    // 关键：预留容量，避免 push_back 时多次重分配
    instances_.reserve(streams.size());

    // 先把所有实例 push 进去
    for (const auto &stream : streams) {
      Instance inst;
      inst.camera_view_direction_ = stream["view_direction"].as<std::string>();
      const std::string codec = stream["codec_type"].as<std::string>();
      if (codec == "h265" || codec == "H265" || codec == "hevc") {
        inst.codec_type_ = CodecType::H265;
      } else {
        inst.codec_type_ = CodecType::H264;
      }
      inst.width_  = stream["width"].as<uint32_t>();
      inst.height_ = stream["height"].as<uint32_t>();
      inst.fps_    = stream["fps"].as<uint32_t>();
      inst.topic_name_ = "/" + inst.camera_view_direction_ + "/h26x/compressed";

      instances_.push_back(std::move(inst));
    }

    // 再创建订阅：用“索引捕获”，彻底避免悬空引用/指针
    for (size_t idx = 0; idx < instances_.size(); ++idx) {
      auto &stored = instances_[idx];
      RCLCPP_INFO(get_logger(), "Subscribing: %s", stored.topic_name_.c_str());

      auto qos = rclcpp::SensorDataQoS();
      stored.sub_ = this->create_subscription<sensor_msgs::msg::CompressedImage>(
        stored.topic_name_, qos,
        // 捕获 idx（值），回调里用 instances_[idx]
        [this, idx](const sensor_msgs::msg::CompressedImage::SharedPtr msg) {
          this->on_image(this->instances_[idx], msg);
        }
      );
    }

    RCLCPP_INFO(get_logger(), "RecordVideoNode initialized. bag_root: %s", bag_root_.c_str());
  }

  ~RecordVideoNode() override {
    for (auto &inst : instances_) {
      close_bag(inst);
    }
  }

private:
  // 打开新包：在 <bag_root>/<YYYYMMDD>/<camera>/<camera>_<YYYYMMDDTHHMMSS>_bag
  void open_new_bag(Instance &inst, const std::chrono::system_clock::time_point &tp) {
    inst.bag_dir_path_ = make_bag_dir(tp, inst.camera_view_direction_, bag_root_);
    std::error_code ec;
    if (!fs::exists(inst.bag_dir_path_) && !fs::create_directories(inst.bag_dir_path_, ec)) {
      RCLCPP_ERROR(get_logger(), "Failed to create directory: %s (%s)",
                   inst.bag_dir_path_.c_str(), ec.message().c_str());
      return;
    }

    inst.bag_name_ = make_bag_basename(tp, inst.camera_view_direction_);
    const std::string bag_root = (fs::path(inst.bag_dir_path_) / inst.bag_name_).string();

    inst.bag_writer_ = std::make_unique<rosbag2_cpp::Writer>();
    inst.bag_writer_->open(bag_root);

    // 话题元数据：与接收类型一致（CompressedImage）
    inst.bag_writer_->create_topic(
      { inst.topic_name_,
        "sensor_msgs/msg/CompressedImage",
        rmw_get_serialization_format(),
        "" }
    );

    inst.bag_opened_ = true;
    RCLCPP_INFO(get_logger(), "Opened rosbag: %s", bag_root.c_str());
  }

  void close_bag(Instance &inst) {
    if (inst.bag_writer_) {
      try { inst.bag_writer_->close(); } catch (...) {}
      inst.bag_writer_.reset();
    }
    inst.bag_opened_ = false;
  }

  void on_image(Instance &inst, const sensor_msgs::msg::CompressedImage::SharedPtr msg) {
    // 选择时间：优先使用消息时间；为 0 则用系统时间
    const bool stamp_valid = (msg->header.stamp.sec != 0 || msg->header.stamp.nanosec != 0);
    auto tp_for_open = stamp_valid ? stamp_to_timepoint(msg->header.stamp)
                                   : std::chrono::system_clock::now();

    if (!inst.bag_opened_) {
      open_new_bag(inst, tp_for_open);
      inst.last_split_time_ = msg->header.stamp; // 初始
    }

    // 按分钟切包（基于 header.stamp 判断）
    if (stamp_valid && is_new_minute(inst.last_split_time_, msg->header.stamp)) {
      close_bag(inst);
      open_new_bag(inst, stamp_to_timepoint(msg->header.stamp));
    }
    inst.last_split_time_ = msg->header.stamp;

    // 写入消息（原样）
    if (inst.bag_writer_) {
      try {
        inst.bag_writer_->write(*msg, inst.topic_name_, msg->header.stamp);
      } catch (const std::exception &e) {
        RCLCPP_ERROR(get_logger(), "bag write failed for %s: %s",
                     inst.topic_name_.c_str(), e.what());
      }
    }
  }

private:
  std::string bag_root_;
  std::vector<Instance> instances_;
};

// ======== main ========

int main(int argc, char *argv[]) {
  rclcpp::init(argc, argv);

  // 传参：argv[1] = 配置路径；若未提供，给一个常用默认路径
  std::string config_path = "/home/auto/remotedriving-videorecord-adcu/parameters/vehicle_camera_record.yaml";
  if (argc >= 2) config_path = argv[1];

  try {
    auto node = std::make_shared<RecordVideoNode>(config_path);
    rclcpp::spin(node);
  } catch (const std::exception &e) {
    std::cerr << "Fatal: " << e.what() << std::endl;
  }

  rclcpp::shutdown();
  return 0;
}

