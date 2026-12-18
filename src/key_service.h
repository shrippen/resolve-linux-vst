// Alles, was die VRAM-Reserve von klecks-key liest oder fragt: seine Reserve-Datei, was es auf der Karte hält, die
// Bitte, sie zu räumen. Sein Protokoll steht in dessen PROTOCOL.md.
#pragma once

#include "vram_rule.h"

#include <cstddef>

// Die Reserve, wenn klecks-key lebt und eine Reserve geschrieben hat.
bool readReserve(Reserve *out);

// Was der Prozess `pid` auf der Karte `card` (PCI-Bus-Id) belegt, 0 wenn unbekannt.
size_t usedBy(unsigned pid, const char *card);

// Bittet klecks-key, sein Modell von der Karte zu nehmen. false: Es läuft nicht, hat zu tun oder kennt die Frage
// nicht. Wartet, bis die Karte frei ist, je Antwort höchstens 10 s.
bool askToPark();
