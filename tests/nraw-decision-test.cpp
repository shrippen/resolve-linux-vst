// Entscheidung im N-RAW-Hook: wann RED dekodiert, wann ein Prüfbild fällig ist.
#include <cstdio>

#include "nraw_decision.h"

namespace {

constexpr size_t FOUR_K_BYTES = size_t(4140) * 2330 * 2;
constexpr size_t EIGHT_K_BYTES = size_t(8268) * 4652 * 2;

int gFailures = 0;

void expect(bool ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FEHLER", what);
    if (!ok) {
        ++gFailures;
    }
}

} // namespace

int main()
{
    expect(!nrawToRed(false, 0, 0, 8), "Normalfall: eigener Decoder");
    expect(nrawToRed(true, 0, 0, 8), "abgeschaltet: RED");
    expect(nrawToRed(false, 1, 0, 8), "a8 != 0: RED");
    expect(nrawToRed(false, 0, -1, 8), "a9 != 0: RED");
    expect(nrawToRed(false, 0, 0, 0), "dstBytes 0: RED");
    expect(nrawToRed(false, 0, 0, 7), "dstBytes ungerade: RED");

    NrawSizeCounts counts;
    bool first = true;
    for (int i = 1; i <= 3; ++i) {
        first = first && nrawVerifyDue(counts.next(FOUR_K_BYTES));
    }
    expect(first, "Bilder 1 bis 3 prüfen");
    expect(!nrawVerifyDue(counts.next(FOUR_K_BYTES)), "Bild 4 nicht");

    expect(nrawVerifyDue(counts.next(EIGHT_K_BYTES)), "erstes Bild einer anderen Größe prüft");
    expect(!nrawVerifyDue(counts.next(FOUR_K_BYTES)), "danach zählt die erste Größe weiter");

    expect(!nrawVerifyDue(499) && nrawVerifyDue(500) && nrawVerifyDue(1000), "jedes 500. prüft");
    expect(!nrawVerifyDue(501), "Bild 501 nicht");
    return gFailures == 0 ? 0 : 1;
}
