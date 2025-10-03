#ifndef __RECORD_VIDEO_NODE_H__
#define __RECORD_VIDEO_NODE_H__

#include <string>
#include <vector>
#include <memory>
#include <filesystem>

#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/compressed_image.hpp>
#include <builtin_interfaces/msg/time.hpp>

#include <rosbag2_cpp/writer.hpp>
#include <rmw/rmw.h>

class RecordVideoNode final : public rclcpp::Node
{
public:
  enum class CodecType { H264, H265 };

  explicit RecordVideoNode(const std::string& config_path);
  ~RecordVideoNode() override;

private:
  // 每路相机的状态
  struct Instance {
    // ==== 固定参数（来自 YAML） ====
    std::string camera_view_direction{};
    CodecType   codec_type{CodecType::H264};
    uint32_t    width{0};
    uint32_t    height{0};
    uint32_t    fps{0};

    // ==== 订阅与话题名 ====
    std::string topic_name{}; // 形如 "/front/h26x/compressed"
    rclcpp::Subscription<sensor_msgs::msg::CompressedImage>::SharedPtr sub;

    // ==== rosbag2 写入状态 ====
    std::unique_ptr<rosbag2_cpp::Writer> bag_writer; // 当前 bag writer
    bool        bag_opened{false};
    std::string bag_dir_path;   // <bag_root>/<YYYYMMDD>/<camera>
    std::string bag_name;       // <camera>_<YYYYMMDDTHHMMSS>_bag
    builtin_interfaces::msg::Time last_split_time{}; // 用于按分钟滚动
  };

private:
  // ====== 回调与内部辅助 ======
  void on_image(Instance& inst, const sensor_msgs::msg::CompressedImage::SharedPtr msg);
  void open_new_bag(Instance& inst, const std::chrono::system_clock::time_point& tp);
  void close_bag(Instance& inst);

  // 路径工具（cpp 内部会使用）
  std::string getRecordFilePath(const std::chrono::system_clock::time_point& timestamp,
                                const std::string& camera,
                                const std::string& base_path);
  bool createPath(const std::string& path);

private:
  std::string       bag_root_;     // 顶层目录（来自 YAML 的 bag_root，或默认 /home/auto/rosbags）
  std::vector<Instance> instances_; // 多路相机实例
};

#endif // __RECORD_VIDEO_NODE_H__

