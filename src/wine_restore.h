// Wine-DPI zurücksetzen: Auswertung der Datei mit den Vorwerten ("Prefix<Tab>DPI" je Zeile,
// geschrieben von wine_dpi.cpp), ohne Wine. Das Zurücksetzen
// selbst übergibt der Aufrufer als Funktion; tools/wine-dpi-restore.cpp ruft Wine auf,
// tests/wine-restore-test.cpp zählt nur. Das Lesen nutzt auch wine_dpi.cpp. Eigene
// Datei, damit der Test sie ohne Wine baut.
#pragma once

#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

constexpr int kWineDpiUnset = -1;    // LogPixels war nicht gesetzt (Vorwert in der Datei)
constexpr int kNoRestoreEntry = -2;  // kein Eintrag für das Prefix in der Datei

enum class RestoreResult {
    Done,   // zurückgesetzt: Zeile entfällt
    Skip,   // nichts zu tun (Prefix gibt es nicht mehr): Zeile entfällt
    Failed, // nicht zurückgesetzt: Zeile bleibt für den nächsten Lauf
};

// Setzt die DPI des Prefix auf den Wert des Textes (kWineDpiUnset = war nicht gesetzt).
using RestoreFn = std::function<RestoreResult(const std::string &prefix, const std::string &dpiText)>;

// Eine Zeile der Datei: "Prefix<Tab>DPI-Text". Ohne Tab ist der DPI-Text leer.
struct RestoreLine {
    std::string prefix;
    std::string dpiText;
    bool hasTab;
};

inline RestoreLine splitRestoreLine(const std::string &line)
{
    const size_t tab = line.find('\t');
    if (tab == std::string::npos) {
        return {line, std::string(), false};
    }
    return {line.substr(0, tab), line.substr(tab + 1), true};
}

// Nur eine ganze Zahl gilt, sonst false.
inline bool parseDpiText(const std::string &text, int *dpi)
{
    char *end = nullptr;
    errno = 0;
    const long value = strtol(text.c_str(), &end, 10);
    if (text.empty() || *end != '\0' || errno != 0) {
        return false;
    }
    *dpi = int(value);
    return true;
}

// Inhalt der Datei, leer, wenn sie fehlt oder sich nicht lesen lässt (z. B. ein Ordner).
inline std::string readRestoreFile(const std::string &path)
{
    std::ifstream in(path);
    std::ostringstream content;
    content << in.rdbuf(); // fängt Lesefehler ab, anders als istreambuf_iterator
    return content.str();
}

// Was an den Inhalt anzuhängen ist, um den Vorwert zu merken. Fehlt dort das letzte
// Zeilenende (abgebrochen geschrieben), kommt es davor.
inline std::string restoreLineFor(const std::string &content, const std::string &prefix, int dpi)
{
    const bool open = !content.empty() && content.back() != '\n';
    return (open ? "\n" : "") + prefix + '\t' + std::to_string(dpi) + '\n';
}

// Gemerkter Vorwert des Prefix in der Datei, sonst kNoRestoreEntry. Eine Zeile mit unlesbarem
// Wert zählt nicht; *unreadable sagt, dass es nur eine solche gab.
inline int findRestoreDpi(const std::string &content, const std::string &prefix, bool *unreadable)
{
    *unreadable = false;
    std::istringstream lines(content);
    std::string line;
    while (std::getline(lines, line)) {
        const RestoreLine entry = splitRestoreLine(line);
        if (!entry.hasTab || entry.prefix != prefix) {
            continue;
        }

        int dpi = 0;
        if (parseDpiText(entry.dpiText, &dpi)) {
            *unreadable = false;
            return dpi;
        }
        *unreadable = true;
    }
    return kNoRestoreEntry;
}

// Geht alle Zeilen durch und liefert die, die stehen bleiben (mit Zeilenende). Eine Zeile ohne
// Tab hat einen leeren DPI-Text; leerer Prefix: Zeile entfällt. Eine unvollständige letzte
// Zeile (ohne Zeilenende) zählt nicht, wie bei `read` im bisherigen Starter.
inline std::string linesToKeep(const std::string &content, const RestoreFn &reset)
{
    std::string keep;
    size_t start = 0;
    size_t end;
    while ((end = content.find('\n', start)) != std::string::npos) {
        const std::string line = content.substr(start, end - start);
        start = end + 1;

        const auto [prefix, dpi, hasTab] = splitRestoreLine(line);
        if (prefix.empty()) {
            continue;
        }
        if (reset(prefix, dpi) == RestoreResult::Failed) {
            keep += prefix + '\t' + dpi + '\n';
        }
    }
    return keep;
}
