#include "aac_encoder.h"

#include <dlfcn.h>

#include <algorithm>
#include <cerrno>
#include <cstring>

#include "aac.h"
#include "ffmpeg60.h"
#include "log.h"

namespace {

template <typename T>
T &field(void *base, size_t offset)
{
    return *reinterpret_cast<T *>(static_cast<uint8_t *>(base) + offset);
}

} // namespace

// avcodec_* aus der zweiten Bibliothek, der Rest aus Resolves libavutil (für beide dieselbe).
struct AacFfmpeg {
    const void *(*findEncoder)(int);
    void *(*allocContext)(const void *);
    void (*freeContext)(void **);
    int (*open)(void *, const void *, void **);
    int (*send)(void *, const void *);
    int (*receive)(void *, void *);
    void *(*allocPacket)();
    void (*freePacket)(void **);
    void (*unrefPacket)(void *);
    void *(*allocFrame)();
    void (*freeFrame)(void **);
    void (*unrefFrame)(void *);
    int (*getBuffer)(void *, int);
    int (*copyLayout)(void *, const void *);
    int (*setInt)(void *, const char *, int64_t, int);
    int (*set)(void *, const char *, const char *, int);
    const void *codec = nullptr;

    AacFfmpeg()
    {
        void *lib = aacLibrary();
        if (!lib) {
            return;
        }
        // Jeder Name mit dem Feld, in das seine Adresse kommt.
        const struct {
            const char *name;
            void *to;
        } functions[] = {
            {"avcodec_find_encoder", &findEncoder},
            {"avcodec_alloc_context3", &allocContext},
            {"avcodec_free_context", &freeContext},
            {"avcodec_open2", &open},
            {"avcodec_send_frame", &send},
            {"avcodec_receive_packet", &receive},
            {"av_packet_alloc", &allocPacket},
            {"av_packet_free", &freePacket},
            {"av_packet_unref", &unrefPacket},
            {"av_frame_alloc", &allocFrame},
            {"av_frame_free", &freeFrame},
            {"av_frame_unref", &unrefFrame},
            {"av_frame_get_buffer", &getBuffer},
            {"av_channel_layout_copy", &copyLayout},
            {"av_opt_set_int", &setInt},
            {"av_opt_set", &set},
        };
        for (const auto &f : functions) {
            void *address = dlsym(lib, f.name);
            if (!address) {
                logMessage("AAC-Export: %s fehlt", f.name);
                return;
            }
            memcpy(f.to, &address, sizeof address);
        }
        codec = findEncoder(kCodecAac);
        if (!codec) {
            logMessage("AAC-Export: Die libavcodec hat keinen AAC-Encoder, also kein AAC beim Rendern (make aac baut eine)");
        }
    }
};

namespace {

const AacFfmpeg &ffmpeg()
{
    static const AacFfmpeg functions;
    return functions;
}

const char *layoutName(int channels)
{
    return channels == 1 ? "mono" : channels == 2 ? "stereo" : channels == 6 ? "5.1" : nullptr;
}

} // namespace

bool AacEncoder::available()
{
    return ffmpeg().codec != nullptr;
}

AacEncoder::~AacEncoder()
{
    if (ff_) {
        ff_->freeFrame(&frame_);
        ff_->freePacket(&packet_);
        ff_->freeContext(&context_);
    }
}

bool AacEncoder::open(int rate, int channels, int64_t bitRate)
{
    const char *layout = layoutName(channels);
    if (!available() || context_ || !layout) {
        logMessage("AAC-Export: %d Kanäle nicht möglich (nur Mono, Stereo, 5.1)", channels);
        return false;
    }
    ff_ = &ffmpeg();
    channels_ = channels;
    context_ = ff_->allocContext(ff_->codec);
    frame_ = ff_->allocFrame();
    packet_ = ff_->allocPacket();
    if (!context_ || !frame_ || !packet_) {
        return false;
    }
    field<int>(context_, kContextSampleFormat) = kSampleFloatPlanar;
    const bool set = ff_->set(context_, "ch_layout", layout, 0) >= 0 && ff_->setInt(context_, "ar", rate, 0) >= 0
                     && ff_->setInt(context_, "b", bitRate, 0) >= 0 && ff_->set(context_, "flags", "+global_header", 0) >= 0;
    const int result = set ? ff_->open(context_, ff_->codec, nullptr) : -1;
    if (result < 0) {
        logMessage("AAC-Export: Encoder lehnt %d Hz, %s, %lld Bit/s ab (%d)", rate, layout, (long long)bitRate, result);
        return false;
    }
    logMessage("AAC-Export: %d Hz, %s, %lld kbit/s", rate, layout, (long long)bitRate / 1000);
    return true;
}

std::vector<uint8_t> AacEncoder::config() const
{
    const auto *data = field<const uint8_t *>(context_, kContextExtradata);
    return data ? std::vector<uint8_t>(data, data + field<int>(context_, kContextExtradataSize)) : std::vector<uint8_t>();
}

bool AacEncoder::write(const float *samples, size_t frames, const Output &output)
{
    rest_.insert(rest_.end(), samples, samples + frames * channels_);
    const size_t step = size_t(kAacFrame) * channels_;
    size_t done = 0;
    bool ok = true;
    for (; ok && rest_.size() - done >= step; done += step) {
        ok = encode(rest_.data() + done, kAacFrame, output);
    }
    rest_.erase(rest_.begin(), rest_.begin() + done);
    return ok;
}

bool AacEncoder::finish(const Output &output)
{
    const int frames = int(rest_.size() / channels_);
    if (frames > 0 && !encode(rest_.data(), frames, output)) {
        return false;
    }
    rest_.clear();
    return ff_->send(context_, nullptr) >= 0 && drain(output);
}

bool AacEncoder::encode(const float *samples, int frames, const Output &output)
{
    ff_->unrefFrame(frame_);
    field<int>(frame_, kFrameSamples) = frames;
    field<int>(frame_, kFrameFormat) = kSampleFloatPlanar;
    field<int>(frame_, kFrameSampleRate) = field<int>(context_, kContextSampleRate);
    field<int64_t>(frame_, kFramePts) = pts_;
    if (ff_->copyLayout(&field<uint8_t>(frame_, kFrameChLayout), &field<uint8_t>(context_, kContextChLayout)) < 0
        || ff_->getBuffer(frame_, 0) < 0) {
        return false;
    }
    float **planes = field<float **>(frame_, kFrameExtendedData);
    for (int c = 0; c < channels_; ++c) {
        for (int i = 0; i < frames; ++i) {
            planes[c][i] = samples[i * channels_ + c];
        }
    }
    pts_ += frames;
    return ff_->send(context_, frame_) >= 0 && drain(output);
}

bool AacEncoder::drain(const Output &output)
{
    for (;;) {
        const int result = ff_->receive(context_, packet_);
        if (result == -EAGAIN || result == kErrorEof) {
            return true;
        }
        if (result < 0) {
            logMessage("AAC-Export: Encoder meldet %d", result);
            return false;
        }
        const int64_t pts = field<int64_t>(packet_, kPacketPts);
        const int64_t left = pts_ - pts; // pts_: Ende des bisher Geschriebenen
        const bool ok = left <= 0
                        || output(field<const uint8_t *>(packet_, kPacketData), size_t(field<int>(packet_, kPacketSize)), pts,
                                  std::min<int64_t>(left, kAacFrame));
        ff_->unrefPacket(packet_);
        if (!ok) {
            return false;
        }
    }
}
