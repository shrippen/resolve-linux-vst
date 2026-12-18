// Ablage der N-RAW-Kennlinien: ein früher gelieferter Puffer bleibt gültig und unverändert.
#include <cstdio>

#include "expect.h"
#include "nraw_curves.h"

int main()
{
    NrawCurves curves;
    const NrawCurveValues *a = curves.keep({0, 1, 1, 2});
    const NrawCurveValues *b = curves.keep({5, 6, 7, 8});
    expect(*a == NrawCurveValues{0, 1, 1, 2}, "erste Kennlinie unverändert nach einer zweiten");
    expect(*b == NrawCurveValues{5, 6, 7, 8}, "zweite Kennlinie gespeichert");

    const NrawCurveValues *again = curves.keep({0, 1, 1, 2});
    expect(again == a, "gleiche Tabelle teilt den Puffer");
    return failures == 0 ? 0 : 1;
}
