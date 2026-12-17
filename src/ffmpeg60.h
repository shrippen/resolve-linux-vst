// Was an Resolves FFmpeg 6.0 hängt: Versionsnamen, Codec-Nummern und Offsets in seinen
// Strukturen (ohne FFmpeg-Header, weil Resolve keine mitliefert). Bringt Resolve ein anderes
// FFmpeg, ist das hier nachzuziehen. ALAC und FLAC stehen außerdem im Byte-Muster in sites.cpp
// (findAacSites), das resolve-check prüft, und mit AAC im Assembler in aac_mov.cpp.
#pragma once

#include <cstddef>

// Symbolversionen von libavcodec und libavformat
constexpr const char *kAvcodecVersion = "LIBAVCODEC_60";
constexpr const char *kAvformatVersion = "LIBAVFORMAT_60";

// enum AVCodecID (libavcodec/codec_id.h)
constexpr int kCodecMp2 = 0x15000;
constexpr int kCodecMp3 = 0x15001;
constexpr int kCodecAac = 0x15002;
constexpr int kCodecAc3 = 0x15003;
constexpr int kCodecDts = 0x15004;
constexpr int kCodecFlac = 0x1500c;
constexpr int kCodecAlac = 0x15010;
constexpr int kCodecEac3 = 0x15028;
constexpr int kCodecAacLatm = 0x15031;
constexpr int kCodecOpus = 0x1503c;
constexpr int kInputPadding = 64; // AV_INPUT_BUFFER_PADDING_SIZE

// AVCodecContext in FFmpeg 6.0
constexpr size_t kContextFlags2 = 0x50;
constexpr size_t kContextExtradata = 0x58;
constexpr size_t kContextExtradataSize = 0x60;
constexpr size_t kContextSampleRate = 0x160;
constexpr size_t kContextSampleFormat = 0x168;
constexpr size_t kContextChLayout = 0x390;
constexpr size_t kContextChannels = 0x394; // ch_layout.nb_channels
constexpr int kSampleFloatPlanar = 8;      // AV_SAMPLE_FMT_FLTP
constexpr int kErrorEof = -0x20464f45;     // AVERROR_EOF
constexpr int kOptSearchChildren = 1;  // AV_OPT_SEARCH_CHILDREN
constexpr int kChannelOrderCoded = 1;  // AAC, Option channel_order
constexpr int kFlag2SkipManual = 1 << 29; // AV_CODEC_FLAG2_SKIP_MANUAL

// AVPacket und AVFrame in FFmpeg 6.0
constexpr size_t kPacketPts = 0x08;
constexpr size_t kPacketData = 0x18;
constexpr size_t kPacketSize = 0x20;
constexpr size_t kFrameExtendedData = 0x60;
constexpr size_t kFrameSamples = 0x70;
constexpr size_t kFrameFormat = 0x74;
constexpr size_t kFramePts = 0x88;
constexpr size_t kFrameSampleRate = 0xd0;
constexpr size_t kFrameChLayout = 0x1c0;

// AVFormatContext, AVStream, AVCodecParameters in FFmpeg 6.0 (libavformat 60)
constexpr size_t kFormatNbStreams = 0x2c;
constexpr size_t kFormatStreams = 0x30;
constexpr size_t kStreamCodecpar = 0x10;
constexpr size_t kParType = 0x00;
constexpr size_t kParCodecId = 0x04;
constexpr size_t kParExtradata = 0x10;
constexpr size_t kParExtradataSize = 0x18;
constexpr size_t kParProfile = 0x30;
constexpr size_t kParChannels = 0x70; // veraltet, Ersatz für ch_layout
constexpr size_t kParSampleRate = 0x74;
constexpr size_t kParChLayoutChannels = 0x94;
constexpr int kMediaAudio = 1;
constexpr int kProfileUnknown = -99;
constexpr int kProfileAacLow = 1;
