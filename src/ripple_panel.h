// Tangent Ripple: die Schleife zwischen Gerät und Resolve (Hintergrund in ripple.cpp).
#pragma once

// Öffnet den Ripple, -1 wenn keiner da ist.
using OpenDevice = int (*)();

// Lauscht unter path und gibt Resolve den Ripple als Panel, bis stop lesbar wird. Legt Resolve auf,
// wartet sie auf die nächste Verbindung; ist der Ripple abgezogen, bis open ihn wieder findet.
// false, wenn der Socket nicht zu öffnen war.
bool servePanel(const char *path, int stop, OpenDevice open);
