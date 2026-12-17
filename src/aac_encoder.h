// AAC-Encoder von FFmpeg (zweite libavcodec, aac.cpp): Gleitkommawerte hinein, Pakete heraus.
// Kennt Resolves Plugin-Schnittstelle nicht (aac_export.cpp).
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

constexpr int kAacFrame = 1024;     // Samples je Paket
constexpr int kAacFrameBits = 6144; // Höchstens so viele Bit je Paket und Kanal

// Die gewünschte Bitrate, höchstens so viel, wie AAC erlaubt (Mono 48 kHz: 288 kbit/s).
inline int64_t aacBitRate(int64_t wanted, int rate, int channels)
{
    return std::min(wanted, int64_t(kAacFrameBits) * channels * rate / kAacFrame);
}

struct AacFfmpeg;

class AacEncoder {
public:
    // Ein fertiges Paket. pts in Samples ab dem ersten Wert: Das erste Paket liegt als Vorlauf bei
    // -kAacFrame. duration ist kAacFrame, im letzten nur der Rest.
    using Output = std::function<bool(const uint8_t *data, size_t size, int64_t pts, int64_t duration)>;

    // Kann die zweite Bibliothek AAC schreiben?
    static bool available();

    AacEncoder() = default;
    ~AacEncoder();
    AacEncoder(const AacEncoder &) = delete;
    AacEncoder &operator=(const AacEncoder &) = delete;

    // 1, 2 oder 6 Kanäle (5.1: L R C LFE Ls Rs). Der Grund eines Fehlschlags steht im Protokoll.
    bool open(int rate, int channels, int64_t bitRate);

    // AudioSpecificConfig, nach open.
    std::vector<uint8_t> config() const;

    // `frames` Werte je Kanal, verschränkt. Gibt jedes volle Paket aus.
    bool write(const float *samples, size_t frames, const Output &output);

    // Ende: Rest ausgeben.
    bool finish(const Output &output);

private:
    bool encode(const float *samples, int frames, const Output &output);
    bool drain(const Output &output);

    const AacFfmpeg *ff_ = nullptr;
    void *context_ = nullptr, *frame_ = nullptr, *packet_ = nullptr;
    int channels_ = 0;
    int64_t pts_ = 0;
    std::vector<float> rest_; // weniger als ein Paket
};
