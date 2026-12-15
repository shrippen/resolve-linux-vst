// AAC-Decoder für Resolve unter Linux.
//
// Resolve bringt FFmpeg 6.0 mit (libavcodec.so.60), gebaut mit --disable-decoder='aac*' und
// --disable-parser='aac*'; Audio in MP4/MOV/M4A mit AAC bleibt darum stumm. Die Bibliothek ist
// außerdem von Blackmagic erweitert (AVS3-Audio, von Resolves libavformat benutzt), lässt sich
// also nicht gegen ein eigenes FFmpeg 6.0 tauschen.
//
// Stattdessen lädt der Lader eine zweite, schlanke libavcodec 6.0 mit nur dem AAC-Decoder
// (make aac, liegt in ffmpeg-aac/ neben libresolve-linux-vst.so) mit RTLD_LOCAL: Sie nutzt Resolves
// libavutil.so.58, ihre Symbole bleiben unsichtbar (FFmpeg linkt mit -Bsymbolic). Die
// Funktionen hier ersetzen avcodec_find_decoder, avcodec_find_decoder_by_name und
// av_parser_init (Resolve und libavformat rufen sie über die PLT): Findet Resolves libavcodec
// nichts und geht es um AAC, kommt der Decoder bzw. Parser aus der zweiten Bibliothek.
// Resolves libavcodec betreibt ihn dann wie einen eigenen; beide sind dieselbe Version, die
// internen Strukturen passen.
//
// Der Weg von MP4/MOV dorthin steht in aac_mov.cpp, das Rendern in aac_render.cpp.

#include "aac.h"

#include <dlfcn.h>

#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>

#include "ffmpeg60.h"
#include "log.h"

#define EXPORT extern "C" __attribute__((visibility("default"), used))

namespace {

bool isAac(int id)
{
    return id == kCodecAac || id == kCodecAacLatm;
}

bool isAacName(const char *name)
{
    return name && (strcmp(name, "aac") == 0 || strcmp(name, "aac_fixed") == 0 || strcmp(name, "aac_latm") == 0);
}

// Resolves Funktion. Nur Version 60: Andere Programme, die LD_PRELOAD erben und ein anderes
// FFmpeg benutzen, bekommen ihre eigene Funktion und keinen AAC-Decoder von hier.
template <typename F>
F realFunction(const char *name, bool *isFfmpeg60)
{
    if (void *f = dlvsym(RTLD_NEXT, name, kAvcodecVersion)) {
        *isFfmpeg60 = true;
        return reinterpret_cast<F>(f);
    }
    *isFfmpeg60 = false;
    return reinterpret_cast<F>(dlsym(RTLD_NEXT, name));
}

std::string ownDirectory()
{
    Dl_info info{};
    if (!dladdr(reinterpret_cast<void *>(&ownDirectory), &info) || !info.dli_fname)
        return {};
    std::string path = info.dli_fname;
    size_t slash = path.rfind('/');
    return slash == std::string::npos ? std::string(".") : path.substr(0, slash);
}

} // namespace

// Die zweite libavcodec, einmal geladen. RESOLVE_LINUX_VST_AAC: Pfad zur Bibliothek, 0 = aus.
void *aacLibrary()
{
    static void *handle = nullptr;
    static std::once_flag once;
    std::call_once(once, [] {
        std::string path;
        if (const char *env = getenv("RESOLVE_LINUX_VST_AAC"); env && *env) {
            if (strcmp(env, "0") == 0) {
                logMessage("AAC: abgeschaltet (RESOLVE_LINUX_VST_AAC=0)");
                return;
            }
            path = env;
        } else {
            path = ownDirectory() + "/ffmpeg-aac/libavcodec.so.60";
        }
        handle = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (handle)
            logMessage("AAC: Decoder aus %s", path.c_str());
        else
            logMessage("AAC: kein Decoder (%s; make aac?)", dlerror());
    });
    return handle;
}

namespace {

template <typename F>
F aacFunction(const char *name)
{
    void *lib = aacLibrary();
    return lib ? reinterpret_cast<F>(dlsym(lib, name)) : nullptr;
}

} // namespace

EXPORT const void *avcodec_find_decoder(int id)
{
    using F = const void *(*)(int);
    static bool isFfmpeg60 = false;
    static F real = realFunction<F>("avcodec_find_decoder", &isFfmpeg60);
    const void *codec = real ? real(id) : nullptr;
    if (!codec && isFfmpeg60 && isAac(id))
        if (static F own = aacFunction<F>("avcodec_find_decoder"); own)
            codec = own(id);
    return codec;
}

EXPORT const void *avcodec_find_decoder_by_name(const char *name)
{
    using F = const void *(*)(const char *);
    static bool isFfmpeg60 = false;
    static F real = realFunction<F>("avcodec_find_decoder_by_name", &isFfmpeg60);
    const void *codec = real ? real(name) : nullptr;
    if (!codec && isFfmpeg60 && isAacName(name))
        if (static F own = aacFunction<F>("avcodec_find_decoder_by_name"); own)
            codec = own(name);
    return codec;
}

// Der Parser-Kontext kommt ganz aus der zweiten Bibliothek; av_parser_parse2 und
// av_parser_close in Resolves libavcodec rufen nur seine Funktionen auf und geben den
// Speicher mit av_free frei (libavutil, für beide dieselbe).
EXPORT void *av_parser_init(int id)
{
    using F = void *(*)(int);
    static bool isFfmpeg60 = false;
    static F real = realFunction<F>("av_parser_init", &isFfmpeg60);
    void *parser = real ? real(id) : nullptr;
    if (!parser && isFfmpeg60 && isAac(id))
        if (static F own = aacFunction<F>("av_parser_init"); own)
            parser = own(id);
    return parser;
}
