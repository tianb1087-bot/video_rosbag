#ifndef __COMMON_TYPE_H__
#define __COMMON_TYPE_H__

#include <iostream>

enum CodecType : uint8_t
{
    H264,
    H265
};

enum FrameType : uint8_t
{
    I,
    P
};

enum CameraViewDirection : uint8_t
{
    FRONT,
    LEFT,
    RIGHT,
    REAR
};

enum StreamType : uint8_t
{
    MAIN,
    SEC
};

#endif // __COMMON_TYPE_H__