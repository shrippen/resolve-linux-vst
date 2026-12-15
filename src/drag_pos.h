// Ziehen zwischen Bildschirmen: die reine Umrechnung der Mausposition (Hintergrund in drag.cpp).
// Eigene Datei, damit tests/drag-pos-test.cpp sie ohne Qt und ohne Resolve baut.
#pragma once

#include <cmath>

// Wie QPoint und QHighDpiScaling::ScaleAndOrigin in Qt 5.15.
struct QtPoint {
    int x, y;
};

struct QtScale {
    double factor;
    QtPoint origin;
};

// Qt skaliert jeden Bildschirm um seine eigene Ecke: Die Ecke bleibt, der Abstand zu ihr wird
// durch den Faktor geteilt.
inline QtPoint toPixels(QtPoint p, const QtScale &s)
{
    return {int(std::lround((p.x - s.origin.x) * s.factor)) + s.origin.x,
            int(std::lround((p.y - s.origin.y) * s.factor)) + s.origin.y};
}

inline QtPoint fromPixels(QtPoint p, const QtScale &s)
{
    return {int(std::lround((p.x - s.origin.x) / s.factor)) + s.origin.x,
            int(std::lround((p.y - s.origin.y) / s.factor)) + s.origin.y};
}

// Die Position, aus der Qt mit dem falschen Bildschirm (icon) das richtige Pixel errechnet.
// Beispiel: Faktor 3, Maus bei 6720 auf dem Bildschirm ab 5760, also Pixel 8640. Qt rechnet mit
// dem Bildschirm ab 0: 6720 * 3 = 20160, weit daneben. Mit 2880 kommt 8640 heraus.
inline QtPoint shiftToIcon(QtPoint p, const QtScale &mouse, const QtScale &icon)
{
    return fromPixels(toPixels(p, mouse), icon);
}
