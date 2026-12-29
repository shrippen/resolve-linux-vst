// Tangent Ripple: die Schleife zwischen Gerät und Resolve (Hintergrund in ripple.cpp).
#pragma once

// Öffnet den Ripple, -1 wenn keiner da ist.
using OpenDevice = int (*)();

// Gibt Resolve am Socket app den Ripple als Panel, bis stop lesbar wird oder Resolve auflegt.
// device: der schon offene Ripple; die Schleife schließt ihn. Abgezogen wartet sie, bis open ihn
// wieder findet.
void servePanel(int app, int stop, int device, OpenDevice open);
