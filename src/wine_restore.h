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
#include <vector>

constexpr int kWineDpiUnset = -1;    // LogPixels war nicht gesetzt (Vorwert in der Datei)
constexpr int kNoRestoreEntry = -2;  // kein Eintrag für das Prefix in der Datei

enum class RestoreResult {
    Done,   // zurückgesetzt: Zeile entfällt
    Skip,   // nichts zu tun (Prefix gibt es nicht mehr): Zeile entfällt
    Failed, // nicht zurückgesetzt: Zeile bleibt für den nächsten Lauf
};

// Setzt die DPI des Prefix auf den Wert (kWineDpiUnset = war nicht gesetzt).
using RestoreFn = std::function<RestoreResult(const std::string &prefix, int dpi)>;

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

// Ein Eintrag der Datei. valid: Tab da und der DPI-Text eine ganze Zahl; sonst ist die Zeile
// beschädigt und zählt auf beiden Seiten (Bibliothek, Zurücksetzen) nicht.
struct RestoreEntry {
    std::string prefix;
    int dpi;
    bool valid;
};

// Zerlegt die Datei in Einträge, Zeile für Zeile. Zeilen ohne Prefix entfallen. Die letzte Zeile
// zählt auch ohne Zeilenende: Der Vorwert wurde gemerkt, nur das Zeilenende fehlt.
inline std::vector<RestoreEntry> parseRestoreFile(const std::string &content)
{
    std::vector<RestoreEntry> entries;
    std::istringstream lines(content);
    std::string line;
    while (std::getline(lines, line)) {
        const RestoreLine split = splitRestoreLine(line);
        if (split.prefix.empty()) {
            continue;
        }

        int dpi = 0;
        const bool valid = split.hasTab && parseDpiText(split.dpiText, &dpi);
        entries.push_back({split.prefix, dpi, valid});
    }
    return entries;
}

// Gemerkter Vorwert des Prefix in der Datei, sonst kNoRestoreEntry. Eine beschädigte Zeile
// zählt nicht; *unreadable sagt, dass es nur eine solche gab.
inline int findRestoreDpi(const std::string &content, const std::string &prefix, bool *unreadable)
{
    *unreadable = false;
    int found = kNoRestoreEntry;
    for (const RestoreEntry &entry : parseRestoreFile(content)) {
        if (entry.prefix != prefix) {
            continue;
        }
        if (entry.valid) {
            found = entry.dpi;
            *unreadable = false;
            continue;
        }
        *unreadable = found == kNoRestoreEntry;
    }
    return found;
}

// Setzt jeden gültigen Eintrag zurück und liefert die Zeilen, die stehen bleiben (mit
// Zeilenende). Beschädigte Zeilen entfallen.
inline std::string linesToKeep(const std::string &content, const RestoreFn &reset)
{
    std::string keep;
    for (const RestoreEntry &entry : parseRestoreFile(content)) {
        if (!entry.valid) {
            continue;
        }
        if (reset(entry.prefix, entry.dpi) == RestoreResult::Failed) {
            keep += entry.prefix + '\t' + std::to_string(entry.dpi) + '\n';
        }
    }
    return keep;
}
