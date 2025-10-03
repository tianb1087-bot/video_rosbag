#ifndef __RECORD_INFO_H__
#define __RECORD_INFO_H__

#include <iostream>
#include <chrono>

class RecordInfo
{
public:
    RecordInfo(const std::string& id, const std::string& camera, const std::string& file);
    ~RecordInfo();
    std::string                           getId();
    std::string                           getCameraName();
    std::string                           getFileName();
    std::chrono::system_clock::time_point getStartTimestamp();
    void                                  setStartTimestamp(std::chrono::system_clock::time_point start_timestamp);
    std::chrono::system_clock::time_point getStopTimestamp();
    void                                  setStopTimestamp(std::chrono::system_clock::time_point stop_timestamp);
    size_t                                getInterval();
    // RecordStatus getStatus();
    // void setStatus(RecordStatus status);
    size_t                                getFrameCount();
    void                                  addFrameCount();
    std::chrono::system_clock::time_point getLastUpdateDatabaseTimestamp();
    void                                  setLastUpdateDatabaseTimestamp(std::chrono::system_clock::time_point last_update_database_timestamp);
    uint64_t                              getFileSize();
    void                                  setFileSize(uint64_t file_size);
    bool                                  needUpdateToDatabase(std::chrono::system_clock::time_point timestamp);
    std::string                           toString();
    // Json                                  toJson();
    // static RecordInfo                     fromJson(std::string json);

private:
    std::string                           id_;
    std::string                           camera_name_;
    std::string                           file_name_;
    std::chrono::system_clock::time_point start_timestamp_;
    std::chrono::system_clock::time_point stop_timestamp_;
    // RecordStatus                          status_;
    size_t                                frame_count_;
    std::chrono::system_clock::time_point last_update_database_timestamp_;
    uint64_t                              file_size_;
};

#endif // __RECORD_INFO_H__