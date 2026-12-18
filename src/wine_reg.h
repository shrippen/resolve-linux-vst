// Wine-Aufruf der Wine-DPI: liest, schreibt und löscht LogPixels in der Registry eines Prefix
// über `wine reg` und startet ein kleines Wine-Programm (fixWineBaseDpi). Kennt weder Resolve
// noch die Entscheidung, welchen Wert ein Plugin bekommt (wine_dpi.cpp); darum baut
// wine-dpi-restore nur diese Datei ein.
#pragma once

#include <string>

constexpr int kWineQueryFailed = -2; // `wine reg query` war nicht möglich

// Aktueller Wert; kWineDpiUnset (wine_restore.h) = nicht gesetzt, kWineQueryFailed = Abfrage
// nicht möglich.
int queryWineDpi(const std::string &prefix);

// Schreibt die DPI des Prefix.
bool writeWineDpi(const std::string &prefix, int dpi);

// Legt die Basis-DPI der Wine-Sitzung auf den aktuellen Wert fest: Wine ab 9.22 liest sie erst
// mit dem ersten Programm, das die Anzeige benutzt, `wine reg` tut das nicht.
bool fixWineBaseDpi(const std::string &prefix);

// Setzt die Wine-DPI auf einen gemerkten Vorwert zurück (Aufrufer: wine-dpi-restore);
// kWineDpiUnset löscht den Wert.
bool restoreWineDpi(const std::string &prefix, int dpi);
