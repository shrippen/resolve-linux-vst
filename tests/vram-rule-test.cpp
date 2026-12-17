// Test der Regeln der VRAM-Reserve (src/vram_rule.h). Läuft ohne Resolve und ohne CUDA (make test).
#include "../src/vram_rule.h"

#include <cstring>

namespace {

int failures = 0;

void expect(bool ok, const char *what)
{
    printf("%s  %s\n", ok ? "ok   " : "FEHLER", what);
    failures += !ok;
}

constexpr size_t kWanted = 100 * kMiB;
constexpr size_t kNeeded = 4000 * kMiB;

void reading()
{
    Reserve reserve;
    expect(parseReserve("4711 4600 0000:0D:00.0\n", &reserve) && reserve.pid == 4711 && reserve.bytes == 4600 * kMiB
               && strcmp(reserve.card, "0000:0D:00.0") == 0,
           "Reserve gelesen");
    expect(!parseReserve("", &reserve), "leere Datei");
    expect(!parseReserve("4711 4600", &reserve), "ohne Karte");

    expect(stillNeeded(kNeeded, kMiB) == kNeeded - kMiB, "Belegtes zählt nicht mehr");
    expect(stillNeeded(kNeeded, 2 * kNeeded) == 0, "mehr belegt als reserviert");
}

void encoding()
{
    expect(encoderRoom(7680, 4320) > 507 * kMiB && encoderRoom(7680, 4320) < 1500 * kMiB, "Platz für 8K");
    expect(encoderRoom(3840, 2160) > 128 * kMiB && encoderRoom(3840, 2160) < 512 * kMiB, "Platz für UHD");
    expect(bufferRoom(kMiB) > kMiB, "Platz für einen Puffer");
}

void refusing()
{
    RefusalRule rule;
    expect(!rule.refuse(0, kWanted, 0, 0), "ohne Bedarf nie");
    expect(!rule.refuse(kNeeded + kWanted, kWanted, kNeeded, 0), "genug frei");
    expect(rule.refuse(1000 * kMiB, kWanted, kNeeded, 0), "zu wenig frei");
    expect(!rule.refuse(1000 * kMiB, kWanted, kNeeded, 0.004), "gewährt, solange die Pause dauert");
    expect(!rule.refuse(3500 * kMiB, kWanted, kNeeded, 0.008), "auch wenn etwas frei wurde");
    expect(rule.refuse(3000 * kMiB, kWanted, kNeeded, 1), "nach der Pause wieder");
}

} // namespace

int main()
{
    reading();
    refusing();
    encoding();

    return failures ? 1 : 0;
}
