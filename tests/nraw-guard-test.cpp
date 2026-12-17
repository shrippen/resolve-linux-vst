// Test des N-RAW-Decoders ohne Prüfdaten: fremde, abgeschnittene und beschädigte Codestreams
// ergeben Unsupported oder Corrupt und stürzen nicht ab (künstliche Puffer; make test).
#include "../src/nraw_decode.h"
#include "expect.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

constexpr size_t WIDTH = 4140;
constexpr size_t HEIGHT = 2330;
constexpr size_t LCOD_OFFSET = 0x2a; // Lcod im PIH
constexpr size_t NC_OFFSET = 0x3a;   // Nc im PIH
constexpr size_t SLICE_SIZE = 6;
constexpr size_t WF_OFFSET = 0x32;   // Wf und Hf im PIH, je 2 Byte
constexpr size_t SLICE_PRECINCTS = 16;
constexpr size_t PRECINCT_HEADER = 12;
constexpr size_t PACKETS = 8;
constexpr size_t PACKET_HEADER = 7;

// Bildgröße einer Kamera und die Länge ihres Signifikanzfelds je Paket (an echten Bildern gemessen).
struct Size {
    size_t width, height, sigBytes;
};
constexpr Size FOUR_K = {4140, 2330, 9};
constexpr Size EIGHT_K = {8268, 4652, 17};

// Kopf eines N-RAW-Codestreams (SOC bis WGT), ohne Bilddaten.
const uint8_t HEADER[] = {
    0xff, 0x10, 0xff, 0x50, 0x00, 0x22, 0x43, 0x4f, 0x4e, 0x54, 0x41, 0x43,
    0x54, 0x5f, 0x49, 0x4e, 0x54, 0x4f, 0x50, 0x49, 0x58, 0x5f, 0xef, 0xc0,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0xff, 0x12, 0x00, 0x27, 0x00, 0x1b, 0x9a, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x10, 0x2c, 0x09, 0x1a, 0x00, 0x00, 0x00, 0x10, 0x04, 0x04,
    0x08, 0x12, 0x44, 0x10, 0x51, 0x14, 0x50, 0x88, 0x70, 0x83, 0xf0, 0x15,
    0x23, 0xd1, 0x49, 0xcd, 0x3f, 0x7f, 0x07, 0xff, 0x13, 0x00, 0x0e, 0x0e,
    0x11, 0x51, 0x0e, 0x11, 0x51, 0x0e, 0x11, 0x00, 0x0e, 0x11, 0x51, 0xff,
    0x14, 0x00, 0x34, 0x03, 0x02, 0x03, 0x13, 0x02, 0x09, 0x02, 0x16, 0x01,
    0x0a, 0x01, 0x15, 0x02, 0x05, 0x01, 0x03, 0x01, 0x11, 0x00, 0x01, 0x00,
    0x07, 0x00, 0x0d, 0x00, 0x0b, 0x02, 0x06, 0x01, 0x04, 0x01, 0x10, 0x00,
    0x00, 0x00, 0x08, 0x00, 0x0e, 0x01, 0x14, 0x00, 0x12, 0x00, 0x0f, 0x00,
    0x17, 0x00, 0x0c, 0x00, 0x18,
};

const int32_t CURVE_VALUES[] = {0, 4, 8, 12};

NrawResult run(const std::vector<uint8_t> &cs, size_t count = WIDTH * HEIGHT)
{
    std::vector<uint16_t> out(count, 0);
    NrawCurve curve{CURVE_VALUES, sizeof CURVE_VALUES / sizeof *CURVE_VALUES};
    return decodeNraw(cs.data(), cs.size(), curve, out.data(), out.size());
}

// Kopf, ein SLH und Füllbytes; Lcod passt zur Länge.
std::vector<uint8_t> stream(size_t body, uint8_t fill)
{
    std::vector<uint8_t> cs(HEADER, HEADER + sizeof HEADER);
    const uint8_t slh[SLICE_SIZE] = {0xff, 0x20, 0x00, 0x04, 0x00, 0x00};
    cs.insert(cs.end(), slh, slh + SLICE_SIZE);
    cs.insert(cs.end(), body, fill);
    size_t total = cs.size();
    for (int i = 0; i < 4; i++) {
        cs[LCOD_OFFSET + i] = uint8_t(total >> (8 * (3 - i)));
    }
    return cs;
}

void put(std::vector<uint8_t> &cs, size_t at, size_t value, int bytes)
{
    for (int i = 0; i < bytes; i++) {
        cs[at + i] = uint8_t(value >> (8 * (bytes - 1 - i)));
    }
}

// Gültiges Bild ohne Inhalt: jede Gruppe "wie vorhergesagt" (Signifikanz-Bits 1), keine Daten.
std::vector<uint8_t> flat(const Size &size, size_t sigBytes)
{
    std::vector<uint8_t> cs(HEADER, HEADER + sizeof HEADER);
    put(cs, WF_OFFSET, size.width, 2);
    put(cs, WF_OFFSET + 2, size.height, 2);

    const size_t precincts = (size.height / 2 + 1) / 2;
    for (size_t p = 0; p < precincts; p++) {
        if (p % SLICE_PRECINCTS == 0) {
            const size_t at = cs.size();
            cs.resize(at + SLICE_SIZE);
            put(cs, at, 0xff200004, 4);
            put(cs, at + 4, p / SLICE_PRECINCTS, 2);
        }
        const size_t at = cs.size();
        const size_t packet = PACKET_HEADER + sigBytes;
        cs.resize(at + PRECINCT_HEADER, 0);
        put(cs, at, PACKETS * packet, 3);
        for (size_t k = 0; k < PACKETS; k++) {
            cs.insert(cs.end(), PACKET_HEADER, 0x00);
            cs.insert(cs.end(), sigBytes, 0xff);
        }
    }
    cs.insert(cs.end(), {0xff, 0x11});
    put(cs, LCOD_OFFSET, cs.size(), 4);
    return cs;
}

NrawResult runFlat(const Size &size, size_t sigBytes)
{
    return run(flat(size, sigBytes), size.width * size.height);
}

} // namespace

int main()
{
    expect(run({}) == NrawResult::Unsupported, "leer");
    expect(run(std::vector<uint8_t>(64, 0xab)) == NrawResult::Unsupported, "fremde Daten");

    std::vector<uint8_t> cut(HEADER, HEADER + 40);
    expect(run(cut) == NrawResult::Corrupt, "Kopf abgeschnitten");

    expect(run(stream(0, 0)) == NrawResult::Corrupt, "kein Precinct nach dem SLH");
    expect(run(stream(100, 0x00)) == NrawResult::Corrupt, "Precinct der Länge 0");
    expect(run(stream(5000, 0xff)) == NrawResult::Corrupt, "Precinct länger als der Strom");

    std::vector<uint8_t> other = stream(100, 0x55);
    other[NC_OFFSET] = 3;
    expect(run(other) == NrawResult::Unsupported, "andere Komponentenzahl");

    expect(run(stream(100, 0x55), WIDTH * HEIGHT - 1) == NrawResult::Unsupported, "Zielpuffer passt nicht");

    // Überlange Paketlängen im ersten Precinct dürfen nie über den Puffer lesen.
    std::vector<uint8_t> big = stream(40, 0x00);
    size_t prec = sizeof HEADER + SLICE_SIZE;
    big[prec + 2] = 28; // Lprc: 12 + 28 = 40 Byte
    memset(&big[prec + 12], 0xff, 7);
    expect(run(big) == NrawResult::Corrupt, "Paketlängen über das Precinct hinaus");

    expect(runFlat(FOUR_K, FOUR_K.sigBytes) == NrawResult::Ok, "Bild in 4K");
    expect(runFlat(EIGHT_K, EIGHT_K.sigBytes) == NrawResult::Ok, "Bild in 8K");
    expect(runFlat(EIGHT_K, FOUR_K.sigBytes) == NrawResult::Corrupt, "8K mit dem Signifikanzfeld von 4K");

    return failures == 0 ? 0 : 1;
}
