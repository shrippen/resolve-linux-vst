// Ton in MKV/WebM: AAC, AC-3, E-AC-3, Opus, DTS, MP2 und ALAC.
//
// Resolves MKV-Leser kennt als Tonspur nur MP3, AC-3, PCM und FLAC; jede andere CodecID
// überspringt er (A_AAC ausdrücklich), der Clip kommt ohne Ton. AC-3 läuft dort über dieselbe
// FFmpeg-Decoderklasse wie bei MP4/MOV (aac_mov.cpp) und setzt nur eines voraus: gleich viele
// Samples in jedem Paket. Das gilt auch für die Formate in sound_rule.h. Sie gehen darum den Weg
// von AC-3, an diesen Stellen berichtigt:
//
//   CodecID der Spur ──► resolveVstMkvId     eigenes Format? dann Zweig für AC-3
//   erstes Paket     ──► parsePacket         Kanäle, Rate, Samples je Paket: statt aus dem
//                                            AC-3-Kopf aus einem Probelauf des FFmpeg-Decoders
//   Paketnummer      ──► lookupPacket        Spuren, die nicht bei 0 beginnen
//   Beschreibung     ──► describeSource      eigener FourCC → Decoder (Tabelle in aac_mov.cpp)
//   Zusatzdaten      ──► sourceExtension     CodecPrivate der Spur
//   Samples          ──► readSamples         Stille, bevor die Spur beginnt
//   Sprung           ──► resolveVstPreroll   genug Pakete früher beginnen
//   Anzeige          ──► trackInfo           Name des Formats
//
// Zwei Fehler von Resolve trafen auch AC-3 selbst: Es las die Gleitkommawerte des Decoders als
// Ganzzahlen (Ton verzerrt; parsePacket nennt jetzt die richtige Art), und ein Paket, das wegen
// des Codec-Vorlaufs vor 0 beginnt, galt durch einen Vergleich ohne Vorzeichen als hinter dem
// Ende (erste halbe Sekunde stumm; die beiden Sprünge rechnen jetzt mit Vorzeichen).
//
// Ein dritter betraf jedes erste Paket, auch bei MP3: Resolve gab den Puffer erst frei und
// wertete ihn dann aus. Hatte ihn inzwischen ein anderer Thread (etwa mit Videodaten), fehlte der
// Spur der Ton. resolveVstMkvFirst wertet zuerst aus.
//
// Vorbis und TrueHD wechseln die Paketlänge und bleiben ohne Ton.

#include "sound_mkv.h"

#include <dlfcn.h>

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include "log.h"
#include "patch.h"
#include "sites.h"
#include "sound_rule.h"

extern "C" {
__attribute__((visibility("hidden"))) uintptr_t resolveVstMkvTargets[2];
__attribute__((visibility("hidden"))) bool resolveVstMkvOwn(const void *track);
void resolveVstMkvId();
__attribute__((visibility("hidden"))) uintptr_t resolveVstMkvFirstTargets[5];
void resolveVstMkvFirst();
__attribute__((visibility("hidden"))) uintptr_t resolveVstPrerollTargets[2];
void resolveVstPreroll();
__attribute__((visibility("hidden"))) int64_t resolveVstStart(void *decoder, int64_t packet, int64_t *start);
}

static_assert(kFourccAc3 == 0x61632d33);

// Ersatz für kMkvIdLen Byte der Spurauswahl. r12 = Spur, rax muss erhalten bleiben (Ende der
// Liste); danach erwartet Resolve das erste Byte der CodecID in ecx und ihre Länge in rdx.
asm(R"(
    .intel_syntax noprefix
    .text
    .p2align 4
    .type resolveVstMkvId, @function
resolveVstMkvId:
    push rax
    sub rsp, 8
    mov rdi, r12
    call resolveVstMkvOwn
    mov ecx, eax
    add rsp, 8
    pop rax
    test cl, cl
    jz 1f
    jmp qword ptr [rip + resolveVstMkvTargets]
1:  movzx ecx, byte ptr [r12 + 0x78]        # libc++-String: Bit 0 = eigener Speicher
    mov edx, ecx
    shr edx, 1
    test cl, 1
    jz 2f
    mov rdx, qword ptr [r12 + 0x80]
2:  jmp qword ptr [rip + resolveVstMkvTargets + 8]
    .size resolveVstMkvId, . - resolveVstMkvId

# Ersatz für kMkvReleaseLen Byte: auswerten (bl: MP3, sonst AC-3), dann freigeben. rbp = Puffer;
# auf dem Stapel Resolves Variablen: [rsp] Leser, +0x30 Angaben, +0x60 Paket, +0x78 Länge.
    .p2align 4
    .type resolveVstMkvFirst, @function
resolveVstMkvFirst:
    mov rdx, qword ptr [rsp + 0x60]
    mov rcx, qword ptr [rsp + 0x78]
    lea r8, [rsp + 0x30]
    mov r14, qword ptr [rsp]
    test bl, bl
    jz 1f
    call qword ptr [rip + resolveVstMkvFirstTargets + 8]
    jmp 2f
1:  call qword ptr [rip + resolveVstMkvFirstTargets]
2:  call qword ptr [rip + resolveVstMkvFirstTargets + 16]
    mov rdi, rax
    mov rsi, rbp
    call qword ptr [rip + resolveVstMkvFirstTargets + 24]
    jmp qword ptr [rip + resolveVstMkvFirstTargets + 32]
    .size resolveVstMkvFirst, . - resolveVstMkvFirst

# Nach einem Sprung braucht der Decoder die Pakete davor, sonst ist das erste falsch. Resolve geht
# nur bei '.mp3' und 'ac-3' zurück, vier Pakete weit. Ersatz für kMkvPrerollLen Byte: Für die
# übrigen Formate entscheidet resolveVstStart; das gilt auch für AAC und E-AC-3 in MP4/MOV
# (dieselbe Decoderklasse). r12 = Decoder, r13 = Paket, [rsp] = sein Anfang.
    .p2align 4
    .type resolveVstPreroll, @function
resolveVstPreroll:
    mov eax, dword ptr [r12 + 0x30]
    cmp eax, 0x2e6d7033                     # '.mp3'
    je 1f
    cmp eax, 0x61632d33                     # 'ac-3'
    je 1f
    mov rdi, r12
    mov rsi, r13
    mov rdx, rsp
    call resolveVstStart
    mov r13, rax
    jmp qword ptr [rip + resolveVstPrerollTargets + 8]
1:  jmp qword ptr [rip + resolveVstPrerollTargets]
    .size resolveVstPreroll, . - resolveVstPreroll
    .att_syntax prefix
)");

namespace {

// libc++ std::string und std::vector<uint8_t>, wie Resolve sie ablegt.
struct String {
    uint8_t bytes[24];

    bool isLong() const { return bytes[0] & 1; }
    size_t size() const
    {
        size_t n = bytes[0] >> 1;
        if (isLong()) {
            memcpy(&n, bytes + 8, sizeof n);
        }
        return n;
    }
    const char *data() const
    {
        const char *p = reinterpret_cast<const char *>(bytes + 1);
        if (isLong()) {
            memcpy(&p, bytes + 16, sizeof p);
        }
        return p;
    }
};

struct ByteVector {
    uint8_t *begin, *end, *capacity;
};

// Spur der Datei (Matroska-Leser).
struct Track {
    uint8_t unknown0[0x78];
    String codecId;
    ByteVector codecPrivate;
    uint8_t unknown1[0x30];
    int64_t codecDelay; // ns
};
static_assert(offsetof(Track, codecId) == 0x78 && offsetof(Track, codecPrivate) == 0x90 && offsetof(Track, codecDelay) == 0xd8);

// Angaben zur Tonspur: eine je Spur im Leser.
struct TrackEntry {
    const Track *track;
    int codec;
    int channels;
    int bits;
    int rate;
    bool isFloat;
    uint8_t unknown[3];
    int layout; // Anordnung der Kanäle, -1 = unbekannt
    uint8_t unknown1[4];
    uint32_t samplesPerPacket;
    uint8_t unknown2[8];
};
static_assert(offsetof(TrackEntry, samplesPerPacket) == 0x24 && sizeof(TrackEntry) == 0x30);

constexpr int64_t kNsPerSecond = 1000000000;

// Paketquelle einer Spur. Die Funktionstabelle hat jeder Leser, die Felder nur der für MKV.
struct Source {
    void **table;
    uint8_t unknown0[0x20];
    const Track *track;
    uint8_t unknown1[0x0c];
    uint32_t rate;
    uint8_t unknown2[0x0c];
    uint32_t samplesPerPacket;

    // Paket zu einem Sample; *start: Anfang des Pakets. Negativ: keines.
    int64_t packetAt(int64_t sample, int64_t *start)
    {
        return reinterpret_cast<int64_t (*)(Source *, int64_t, int64_t *)>(table[2])(this, sample, start);
    }

    // Samples in einem Paket.
    int64_t samplesIn(int64_t packet)
    {
        return reinterpret_cast<int64_t (*)(Source *, int64_t)>(table[7])(this, packet);
    }

    // Anfang von Paket 0, wie Resolve ihn rechnet: erster Block minus Vorlauf.
    int64_t grid()
    {
        int64_t start = 0;
        const int64_t packet = packetAt(0, &start);
        return start - packet * samplesPerPacket;
    }

    // Hier beginnt der Ton; davor liegt nur der Vorlauf des Encoders.
    int64_t soundStart() { return grid() + track->codecDelay * int64_t(rate) / kNsPerSecond; }
};
static_assert(offsetof(Source, track) == 0x28 && offsetof(Source, rate) == 0x3c && offsetof(Source, samplesPerPacket) == 0x4c);

// FFmpeg-Decoderklasse.
struct Decoder {
    void *table;
    Source *source; // auch Quellen anderer Leser
    uint8_t unknown0[0x20];
    uint32_t fourcc;
    uint8_t unknown1[0x34];
    uint32_t bytesPerSample; // alle Kanäle zusammen
    uint8_t unknown2[0x0c];
    void *context;
    uint8_t unknown3[0x48];
    const uint32_t *buffer; // beginnt mit der Größe in Samples
    int64_t nextPacket;     // folgt auf das zuletzt dekodierte, -1 = von vorn
};
static_assert(offsetof(Decoder, fourcc) == 0x30 && offsetof(Decoder, bytesPerSample) == 0x68 && offsetof(Decoder, context) == 0x78);
static_assert(offsetof(Decoder, buffer) == 0xc8 && offsetof(Decoder, nextPacket) == 0xd0);

struct Description {
    double rate;
    uint32_t fourcc;
};

constexpr size_t kReaderEntries = 0x50; // std::vector<TrackEntry> im Leser
constexpr size_t kInfoName = 0x38;      // String in der Ausgabe von trackInfo

using ParseFn = bool (*)(void *, void *, const uint8_t *, uint32_t, TrackEntry *);
using TrackInfoFn = int (*)(void *, int, uint8_t *);
using LookupFn = bool (*)(Source *, int64_t, void *, void *, void *);
using DescriptionFn = void (*)(Source *, Description *);
using ExtensionFn = bool (*)(Source *, ByteVector *);
using ReadFn = bool (*)(Decoder *, int64_t, uint32_t *, uint8_t *);

ParseFn gParse;
TrackInfoFn gTrackInfo;
LookupFn gLookup;
DescriptionFn gDescription;
ExtensionFn gExtension;
ReadFn gRead;
std::atomic<void **> gSourceTable{nullptr}; // Funktionstabelle der MKV-Quellen, bei der ersten gemerkt

const SoundFormat *ownFormat(const Track *track)
{
    return track ? soundFormat(track->codecId.data(), track->codecId.size()) : nullptr;
}

template <typename T>
T &field(void *object, size_t offset)
{
    return *reinterpret_cast<T *>(static_cast<uint8_t *>(object) + offset);
}

// Resolves FFmpeg, soweit der Probelauf es braucht.
struct Ffmpeg {
    const void *(*findDecoder)(int);
    void *(*allocContext)(const void *);
    void (*freeContext)(void **);
    int (*open)(void *, const void *, void **);
    void *(*allocPacket)();
    int (*newPacket)(void *, int);
    void (*freePacket)(void **);
    int (*send)(void *, const void *);
    int (*receive)(void *, void *);
    void *(*allocFrame)();
    void (*freeFrame)(void **);
    void *(*mallocz)(size_t);
    void (*flush)(void *);
    bool complete = true;

    Ffmpeg()
    {
        load("avcodec_find_decoder", &findDecoder); // auch die eigene Bibliothek (aac.cpp)
        load("avcodec_alloc_context3", &allocContext);
        load("avcodec_free_context", &freeContext);
        load("avcodec_open2", &open);
        load("av_packet_alloc", &allocPacket);
        load("av_new_packet", &newPacket);
        load("av_packet_free", &freePacket);
        load("avcodec_send_packet", &send);
        load("avcodec_receive_frame", &receive);
        load("av_frame_alloc", &allocFrame);
        load("av_frame_free", &freeFrame);
        load("av_mallocz", &mallocz);
        load("avcodec_flush_buffers", &flush);
    }

    template <typename F>
    void load(const char *name, F *out)
    {
        *out = reinterpret_cast<F>(dlsym(RTLD_DEFAULT, name));
        complete = complete && *out;
    }
};

const Ffmpeg &ffmpeg()
{
    static const Ffmpeg functions;
    return functions;
}

// Kontext, Paket und Frame eines Probelaufs.
struct Probe {
    const Ffmpeg &ff = ffmpeg();
    void *context = nullptr, *packet = nullptr, *frame = nullptr;

    ~Probe()
    {
        if (ff.complete) {
            ff.freeFrame(&frame);
            ff.freePacket(&packet);
            ff.freeContext(&context);
        }
    }

    bool open(const SoundFormat &format, const Track &track)
    {
        const void *decoder = ff.complete ? ff.findDecoder(format.codec) : nullptr;
        if (!decoder || !(context = ff.allocContext(decoder))) {
            return false;
        }
        field<int>(context, kContextFlags2) |= kFlag2SkipManual;
        const ByteVector &data = track.codecPrivate;
        if (data.end > data.begin) {
            const size_t size = extradataSize(format.codec, data.end - data.begin);
            auto *copy = static_cast<uint8_t *>(ff.mallocz(size + kInputPadding));
            if (!copy) {
                return false;
            }
            writeExtradata(format.codec, data.begin, data.end - data.begin, copy);
            field<void *>(context, kContextExtradata) = copy; // gehört jetzt dem Kontext
            field<int>(context, kContextExtradataSize) = int(size);
        }
        return ff.open(context, decoder, nullptr) >= 0;
    }

    bool decode(const uint8_t *data, uint32_t size)
    {
        packet = ff.allocPacket();
        frame = ff.allocFrame();
        if (!packet || !frame || ff.newPacket(packet, int(size)) < 0) {
            return false;
        }
        memcpy(field<uint8_t *>(packet, kPacketData), data, size);
        return ff.send(context, packet) >= 0 && ff.receive(context, frame) >= 0;
    }
};

// Dekodiert das erste Paket und trägt ein, was dabei herauskam. Ohne Kanäle und Rate verwirft
// Resolve die Spur, der Clip kommt dann wie bisher ohne Ton.
bool parsePacket(void *a, void *b, const uint8_t *data, uint32_t size, TrackEntry *entry)
{
    const SoundFormat *format = ownFormat(entry->track);
    if (!format) {
        return gParse(a, b, data, size, entry);
    }
    if (format->codec == kCodecAc3) {
        gParse(a, b, data, size, entry); // kennt die Anordnung der Kanäle
    }

    Probe probe;
    SampleKind kind;
    if (!data || size > INT32_MAX || !probe.open(*format, *entry->track) || !probe.decode(data, size)
        || !sampleKind(field<int>(probe.frame, kFrameFormat), &kind)) {
        logMessage("MKV: %s nicht lesbar (erstes Paket %u Byte, %s), Spur ohne Ton", format->name, size,
                   !probe.context ? "kein Decoder" : !probe.frame ? "nicht geöffnet" : "nicht dekodiert");
        entry->channels = 0;
        return false;
    }
    entry->channels = field<int>(probe.context, kContextChannels);
    entry->rate = field<int>(probe.context, kContextSampleRate);
    entry->bits = kind.bits;
    entry->isFloat = kind.isFloat;
    entry->layout = channelLayout(entry->channels, entry->layout);
    entry->samplesPerPacket = uint32_t(field<int>(probe.frame, kFrameSamples));
    logMessage("MKV: Ton %s, %d Kanäle, %d Hz, %u Samples je Paket", format->name, entry->channels, entry->rate,
               entry->samplesPerPacket);
    return true;
}

bool lookupPacket(Source *source, int64_t number, void *block, void *frame, void *size)
{
    if (ownFormat(source->track)) {
        number += packetShift(source->grid(), source->track->codecDelay, source->rate, source->samplesPerPacket);
    }
    return gLookup(source, number, block, frame, size);
}

void describeSource(Source *source, Description *out)
{
    gSourceTable = source->table;
    gDescription(source, out);
    if (const SoundFormat *format = ownFormat(source->track)) {
        out->fourcc = format->fourcc;
    }
}

// Beginnt die Spur nach 0, findet Resolve zu den Samples davor kein Paket, meldet einen Fehler und
// lässt die ganze angefragte halbe Sekunde stumm. Hier kommt bis zum Anfang Stille.
bool readSamples(Decoder *decoder, int64_t sample, uint32_t *count, uint8_t *out)
{
    Source *source = decoder->source;
    const bool own = source && source->table == gSourceTable && ownFormat(source->track);
    const uint32_t gap = own ? leadingSilence(source->soundStart(), sample, *count) : 0;
    if (gap == 0) {
        return gRead(decoder, sample, count, out);
    }
    const size_t bytes = size_t(gap) * decoder->bytesPerSample;
    memset(out, 0, bytes);
    uint32_t rest = *count - gap;
    if (rest > 0 && !gRead(decoder, sample + gap, &rest, out + bytes)) {
        rest = 0;
    }
    *count = gap + rest;
    return true;
}

bool sourceExtension(Source *source, ByteVector *out)
{
    const SoundFormat *format = ownFormat(source->track);
    if (!format || out->begin) {
        return gExtension(source, out);
    }
    const ByteVector &data = source->track->codecPrivate;
    const size_t size = data.end - data.begin;
    auto *copy = size ? static_cast<uint8_t *>(malloc(size)) : nullptr; // Resolve gibt mit free frei
    if (!copy) {
        return false;
    }
    memcpy(copy, data.begin, size);
    *out = {copy, copy + size, copy + size};
    return true;
}

int trackInfo(void *reader, int index, uint8_t *out)
{
    const int result = gTrackInfo(reader, index, out);
    if (result != 0) {
        return result;
    }
    const TrackEntry *entries = field<const TrackEntry *>(reader, kReaderEntries);
    const SoundFormat *format = ownFormat(entries[index].track);
    auto *name = reinterpret_cast<String *>(out + kInfoName);
    if (format && !name->isLong()) {
        const size_t size = strlen(format->name);
        name->bytes[0] = uint8_t(size << 1);
        memcpy(name->bytes + 1, format->name, size + 1);
    }
    return result;
}

// Funktion umleiten; das Original bleibt über ein Trampolin erreichbar.
template <typename F>
bool wrap(uintptr_t at, size_t prolog, F *original, F replacement)
{
    *original = reinterpret_cast<F>(buildTrampoline(at, prolog));
    return *original && patchJumpIndirect(at, prolog, reinterpret_cast<void *>(replacement));
}

// jae → jge und jb → jl (zweites Byte der Sprünge mit 32-Bit-Weite).
bool signCompares(const MkvSites &sites)
{
    const uint8_t jge = 0x8d, jl = 0x8c;
    return writeCode(sites.startCompare + 1, &jge, 1) && writeCode(sites.loopCompare + 1, &jl, 1);
}

} // namespace

bool resolveVstMkvOwn(const void *track)
{
    return ownFormat(static_cast<const Track *>(track)) != nullptr;
}

// Ab welchem Paket dekodieren, damit `packet` stimmt? Resolve fragt hier bei jedem Nachladen, auch
// wenn es lückenlos weiterliest: Dann läuft der Decoder einfach weiter.
int64_t resolveVstStart(void *object, int64_t packet, int64_t *start)
{
    auto *decoder = static_cast<Decoder *>(object);
    if (packet == decoder->nextPacket || !needsSettling(decoder->fourcc) || !ffmpeg().complete) {
        return packet;
    }
    ffmpeg().flush(decoder->context);
    decoder->nextPacket = -1;
    // Resolve dekodiert je Aufruf höchstens einen Puffer voll und zählt die Pakete davor mit; die
    // gesuchte Stelle muss noch hineinpassen.
    const int64_t room = decoder->buffer ? *decoder->buffer / 2 : 0;
    return settleStart(*decoder->source, packet, start, room < kSettleSamples ? room : kSettleSamples);
}

void patchMkvSound(const CodeImage &code)
{
    MkvSites sites;
    std::string error;
    if (!findMkvSites(code, &sites, &error)) {
        logMessage("MKV: Stelle in Resolve nicht gefunden (%s), kein weiterer Ton in MKV/WebM; resolve-linux-vst check",
                   error.c_str());
        return;
    }
    resolveVstMkvTargets[0] = sites.idAc3;
    resolveVstMkvTargets[1] = sites.idNext;
    resolveVstPrerollTargets[0] = sites.prerollYes;
    resolveVstPrerollTargets[1] = sites.prerollNo;
    const uintptr_t first[] = {sites.parse, sites.parseMp3, sites.pool, sites.release, sites.parsed};
    memcpy(resolveVstMkvFirstTargets, first, sizeof first);

    // Die Spurauswahl zuletzt: Scheitert vorher etwas, bleibt jede Spur bei Resolve außer AC-3,
    // das mit jedem Teil davon allein läuft.
    const bool ok = signCompares(sites)
                    && patchJumpIndirect(sites.releaseAt, kMkvReleaseLen, reinterpret_cast<void *>(&resolveVstMkvFirst))
                    && patchJumpIndirect(sites.prerollAt, kMkvPrerollLen, reinterpret_cast<void *>(&resolveVstPreroll))
                    && wrap(sites.description, kMkvDescriptionPrologLen, &gDescription, describeSource)
                    && wrap(sites.extension, kMkvPrologLen, &gExtension, sourceExtension)
                    && wrap(sites.read, kMkvPrologLen, &gRead, readSamples)
                    && wrap(sites.lookup, kMkvPrologLen, &gLookup, lookupPacket)
                    && wrap(sites.trackInfo, kMkvPrologLen, &gTrackInfo, trackInfo)
                    && wrap(sites.parse, kMkvPrologLen, &gParse, parsePacket)
                    && patchJumpIndirect(sites.idAt, kMkvIdLen, reinterpret_cast<void *>(&resolveVstMkvId));
    if (ok) {
        logMessage("MKV: Resolve angepasst (AAC, AC-3, E-AC-3, Opus, DTS, MP2, ALAC; Auswahl %#lx)",
                   static_cast<unsigned long>(sites.idAt));
    } else {
        logMessage("MKV: Anpassen fehlgeschlagen");
    }
}
