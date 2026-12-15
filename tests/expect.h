// Gemeinsame Prüfung der Tests: meldet jeden Fall, zählt die Fehler (Ausgabe "ok   " / "FEHLER").
#pragma once

#include <cstdio>

inline int failures = 0;

inline void expect(bool ok, const char *what)
{
    printf("%s  %s\n", ok ? "ok   " : "FEHLER", what);
    failures += !ok;
}
