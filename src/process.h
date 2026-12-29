// Welches Programm läuft die Bibliothek, wo liegt sie, was ist abgeschaltet? Das Programm wird
// einmal gelesen, hier; die Dateien vergleichen nur.
#pragma once

#include <string>

// Programmnamen (Basename von /proc/self/exe).
constexpr const char *kProgResolve = "resolve";
constexpr const char *kProgScanner = "VstScanner";
// Ausnahme: Das Testwerkzeug lädt wie Resolve, auch mit Wine-DPI (tests/wine-dpi.sh).
// Es zählt nur in loadsLikeResolve, nicht bei AAC und NEV.
constexpr const char *kProgEditorTest = "editor-test";

// Pfad des laufenden Programms, leer wenn nicht lesbar.
const char *exePath();

// Basename des laufenden Programms, leer wenn nicht lesbar.
const char *programName();

// Das Hauptprogramm ist genau resolve (AAC, N-RAW, Ziehen, Ripple, VRAM-Reserve).
bool isResolveMain();

// Lädt Plugins wie Resolve: resolve, VstScanner oder editor-test (Wine-DPI, Zahlenformat).
bool loadsLikeResolve();

// Ordner dieser Bibliothek (Verknüpfungen aufgelöst), in einem Testprogramm der des Programms;
// leer, wenn nicht lesbar.
std::string libraryDir();

// Ein Teil der Bibliothek ist abgeschaltet: Die Umgebungsvariable steht auf 0.
bool switchedOff(const char *variable);
