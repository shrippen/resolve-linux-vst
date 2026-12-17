// Test des AAC-Encoders (src/aac_encoder.cpp) ohne Resolve, mit der zweiten libavcodec und
// Resolves libavutil: Vorlauf, lückenlose Pakete, Gesamtdauer, AudioSpecificConfig
// (make aac-encoder-test).
#include "../src/aac_encoder.h"
#include "../src/log.h"
#include "expect.h"

#include <cmath>

namespace {

constexpr int64_t kBitRate = 256000;

// Kodiert einen Ton in Stücken von `step` Samples, wie Resolve je Bild eines schickt.
void testLength(int rate, int channels, int frames, int step)
{
    AacEncoder encoder;
    if (!encoder.open(rate, channels, kBitRate)) {
        expect(false, "Encoder öffnet");
        return;
    }
    std::vector<float> sound(size_t(frames) * channels);
    for (size_t i = 0; i < sound.size(); ++i) {
        sound[i] = 0.4f * std::sin(float(i / channels) * 0.05f);
    }

    int64_t next = -kAacFrame; // hier muss das nächste Paket liegen
    bool gapless = true;
    const auto output = [&](const uint8_t *, size_t size, int64_t pts, int64_t duration) {
        gapless = gapless && pts == next && size > 0 && duration > 0 && duration <= kAacFrame;
        next = pts + duration;
        return true;
    };
    bool ok = true;
    for (int at = 0; at < frames; at += step) {
        ok = ok && encoder.write(sound.data() + size_t(at) * channels, size_t(std::min(step, frames - at)), output);
    }
    ok = ok && encoder.finish(output);

    char what[96];
    snprintf(what, sizeof what, "%d Hz, %d Kanäle, %d Samples zu %d: Vorlauf, lückenlos, Dauer", rate, channels, frames, step);
    expect(ok && gapless && next == frames, what);
}

} // namespace

int main()
{
    openLog();
    expect(AacEncoder::available(), "Bibliothek mit Encoder");
    testLength(48000, 2, 48000, 2000);
    testLength(44100, 1, 1, 1);
    testLength(48000, 6, 1024, 1024);
    testLength(96000, 2, 5001, 333);

    AacEncoder stereo, three;
    const std::vector<uint8_t> config = stereo.open(48000, 2, kBitRate) ? stereo.config() : std::vector<uint8_t>();
    expect(config.size() >= 2 && config[0] == 0x11 && config[1] == 0x90, "AudioSpecificConfig: AAC-LC, 48 kHz, Stereo");
    expect(!three.open(48000, 3, kBitRate), "drei Kanäle abgelehnt");
    printf("%s\n", failures ? "FEHLGESCHLAGEN" : "alle Tests bestanden");
    return failures ? 1 : 0;
}
