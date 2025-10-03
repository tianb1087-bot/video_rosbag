#include "record_info.h"

RecordInfo::RecordInfo(const std::string& id, const std::string& camera, const std::string& file)
    : id_(id)
    , camera_name_(camera)
    , file_name_(file)
{
}
RecordInfo::~RecordInfo()
{
}
std::string RecordInfo::getId()
{
    return id_;
}
std::string RecordInfo::getCameraName()
{
    return camera_name_;
}
std::string RecordInfo::getFileName()
{
    return file_name_;
}
std::chrono::system_clock::time_point RecordInfo::getStartTimestamp()
{
    return start_timestamp_;
}
void RecordInfo::setStartTimestamp(std::chrono::system_clock::time_point start_timestamp)
{
    start_timestamp_ = start_timestamp;
}
std::chrono::system_clock::time_point RecordInfo::getStopTimestamp()
{
    return stop_timestamp_;
}
void RecordInfo::setStopTimestamp(std::chrono::system_clock::time_point stop_timestamp)
{
    stop_timestamp_ = stop_timestamp;
}
size_t RecordInfo::getInterval()
{
    size_t result = 0;

    // 检查时间戳是否有效（未被初始化为默认值）
    if (start_timestamp_ == std::chrono::system_clock::time_point() || last_update_database_timestamp_ == std::chrono::system_clock::time_point())
    {
        return result;
    }

    // 计算时间差（毫秒）
    result = std::chrono::duration_cast<std::chrono::milliseconds>(
                 last_update_database_timestamp_ - start_timestamp_)
                 .count();

    return result;
}

size_t RecordInfo::getFrameCount()
{
    return frame_count_;
}
void RecordInfo::addFrameCount()
{
    ++frame_count_;
}
std::chrono::system_clock::time_point RecordInfo::getLastUpdateDatabaseTimestamp()
{
    return last_update_database_timestamp_;
}
void RecordInfo::setLastUpdateDatabaseTimestamp(std::chrono::system_clock::time_point last_update_database_timestamp)
{
    last_update_database_timestamp_ = last_update_database_timestamp;
}
uint64_t RecordInfo::getFileSize()
{
    return file_size_;
}
void RecordInfo::setFileSize(uint64_t file_size)
{
    file_size_ = file_size;
}
bool RecordInfo::needUpdateToDatabase(std::chrono::system_clock::time_point timestamp)
{
    // 如果最后更新数据库时间无效，直接返回 true
    if (last_update_database_timestamp_ == std::chrono::system_clock::time_point())
    {
        return true;
    }

    // 检查输入时间戳是否晚于最后更新时间
    return (timestamp > last_update_database_timestamp_);
}
std::string RecordInfo::toString()
{
    return "";
}