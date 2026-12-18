// Test der Regeln für Ton in MKV/WebM (src/sound_rule.h): welche Formate die Bibliothek selbst
// nimmt, wie Resolve die Werte des Decoders lesen muss, was als extradata mitgeht und um wie
// viele Pakete eine Spur verschoben ist, die nicht bei 0 beginnt. Läuft ohne Resolve (make test).
#include "../src/sound_rule.h"
#include "expect.h"

#include <cstdlib>
#include <cstring>
#include <string>

namespace {

void testFormats()
{
    const auto find = [](const char *id) { return soundFormat(id, strlen(id)); };
    expect(find("A_AAC") && find("A_AAC")->codec == kCodecAac, "A_AAC");
    expect(find("A_OPUS") && find("A_OPUS")->codec == kCodecOpus, "A_OPUS");
    expect(find("A_AC3") && find("A_AC3")->fourcc == 0x61632d33, "A_AC3 unter Resolves eigenem ac-3 (mit Vorlauf beim Springen)");
    expect(find("A_MPEG/L2") && !find("A_MPEG/L3"), "MP2 ja, MP3 bleibt bei Resolve");
    expect(!find("A_FLAC") && !find("A_PCM/INT/LIT") && !find("A_VORBIS") && !find("A_TRUEHD"), "Übriges bleibt bei Resolve");
    expect(!find("A_AAC/MPEG4/LC") && !find("A_AA") && !find(""), "nur die ganze Kennung");

    for (const SoundFormat &a : kSoundFormats) {
        expect(strlen(a.name) <= kShortString, "Name passt in den kurzen String");
        for (const SoundFormat &b : kSoundFormats) {
            expect(&a == &b || a.fourcc != b.fourcc, "FourCC nur einmal");
        }
    }
}

// Resolve liest die Werte so, wie Bits und Gleitkomma-Flag es sagen. Bei AC-3 in MKV nannte es
// 32 Bit ohne Flag: Gleitkomma als Ganzzahl gelesen, der Ton war verzerrt.
void testSamples()
{
    const auto is = [](int format, int bits, bool isFloat) {
        SampleKind k;
        return sampleKind(format, &k) && k.bits == bits && k.isFloat == isFloat;
    };
    expect(is(8, 32, true) && is(3, 32, true), "Gleitkomma, planar und gepackt");
    expect(is(6, 16, false) && is(1, 16, false), "16 Bit");
    expect(is(7, 24, false) && is(2, 24, false), "32 Bit Ganzzahl: 24 Bit, linksbündig");
    SampleKind k;
    expect(!sampleKind(0, &k) && !sampleKind(9, &k) && !sampleKind(-1, &k), "8 Bit, double und unbekannt abgelehnt");
}

void testExtradata()
{
    const uint8_t data[] = {1, 2, 3, 4};
    uint8_t out[64];
    expect(extradataSize(kCodecOpus, 4) == 4 && extradataSize(kCodecAlac, 4) == 16, "Länge");
    writeExtradata(kCodecOpus, data, 4, out);
    expect(memcmp(out, data, 4) == 0, "Opus: wie in der Spur");
    writeExtradata(kCodecAlac, data, 4, out);
    const uint8_t alac[] = {0, 0, 0, 16, 'a', 'l', 'a', 'c', 0, 0, 0, 0, 1, 2, 3, 4};
    expect(memcmp(out, alac, sizeof alac) == 0, "ALAC: mit Kopf des Atoms");
}

// grid: Anfang von Paket 0 in Samples, wie Resolve ihn rechnet (erster Block minus Vorlauf).
void testShift()
{
    expect(packetShift(0, 0, 48000, 1024) == 0, "Spur ab 0");
    expect(packetShift(-1024, 21333333, 48000, 1024) == 0, "AAC mit 1024 Samples Vorlauf, erster Block bei 0");
    expect(packetShift(-312, 6500000, 48000, 960) == 0, "Opus mit 312 Samples Vorlauf");
    expect(packetShift(48000, 0, 48000, 1024) == 47, "Spur ab 1 s: 46,9 Pakete");
    expect(packetShift(48000 - 1024, 21333333, 48000, 1024) == 47, "Spur ab 1 s, mit Vorlauf");
    expect(packetShift(400, 0, 48000, 1024) == 0, "weniger als ein halbes Paket: nicht verschieben");
    expect(packetShift(48000, 0, 48000, 0) == 0 && packetShift(48000, 0, 0, 1024) == 47, "ohne Paketlänge nichts");
}

void testSilence()
{
    expect(leadingSilence(-1024, 0, 24000) == 0 && leadingSilence(0, 0, 24000) == 0, "Spur ab 0: keine Stille");
    expect(leadingSilence(1776, 0, 24000) == 1776, "Spur ab 37 ms: Stille bis dahin");
    expect(leadingSilence(48000, 0, 24000) == 24000 && leadingSilence(48000, 24000, 24000) == 24000, "Spur ab 1 s: ganze Anfragen");
    expect(leadingSilence(1776, 1776, 24000) == 0 && leadingSilence(1776, 1775, 24000) == 1, "Grenze");
}

// Spur aus gleich langen Paketen, das erste beginnt bei `grid`.
struct FakeSource {
    int64_t grid, length;

    int64_t packetAt(int64_t sample, int64_t *start)
    {
        if (sample < grid) {
            return -1;
        }
        const int64_t packet = (sample - grid) / length;
        *start = grid + packet * length;
        return packet;
    }
    int64_t samplesIn(int64_t) { return length; }
};

void testSettle()
{
    FakeSource opus{-312, 960};
    int64_t start = -312 + 50 * 960;
    expect(settleStart(opus, 50, &start, kSettleSamples) == 32 && start == -312 + 32 * 960, "Opus: 18 Pakete von 20 ms früher");
    FakeSource he{0, 2048};
    start = 20 * 2048;
    expect(settleStart(he, 20, &start, kSettleSamples) == 12 && start == 12 * 2048, "HE-AAC: acht Pakete früher");
    start = 3 * 2048;
    expect(settleStart(he, 3, &start, kSettleSamples) == 0 && start == 0, "nicht vor den Anfang der Spur");
    start = 20 * 2048;
    expect(settleStart(he, 20, &start, 0) == 20 && start == 20 * 2048, "kein Platz: gleich das gesuchte Paket");
    expect(!restarts(kFourccAac, 100, 100), "lückenlos weiter: Decoder läuft durch");
    expect(restarts(kFourccAac, 101, 100) && restarts(kFourccAac, 0, -1), "Sprung und Beginn: neu ansetzen");
    expect(needsSettling(kFourccAac) && needsSettling(kFourccOpus) && !needsSettling(kFourccAc3), "AC-3 übernimmt Resolve");
}

void testLayout()
{
    expect(channelLayout(2, -1) == kLayoutStereo && channelLayout(6, -1) == kLayout51, "Stereo und 5.1");
    expect(channelLayout(1, -1) == -1 && channelLayout(8, -1) == -1, "sonst unverändert");
}

} // namespace

// Die Spurbeschreibung landet als Kopie mit Auffüllung im FFmpeg-Speicher, Zeiger und Länge an
// den Offsets (wie der alte Code in Import, Render und MKV sie setzte).
void *testMallocz(size_t size)
{
    return calloc(1, size);
}

void testStore()
{
    uint8_t object[0x70] = {};
    const uint8_t data[] = {0x12, 0x10, 0x56};
    expect(storeExtradata(object, kContextExtradata, kContextExtradataSize, testMallocz, data, sizeof data), "Ablegen");
    const auto *copy = field<const uint8_t *>(object, kContextExtradata);
    expect(copy && memcmp(copy, data, sizeof data) == 0, "Kopie gleich");
    expect(field<int>(object, kContextExtradataSize) == int(sizeof data), "Länge gesetzt");
    expect(copy && copy != data && copy[3] == 0 && copy[kInputPadding + 2] == 0, "Auffüllung genullt");
    free(const_cast<uint8_t *>(copy));

    uint8_t empty[0x70] = {};
    expect(!storeExtradata(empty, kContextExtradata, kContextExtradataSize, nullptr, data, sizeof data), "ohne Speicher false");
    expect(field<void *>(empty, kContextExtradata) == nullptr && field<int>(empty, kContextExtradataSize) == 0,
           "ohne Speicher unberührt");
}

int main()
{
    testFormats();
    testSamples();
    testExtradata();
    testStore();
    testShift();
    testSilence();
    testSettle();
    testLayout();
    return failures ? 1 : 0;
}
