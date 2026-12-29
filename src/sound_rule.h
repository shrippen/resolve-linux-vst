// Regeln für Ton in MKV/WebM (sound_mkv.cpp), rein gerechnet ohne Resolve und FFmpeg. Eigene
// Datei, damit tests/sound-rule-test.cpp sie ohne den Rest der Bibliothek baut.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "ffmpeg60.h"

// Ein Format, das die Bibliothek im MKV-Leser übernimmt: Alle haben eine feste Paketlänge
// (Samples je Paket), wie AC-3, dessen Weg in Resolve sie mitbenutzen.
struct SoundFormat {
    const char *id;   // CodecID der Spur (Matroska)
    uint32_t fourcc;  // Schlüssel in Resolves Tabelle FourCC → AVCodecID (patchResolve)
    int codec;        // AVCodecID
    const char *name; // Anzeige in Resolve
};

constexpr uint32_t kFourccAac = 0x61616320;  // 'aac '
constexpr uint32_t kFourccAc3 = 0x61632d33;  // 'ac-3', in Resolves Tabelle schon enthalten
constexpr uint32_t kFourccEac3 = 0x65632d33; // 'ec-3'
constexpr uint32_t kFourccOpus = 0x4f707573; // 'Opus'
constexpr uint32_t kFourccDts = 0x64747320;  // 'dts '
constexpr uint32_t kFourccMp2 = 0x6d703220;  // 'mp2 '
constexpr uint32_t kFourccMp3 = 0x2e6d7033;  // '.mp3', in Resolves Tabelle schon enthalten
constexpr uint32_t kFourccFlac = 0x666c6163; // 'flac', in Resolves Tabelle schon enthalten
constexpr uint32_t kFourccAlac = 0x616c6163; // 'alac', in Resolves Tabelle schon enthalten

constexpr SoundFormat kSoundFormats[] = {
    {"A_AAC", kFourccAac, kCodecAac, "AAC"},     {"A_AC3", kFourccAc3, kCodecAc3, "AC3"},
    {"A_EAC3", kFourccEac3, kCodecEac3, "EAC3"}, {"A_OPUS", kFourccOpus, kCodecOpus, "Opus"},
    {"A_DTS", kFourccDts, kCodecDts, "DTS"},     {"A_MPEG/L2", kFourccMp2, kCodecMp2, "MP2"},
    {"A_ALAC", kFourccAlac, kCodecAlac, "Apple Lossless"},
};

constexpr size_t kShortString = 22; // so viele Zeichen fasst ein libc++-String ohne eigenen Speicher

// Das Format zur CodecID, nullptr: bleibt bei Resolve.
inline const SoundFormat *soundFormat(const char *id, size_t length)
{
    for (const SoundFormat &f : kSoundFormats) {
        if (strlen(f.id) == length && memcmp(f.id, id, length) == 0) {
            return &f;
        }
    }
    return nullptr;
}

// Was Resolve über die Werte des Decoders wissen muss.
struct SampleKind {
    int bits;
    bool isFloat;
};

// AVSampleFormat → SampleKind. Aus 32-Bit-Ganzzahlen nimmt Resolve die oberen 24 Bit: So liefert
// FFmpeg 24-Bit-Ton (ALAC, DTS-HD MA).
inline bool sampleKind(int format, SampleKind *out)
{
    switch (format) {
    case kSampleS16:
    case kSampleS16Planar:
        *out = {16, false};
        return true;
    case kSampleS32:
    case kSampleS32Planar:
        *out = {24, false};
        return true;
    case kSampleFloat:
    case kSampleFloatPlanar:
        *out = {32, true};
        return true;
    default:
        return false;
    }
}

constexpr size_t kAlacHeader = 12; // Länge, 'alac', Version: FFmpeg erwartet das ganze Atom

// extradata für FFmpeg aus den Zusatzdaten der Spur (CodecPrivate).
inline size_t extradataSize(int codec, size_t size)
{
    return codec == kCodecAlac ? size + kAlacHeader : size;
}

inline void writeExtradata(int codec, const uint8_t *data, size_t size, uint8_t *out)
{
    if (codec == kCodecAlac) {
        const size_t total = size + kAlacHeader;
        const uint8_t header[kAlacHeader] = {uint8_t(total >> 24), uint8_t(total >> 16), uint8_t(total >> 8),
                                             uint8_t(total),       'a', 'l', 'a', 'c', 0, 0, 0, 0};
        memcpy(out, header, sizeof header);
        out += kAlacHeader;
    }
    memcpy(out, data, size);
}

constexpr int kLayoutStereo = 2;
constexpr int kLayout51 = 9; // L R C LFE Ls Rs, die Reihenfolge von FFmpeg

// Resolves Nummer für die Anordnung der Kanäle (wie sein AC-3-Leser sie setzt). Ohne sie gilt
// 5.1 als sechs Mono-Kanäle, jeder in der Mitte.
inline int channelLayout(int channels, int known)
{
    return channels == 2 ? kLayoutStereo : channels == 6 ? kLayout51 : known;
}

// Zahl der Samples ab `sample`, die vor dem Anfang `grid` der Spur liegen, höchstens `count`.
inline uint32_t leadingSilence(int64_t grid, int64_t sample, uint32_t count)
{
    if (sample < 0 || sample >= grid) {
        return 0;
    }
    return grid - sample < count ? uint32_t(grid - sample) : count;
}

// So viele Samples vor der gesuchten Stelle beginnt der Decoder nach einem Sprung. Gemessen gegen
// durchgehendes Dekodieren: Opus liegt nach 80 ms (RFC 7845) noch um 0,1 daneben, nach 240 ms unter
// 0,003; HE-AAC fehlen ohne acht Pakete zu 2048 Samples vereinzelt die Höhen.
constexpr int64_t kSettleSamples = 8 * 2048;

// Formate, deren Decoder sich nach einem Sprung erst einschwingt und bei denen Resolve nicht selbst
// zurückgeht.
inline bool needsSettling(uint32_t fourcc)
{
    return fourcc == kFourccAac || fourcc == kFourccEac3 || fourcc == kFourccOpus || fourcc == kFourccDts || fourcc == kFourccMp2;
}

// Muss der Decoder neu ansetzen, um `packet` zu liefern? Nicht, wenn es auf das zuletzt dekodierte
// folgt: Leeren kostete HE-AAC sonst bei jedem Nachladen die Höhen.
inline bool restarts(uint32_t fourcc, int64_t packet, int64_t nextPacket)
{
    return packet != nextPacket && needsSettling(fourcc);
}

// Geht von `packet` (Anfang *start) zurück, bis `wanted` Samples davor liegen oder die Spur
// beginnt. Liefert das Paket, *start seinen Anfang.
template <typename Source>
int64_t settleStart(Source &source, int64_t packet, int64_t *start, int64_t wanted)
{
    const int64_t end = *start;
    while (end - *start < wanted) {
        int64_t earlierStart = 0;
        const int64_t earlier = source.packetAt(*start - source.samplesIn(packet), &earlierStart);
        if (earlier < 0 || earlier >= packet) {
            break;
        }
        packet = earlier;
        *start = earlierStart;
    }
    return packet;
}

// Um wie viele Pakete der erste Block der Spur hinter 0 liegt. Resolve zählt Pakete ab dem ersten
// Block, sucht sie in der Datei aber ab Zeit 0 (Zeit = Paket · Paketlänge); beginnt die Spur
// später, käme der Ton um diese Zeit zu spät.
//   grid: Anfang von Paket 0 in Samples, wie Resolve ihn rechnet (erster Block minus Vorlauf)
//   delayNs: Vorlauf des Codecs (CodecDelay)
inline int64_t packetShift(int64_t grid, int64_t delayNs, uint32_t rate, uint32_t samplesPerPacket)
{
    if (samplesPerPacket == 0) {
        return 0;
    }
    const double first = double(grid) + double(delayNs) * 1e-9 * rate;
    return llround(first / samplesPerPacket);
}
