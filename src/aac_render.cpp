// Rendern als MP4/MOV/MKV mit AAC aus einem Encoder-Plugin (IO-Plugin, z. B. FDK-AAC): Resolve
// schreibt über seine libavformat 60, gibt der Spur aber keine extradata mit, obwohl das Plugin
// die AudioSpecificConfig als Magic Cookie liefert. Der mov-Muxer schreibt dann ein esds ohne
// DecoderSpecificInfo; ffprobe zeigt profile=-1, Browser spielen den Ton nicht ab (ihnen fehlt
// mp4a.40.2). Darum vor avformat_write_header: AAC-Spuren ohne extradata bekommen die
// AudioSpecificConfig für AAC-LC aus Abtastrate und Kanälen (wie sie FDK-AAC selbst liefert).

#include <dlfcn.h>

#include <cstdint>
#include <cstring>
#include <mutex>

#include "aac_config.h"
#include "ffmpeg60.h"
#include "log.h"
#include "process.h"

#define EXPORT extern "C" __attribute__((visibility("default"), used))

namespace {

template <typename T>
T &field(void *base, size_t offset)
{
    return *reinterpret_cast<T *>(static_cast<uint8_t *>(base) + offset);
}

void addAacConfig(void *format)
{
    const unsigned n = field<unsigned>(format, kFormatNbStreams);
    void **streams = field<void **>(format, kFormatStreams);
    for (unsigned i = 0; i < n && streams; ++i) {
        void *par = field<void *>(streams[i], kStreamCodecpar);
        if (!par || field<int>(par, kParType) != kMediaAudio || field<int>(par, kParCodecId) != kCodecAac
            || field<int>(par, kParExtradataSize) > 0)
            continue;
        const int profile = field<int>(par, kParProfile);
        const int rate = field<int>(par, kParSampleRate);
        int channels = field<int>(par, kParChLayoutChannels);
        if (channels <= 0)
            channels = field<int>(par, kParChannels);
        uint8_t asc[2];
        if ((profile != kProfileUnknown && profile != kProfileAacLow) || !aacLcConfig(rate, channels, asc)) {
            logMessage("AAC: Spur %u ohne AudioSpecificConfig, nicht ergänzt (Profil %d, %d Hz, %d Kanäle)", i,
                       profile, rate, channels);
            continue;
        }
        using Alloc = void *(*)(size_t);
        static auto avMallocz = reinterpret_cast<Alloc>(dlsym(RTLD_DEFAULT, "av_mallocz"));
        void *p = avMallocz ? avMallocz(sizeof asc + kInputPadding) : nullptr;
        if (!p)
            continue;
        memcpy(p, asc, sizeof asc);
        field<void *>(par, kParExtradata) = p;
        field<int>(par, kParExtradataSize) = sizeof asc;
        field<int>(par, kParProfile) = kProfileAacLow;
        logMessage("AAC: Spur %u ohne AudioSpecificConfig, ergänzt: %02x%02x (AAC-LC, %d Hz, %d Kanäle)", i, asc[0],
                   asc[1], rate, channels);
    }
}

} // namespace

EXPORT int avformat_write_header(void *format, void **options)
{
    using F = int (*)(void *, void **);
    static auto real = reinterpret_cast<F>(dlvsym(RTLD_NEXT, "avformat_write_header", kAvformatVersion));
    if (!real) { // anderes FFmpeg: Aufbau unbekannt, nichts anfassen
        static std::once_flag logged;
        if (isResolveMain())
            std::call_once(logged, [] {
                logMessage("AAC: libavformat ist nicht Version 60, AudioSpecificConfig beim Rendern nicht ergänzt; resolve-linux-vst check");
            });
        return reinterpret_cast<F>(dlsym(RTLD_NEXT, "avformat_write_header"))(format, options);
    }
    if (format)
        addAacConfig(format);
    return real(format, options);
}
