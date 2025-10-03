#ifndef __MP4_ENCODER_H__
#define __MP4_ENCODER_H__

#include <stdexcept>
#include <string>
#include <vector>

extern "C"
{
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
#include <libavutil/error.h>
}

class MP4Encoder
{
public:
    MP4Encoder();
    MP4Encoder(const MP4Encoder&)            = delete;
    MP4Encoder& operator=(const MP4Encoder&) = delete;

    ~MP4Encoder();

    bool init(const std::string& file_name, int width, int height, int fps, bool is_h265 = false);
    bool encode(const uint8_t* data, uint64_t size);
    void deinit(bool write_trailer);

private:
    AVFormatContext*     fmt_ctx_;
    AVCodecContext*      codec_ctx_;
    AVStream*            stream_;
    std::vector<uint8_t> data_buffer_;
    int                  width_;
    int                  height_;
    int                  fps_;
    bool                 is_h265_;
    int64_t              frame_count_;
};

#endif // __MP4_ENCODER_H__