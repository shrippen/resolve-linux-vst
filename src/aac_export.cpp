// AAC beim Rendern ohne fremdes Plugin.
//
// Resolve schreibt unter Linux kein AAC, nimmt aber Encoder als Export-Plugins aus
// /opt/resolve/IOPlugins (dvcp.h). Diese Bibliothek ist selbst so ein Plugin: Sie zeigt Resolve in
// der Liste des Ordners ein Bündel, das es auf der Platte nicht gibt, und gibt beim Laden sich
// selbst heraus. /opt bleibt unverändert, andere Plugins darin werden wie bisher geladen.
//
//   opendir, readdir ──► ein Eintrag mehr: resolve_linux_vst_aac.dvcp.bundle
//   __xstat          ──► das Bündel ist ein Ordner
//   dlopen           ──► diese Bibliothek; Resolve ruft dann pluginInit
//
// Umgeleitet sind nur die Aufrufe aus Resolves Programm (replaceImport), nicht die anderer
// Bibliotheken. Kodiert wird mit FFmpeg (aac_encoder.cpp).

#include <dirent.h>
#include <dlfcn.h>
#include <sys/stat.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "aac_encoder.h"
#include "aac_export_path.h"
#include "aac_export_pcm.h"
#include "dvcp.h"
#include "log.h"
#include "patch.h"
#include "sites.h"
#include "process.h"

namespace {

constexpr uint8_t kPluginUuid[16] = {0x3e, 0x0b, 0x8a, 0x51, 0x7d, 0x2c, 0x4e, 0x1f, 0x9a, 0x64, 0xc1, 0x57, 0x20, 0xee, 0x4b, 0x93};
constexpr uint8_t kCodecUuid[16] = {0xb7, 0x15, 0xd4, 0x6e, 0x08, 0xf3, 0x47, 0xa9, 0x8c, 0x3d, 0x5b, 0x92, 0xe6, 0x7a, 0x11, 0xc8};
constexpr const char *kPluginName = "resolve-linux-vst";
constexpr const char *kCodecName = "AAC";
constexpr uint32_t kFourccAac = 0x61616320;
constexpr uint32_t kFourccEsds = 0x65736473;

constexpr const char *kBitRateKey = "resolve_linux_vst_aac_kbps";
constexpr int32_t kBitRateMin = 64, kBitRateMax = 512, kBitRateStep = 32, kBitRateDefault = 256;

DvcpHandler gHost;

// Eigenschaften lesen und schreiben.
void setString(void *props, const char *name, const std::string &value)
{
    gHost(kDvcpPropSet, props, name, int(kDvcpString), value.data(), int(value.size()));
}

void setUint32(void *props, const char *name, uint32_t value)
{
    gHost(kDvcpPropSet, props, name, int(kDvcpUint32), &value, 1);
}

void setInt32(void *props, const char *name, int32_t value)
{
    gHost(kDvcpPropSet, props, name, int(kDvcpInt32), &value, 1);
}

void setInt64(void *props, const char *name, int64_t value)
{
    gHost(kDvcpPropSet, props, name, int(kDvcpInt64), &value, 1);
}

template <typename T>
T getNumber(void *props, const char *name, DvcpType wanted, T fallback)
{
    int type = 0, count = 0;
    const void *value = nullptr;
    if (gHost(kDvcpPropGet, props, name, &type, &value, &count) != kDvcpOk || type != wanted || !value || count < 1) {
        return fallback;
    }
    T out;
    memcpy(&out, value, sizeof out);
    return out;
}

// Ein Objekt des Hosts, das hier entsteht und hier endet.
class HostObject {
public:
    explicit HostObject(const uint8_t *uuid)
    {
        if (gHost(kDvcpCreate, uuid, &object_) != kDvcpOk) {
            object_ = nullptr;
        }
    }
    ~HostObject()
    {
        int count = 0;
        if (object_) {
            gHost(kDvcpRelease, object_, &count);
        }
    }
    HostObject(const HostObject &) = delete;
    HostObject &operator=(const HostObject &) = delete;
    void *get() const { return object_; }

private:
    void *object_ = nullptr;
};

// Ein Encoder je Tonspur. Resolve zählt die Verweise über kDvcpRetain und kDvcpRelease.
class ExportCodec {
public:
    int retain() { return ++references_; }
    int release()
    {
        const int left = --references_;
        if (left == 0) {
            delete this;
        }
        return left;
    }

    int setCallback(void *callback)
    {
        int count = 0;
        gHost(kDvcpRetain, callback, &count);
        releaseCallback();
        callback_ = callback;
        return kDvcpOk;
    }

    int open(void *props)
    {
        rate_ = int(getNumber<uint32_t>(props, "samplingRate", kDvcpUint32, 0));
        channels_ = int(getNumber<uint32_t>(props, "numChannels", kDvcpUint32, 0));
        const uint32_t bits = getNumber<uint32_t>(props, "bitDepth", kDvcpUint32, 0);
        const int64_t wanted = int64_t(getNumber<int32_t>(props, kBitRateKey, kDvcpInt32, kBitRateDefault)) * 1000;
        const int64_t bitRate = aacBitRate(wanted, rate_, channels_);
        isFloat_ = getNumber<uint8_t>(props, "isFloat", kDvcpUint8, 0) != 0;
        bytes_ = int(bits / 8);
        if (bytes_ < 2 || bytes_ > 4 || (isFloat_ && bytes_ != 4)) {
            logMessage("AAC-Export: %u Bit nicht möglich", bits);
            return kDvcpUnsupported;
        }
        if (!encoder_.open(rate_, channels_, bitRate)) {
            return kDvcpUnsupported;
        }
        const std::vector<uint8_t> config = encoder_.config();
        gHost(kDvcpPropSet, props, "magicCookie", int(kDvcpUint8), config.data(), int(config.size()));
        setUint32(props, "magicCookieType", kFourccEsds);
        setUint32(props, "bitRate", uint32_t(bitRate));
        return kDvcpOk;
    }

    int process(void *buffer)
    {
        const auto output = [this](const uint8_t *data, size_t size, int64_t pts, int64_t duration) {
            return send(data, size, pts, duration);
        };
        if (!buffer) { // Ende; Resolve fragt danach noch einmal und will auch dann kDvcpOk
            if (finished_) {
                return kDvcpOk;
            }
            finished_ = true;
            return encoder_.finish(output) ? kDvcpOk : kDvcpFail;
        }
        uint8_t *data = nullptr;
        size_t size = 0;
        if (gHost(kDvcpBufferLock, buffer, &data, &size) != kDvcpOk) {
            return kDvcpFail;
        }
        if (first_ < 0) {
            first_ = getNumber<int64_t>(buffer, "pts", kDvcpInt64, 0);
        }
        const size_t values = size / size_t(bytes_);
        samples_.resize(values);
        for (size_t i = 0; i < values; ++i) {
            samples_[i] = pcmToFloat(data + i * size_t(bytes_), bytes_, isFloat_);
        }
        const bool ok = encoder_.write(samples_.data(), values / size_t(channels_), output);
        gHost(kDvcpBufferUnlock, buffer);
        return ok ? kDvcpOk : kDvcpFail;
    }

private:
    ~ExportCodec() { releaseCallback(); }

    void releaseCallback()
    {
        int count = 0;
        if (callback_) {
            gHost(kDvcpRelease, callback_, &count);
        }
        callback_ = nullptr;
    }

    bool send(const uint8_t *data, size_t size, int64_t pts, int64_t duration)
    {
        HostObject packet(kDvcpBufferUuid);
        uint8_t *out = nullptr;
        size_t room = 0;
        if (!callback_ || !packet.get() || gHost(kDvcpBufferResize, packet.get(), size) != kDvcpOk
            || gHost(kDvcpBufferLock, packet.get(), &out, &room) != kDvcpOk || room < size) {
            return false;
        }
        memcpy(out, data, size);
        gHost(kDvcpBufferUnlock, packet.get());
        const uint8_t key = 1;
        gHost(kDvcpPropSet, packet.get(), "isKeyFrame", int(kDvcpUint8), &key, 1);
        setInt64(packet.get(), "pts", first_ + pts);
        setInt64(packet.get(), "dts", first_ + pts);
        setInt64(packet.get(), "duration", duration);
        return gHost(kDvcpCodecData, callback_, packet.get()) == kDvcpOk;
    }

    std::atomic<int> references_{1};
    void *callback_ = nullptr;
    AacEncoder encoder_;
    std::vector<float> samples_;
    int rate_ = 0, channels_ = 0, bytes_ = 0;
    bool isFloat_ = false, finished_ = false;
    int64_t first_ = -1; // Zeit des ersten Samples
};

int listCodecs(void *list)
{
    HostObject codec(kDvcpPropertiesUuid);
    void *props = codec.get();
    if (!props) {
        return kDvcpAlloc;
    }
    gHost(kDvcpPropSet, props, "uuid", int(kDvcpUint8), kCodecUuid, 16);
    setString(props, "name", kCodecName);
    setUint32(props, "4cc", kFourccAac);
    setUint32(props, "mediaType", kDvcpMediaAudio);
    setUint32(props, "codecDirection", kDvcpEncode);
    const uint32_t depths[] = {24, 16}; // der erste ist die Vorgabe
    gHost(kDvcpPropSet, props, "bitDepth", int(kDvcpUint32), depths, 2);
    const uint32_t rates[] = {44100, 48000, 96000};
    gHost(kDvcpPropSet, props, "samplingRate", int(kDvcpUint32), rates, 3);
    setString(props, "codecContainers", std::string("mp4\0mov", 7));
    return gHost(kDvcpListAppend, list, props);
}

// Einstellungen im Deliver-Fenster: die Bitrate.
int listSettings(void *values, void *list)
{
    HostObject slider(kDvcpPropertiesUuid);
    void *props = slider.get();
    if (!props) {
        return kDvcpAlloc;
    }
    setString(props, "name", kBitRateKey);
    setUint32(props, "uiType", kDvcpSlider);
    setInt32(props, "uiValue", getNumber<int32_t>(values, kBitRateKey, kDvcpInt32, kBitRateDefault));
    setInt32(props, "uiMinValue", kBitRateMin);
    setInt32(props, "uiMaxValue", kBitRateMax);
    setInt32(props, "uiDefaultValue", kBitRateDefault);
    setInt32(props, "uiStep", kBitRateStep);
    setString(props, "uiLabel", "Bit Rate");
    setString(props, "uiSuffix", "kb/s");
    return gHost(kDvcpListAppend, list, props);
}

int handleCodec(unsigned message, ExportCodec *codec, va_list args)
{
    switch (message) {
    case kDvcpRetain:
        *va_arg(args, int *) = codec->retain();
        return kDvcpOk;
    case kDvcpRelease:
        *va_arg(args, int *) = codec->release();
        return kDvcpOk;
    case kDvcpCodecInit:
    case kDvcpCodecFlush:
        return kDvcpOk;
    case kDvcpCodecOpen:
        return codec->open(va_arg(args, void *));
    case kDvcpCodecSetCallback:
        return codec->setCallback(va_arg(args, void *));
    case kDvcpCodecData:
        return codec->process(va_arg(args, void *));
    case kDvcpCodecAccepts:
        va_arg(args, int64_t);
        *va_arg(args, uint8_t *) = 1;
        return kDvcpOk;
    case kDvcpCodecNextPass:
        *va_arg(args, uint8_t *) = 0;
        return kDvcpOk;
    default:
        return kDvcpUnsupported;
    }
}

int handlePlugin(unsigned message, va_list args)
{
    switch (message) {
    case kDvcpStart:
    case kDvcpTerminate:
    case kDvcpListContainers:
        return kDvcpOk;
    case kDvcpGetInfo: {
        void *props = va_arg(args, void *);
        gHost(kDvcpPropSet, props, "uuid", int(kDvcpUint8), kPluginUuid, 16);
        setString(props, "name", kPluginName);
        return kDvcpOk;
    }
    case kDvcpListCodecs:
        return listCodecs(va_arg(args, void *));
    case kDvcpCodecSettings: {
        const uint8_t *uuid = va_arg(args, const uint8_t *);
        void *values = va_arg(args, void *);
        return memcmp(uuid, kCodecUuid, 16) == 0 ? listSettings(values, va_arg(args, void *)) : int(kDvcpNoCodec);
    }
    case kDvcpCreate: {
        const uint8_t *uuid = va_arg(args, const uint8_t *);
        void **object = va_arg(args, void **);
        if (memcmp(uuid, kCodecUuid, 16) != 0) {
            return kDvcpUnsupported;
        }
        *object = new ExportCodec;
        return kDvcpOk;
    }
    default: {
        auto *codec = static_cast<ExportCodec *>(va_arg(args, void *));
        return codec ? handleCodec(message, codec, args) : int(kDvcpBadParam);
    }
    }
}

int handleMessage(unsigned message, ...)
{
    va_list args;
    va_start(args, message);
    const int result = handlePlugin(message, args);
    va_end(args);
    return result;
}

// Der Ordner, dessen Liste noch den eigenen Eintrag bekommt.
std::atomic<DIR *> gPending{nullptr};

DIR *openDir(const char *path)
{
    DIR *dir = opendir(path);
    if (!path || !isPluginFolder(path) || !AacEncoder::available()) {
        return dir;
    }
    if (!dir) {
        dir = opendir(libraryDir().c_str()); // kein IOPlugins: ein Ordner ohne Bündel an seiner Stelle
    }
    gPending = dir;
    return dir;
}

// Füllt den eigenen Eintrag, wenn er für `dir` noch aussteht.
bool ownEntry(DIR *dir, dirent *entry)
{
    if (!dir || !gPending.compare_exchange_strong(dir, nullptr)) {
        return false;
    }
    memset(entry, 0, sizeof *entry);
    entry->d_ino = 1;
    entry->d_reclen = sizeof *entry;
    entry->d_type = DT_DIR;
    strcpy(entry->d_name, kBundleName);
    return true;
}

dirent *readDir(DIR *dir)
{
    static thread_local dirent entry;
    return ownEntry(dir, &entry) ? &entry : readdir(dir);
}

extern "C" int __xstat(int, const char *, struct stat *);

int statFile(int version, const char *path, struct stat *st)
{
    if (path && insideBundle(path)) {
        return stat(libraryDir().c_str(), st);
    }
    return __xstat(version, path, st);
}

void *openLibrary(const char *path, int flags)
{
    Dl_info self;
    if (path && insideBundle(path) && dladdr(reinterpret_cast<void *>(&openLibrary), &self)) {
        path = self.dli_fname;
    }
    return dlopen(path, flags);
}

__attribute__((constructor)) void offerExport()
{
    if (!isResolveMain() || switchedOff("RESOLVE_LINUX_VST_AAC")) {
        return;
    }
    // Ersatz je Name aus kAacImports, über den Namen zugeordnet: resolve-check prüft dieselbe Liste.
    struct Swap {
        const char *name;
        void *with;
    };
    const Swap swaps[] = {{kImpDlopen, reinterpret_cast<void *>(&openLibrary)},
                          {kImpStat, reinterpret_cast<void *>(&statFile)},
                          {kImpReaddir, reinterpret_cast<void *>(&readDir)},
                          {kImpOpendir, reinterpret_cast<void *>(&openDir)}};
    static_assert(std::size(swaps) == std::size(kAacImports), "one replacement per name in kAacImports");
    bool ok = true;
    for (size_t i = 0; ok && i < std::size(kAacImports); ++i) {
        const Swap *swap = std::find_if(std::begin(swaps), std::end(swaps), [&](const Swap &each) {
            return std::strcmp(each.name, kAacImports[i]) == 0;
        });
        ok = swap != std::end(swaps) && replaceImport(swap->name, swap->with);
    }
    if (!ok) {
        logMessage("AAC-Export: Resolve bindet die Dateifunktionen anders ein, kein AAC beim Rendern");
    }
}

} // namespace

// Eingang für Resolve, gefunden über dlsym in der Bibliothek, die openLibrary liefert.
extern "C" __attribute__((visibility("default"), used)) int pluginInit(const DvcpContext *host, DvcpContext *plugin)
{
    if (!host || !plugin || host->version < kDvcpVersion) {
        return kDvcpBadVersion;
    }
    gHost = host->handle;
    plugin->version = kDvcpVersion;
    plugin->handle = handleMessage;
    logMessage("AAC-Export: als Export-Plugin geladen");
    return kDvcpOk;
}
