// Test der Positionsrechnung beim Ziehen zwischen Bildschirmen (src/drag_pos.h). Läuft ohne
// Resolve und ohne Qt (make test). Das Ziehen selbst prüft tests/drag-screens.sh.
#include "../src/drag_pos.h"

#include <cstdio>
#include <cstdlib>

namespace {

int failures = 0;

// Trifft Qt mit dem Bildschirm des Symbols das Pixel unter der Maus? Runden kostet höchstens
// einen halben Faktor.
void expect(QtPoint pos, const QtScale &mouse, const QtScale &icon, const char *what)
{
    const QtPoint want = toPixels(pos, mouse);
    const QtPoint got = toPixels(shiftToIcon(pos, mouse, icon), icon);
    const int slack = int(icon.factor / 2) + 1;
    const bool ok = abs(got.x - want.x) <= slack && abs(got.y - want.y) <= slack;
    printf("%s  %s: %d,%d statt %d,%d\n", ok ? "ok   " : "FEHLER", what, got.x, got.y, want.x, want.y);
    failures += !ok;
}

} // namespace

int main()
{
    const QtScale left{3, {0, 2400}}, right{3, {6400, 2400}}, tablet{2, {7468, 0}};

    expect({700, 2900}, left, left, "gleicher Bildschirm");
    expect({7100, 2900}, right, left, "nach rechts");
    expect({700, 2900}, left, right, "nach links");
    expect({7800, 300}, tablet, left, "anderer Faktor, andere Höhe");
    expect({700, 2900}, {1, {0, 0}}, {1, {6400, 0}}, "ohne Skalierung");

    return failures ? 1 : 0;
}
