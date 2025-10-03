#include "mp4_encoder.h"

MP4Encoder::MP4Encoder()
    : fmt_ctx_(nullptr)
    , codec_ctx_(nullptr)
    , stream_(nullptr)
    , width_(0)
    , height_(0)
    , fps_(0)
    , is_h265_(false)
    , frame_count_(0)
{
}

MP4Encoder::~MP4Encoder()
{
    /* 写入文件尾 */
    if (fmt_ctx_)
    {
        av_write_trailer(fmt_ctx_);
    }

    /* 清理资源 */
    if (codec_ctx_)
    {
        avcodec_free_context(&codec_ctx_);
    }
    if (fmt_ctx_ && !(fmt_ctx_->oformat->flags & AVFMT_NOFILE))
    {
        avio_closep(&fmt_ctx_->pb);
    }
    if (fmt_ctx_)
    {
        avformat_free_context(fmt_ctx_);
    }
}

bool MP4Encoder::init(const std::string& file_name, int width, int height, int fps, bool is_h265)
{
    width_   = width;
    height_  = height;
    fps_     = fps;
    is_h265_ = is_h265;

    /* 初始化FFmpeg */
    avformat_alloc_output_context2(&fmt_ctx_, nullptr, nullptr, file_name.c_str());
    if (!fmt_ctx_)
    {
        throw std::runtime_error("Could not create output context");
    }

    /* 查找编码器 */
    const AVCodec* codec = avcodec_find_encoder(is_h265 ? AV_CODEC_ID_HEVC : AV_CODEC_ID_H264);
    if (!codec)
    {
        throw std::runtime_error("Could not find codec");
    }

    stream_ = avformat_new_stream(fmt_ctx_, nullptr);
    if (!stream_)
    {
        throw std::runtime_error("Could not allocate stream");
    }

    codec_ctx_ = avcodec_alloc_context3(codec);
    if (!codec_ctx_)
    {
        throw std::runtime_error("Could not allocate codec context");
    }

    /* 设置编码参数 */
    codec_ctx_->width        = width;
    codec_ctx_->height       = height;
    codec_ctx_->time_base    = {1, fps};
    codec_ctx_->framerate    = {fps, 1};
    codec_ctx_->pix_fmt      = AV_PIX_FMT_YUV420P;
    codec_ctx_->bit_rate     = 400000;
    codec_ctx_->gop_size     = 10;
    codec_ctx_->max_b_frames = 1;

    if (fmt_ctx_->oformat->flags & AVFMT_GLOBALHEADER)
    {
        codec_ctx_->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }

    /* 打开编码器 */
    if (avcodec_open2(codec_ctx_, codec, nullptr) < 0)
    {
        throw std::runtime_error("Could not open codec");
    }

    /* 将编码参数复制到流 */
    avcodec_parameters_from_context(stream_->codecpar, codec_ctx_);
    stream_->time_base = codec_ctx_->time_base;

    /* 打开输出文件 */
    if (!(fmt_ctx_->oformat->flags & AVFMT_NOFILE))
    {
        if (avio_open(&fmt_ctx_->pb, file_name.c_str(), AVIO_FLAG_WRITE) < 0)
        {
            this->deinit(false);
            throw std::runtime_error("Could not open output file");
        }
    }

    /* 写入文件头 */
    if (avformat_write_header(fmt_ctx_, nullptr) < 0)
    {
        throw std::runtime_error("Error occurred while writing file header");
    }

    /* 分配数据缓冲区 */
    data_buffer_.resize(width * height * 3); // 足够大的缓冲区

    return true;
}

bool MP4Encoder::encode(const uint8_t* data, uint64_t size)
{
    AVPacket* pkt = av_packet_alloc();
    if (!pkt)
    {
        // throw std::runtime_error("Could not allocate packet");
        return false;
    }

    /* 设置数据 */
    pkt->data = const_cast<uint8_t*>(data);
    pkt->size = static_cast<int>(size);

    /* 设置关键帧标志（简单假设第一个是关键帧）*/
    pkt->flags |= (frame_count_ == 0) ? AV_PKT_FLAG_KEY : 0;
    pkt->pts = pkt->dts = frame_count_ * (stream_->time_base.den / fps_);
    frame_count_++;

    /* 写入包 */
    if (av_interleaved_write_frame(fmt_ctx_, pkt) < 0)
    {
        av_packet_free(&pkt);
        // throw std::runtime_error("Error writing frame");
        return false;
    }

    av_packet_free(&pkt);

    return true;
}

void MP4Encoder::deinit(bool write_trailer)
{
    if (fmt_ctx_ != nullptr)
    {
        if (write_trailer)
        {
            av_write_trailer(fmt_ctx_);
        }

        avio_close(fmt_ctx_->pb);
        avformat_free_context(fmt_ctx_);
        fmt_ctx_ = nullptr;
    }
}