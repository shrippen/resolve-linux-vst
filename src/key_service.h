// Die Frage an klecks-key, die Grafikkarte für einen Moment zu räumen. Sein Protokoll steht in dessen PROTOCOL.md.
#pragma once

#include <string>

// Bittet den Dienst in `folder` (klecks-keys Ordner zur Laufzeit), sein Modell von der Karte zu nehmen. false: Er
// läuft nicht, hat zu tun oder kennt die Frage nicht. Wartet, bis die Karte frei ist, je Antwort höchstens 10 s.
bool askToPark(const std::string &folder);
