// Test der Auswertung der Vorwert-Datei (src/wine_restore.h): welche Zeilen nach dem
// Zurücksetzen bleiben. Läuft ohne Wine (make test).
#include "../src/wine_restore.h"
#include "expect.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {

void testSplit()
{
    const RestoreLine split = splitRestoreLine("/a b\t144");
    expect(split.prefix == "/a b" && split.dpiText == "144", "Zeile: Prefix und Text");
    expect(splitRestoreLine("/a").dpiText.empty() && splitRestoreLine("/a").prefix == "/a", "Zeile ohne Tab");
    expect(!splitRestoreLine("/a").hasTab && splitRestoreLine("/a\t").hasTab, "Tab erkannt, auch ohne Text");
    expect(splitRestoreLine("/a\t1\t2").dpiText == "1\t2", "nur der erste Tab trennt");
}

void testParse()
{
    int dpi = 0;
    expect(parseDpiText("192", &dpi) && dpi == 192, "Zahl");
    expect(parseDpiText("-1", &dpi) && dpi == kWineDpiUnset, "-1");
    expect(!parseDpiText("", &dpi), "leer scheitert");
    expect(!parseDpiText("abc", &dpi), "Text scheitert");
    expect(!parseDpiText("12abc", &dpi), "Rest scheitert");
}

void testRead()
{
    expect(readRestoreFile("/gibt/es/nicht").empty(), "fehlende Datei: leer");
    expect(readRestoreFile("/").empty(), "Ordner statt Datei: leer, kein Absturz");
}

void testAppend()
{
    expect(restoreLineFor("", "/a", 120) == "/a\t120\n", "Anhängen an leere Datei");
    expect(restoreLineFor("/b\t96\n", "/a", kWineDpiUnset) == "/a\t-1\n", "Anhängen nach ganzer Zeile");
    expect(restoreLineFor("/a\tabc", "/a", 120) == "\n/a\t120\n", "Anhängen nach abgebrochener Zeile");
}

void testFind()
{
    bool bad = true;
    expect(findRestoreDpi("/b\t96\n/a\t192\n", "/a", &bad) == 192 && !bad, "Vorwert gefunden");
    expect(findRestoreDpi("/a\t-1\n", "/a", &bad) == kWineDpiUnset && !bad, "Vorwert: war nicht gesetzt");
    expect(findRestoreDpi("/b\t96\n", "/a", &bad) == kNoRestoreEntry && !bad, "kein Eintrag");
    expect(findRestoreDpi("/a\tabc\n", "/a", &bad) == kNoRestoreEntry && bad, "unlesbar: gilt als kein Eintrag");
    expect(findRestoreDpi("/a\t\n", "/a", &bad) == kNoRestoreEntry && bad, "leerer Wert: gilt als kein Eintrag");
    expect(findRestoreDpi("/a\t96\n/a\t144\n", "/a", &bad) == 96 && !bad, "zwei Einträge: der ältere gilt, er ist der Wert vor Resolve");
    expect(findRestoreDpi("/a\tabc\n/a\t144\n", "/a", &bad) == 144 && !bad, "spätere gültige Zeile zählt");
}

} // namespace

int main()
{
    std::vector<std::string> seen;
    auto fake = [&](const std::string &prefix, int dpi) {
        seen.push_back(prefix + "=" + std::to_string(dpi));
        if (prefix == "/gone") {
            return RestoreResult::Skip;
        }
        return prefix.compare(0, 4, "/bad") == 0 ? RestoreResult::Failed : RestoreResult::Done;
    };

    expect(linesToKeep("", fake).empty() && seen.empty(), "leere Datei: nichts");

    const std::string all = linesToKeep("/a\t192\n/b\t-1\n", fake);
    expect(all.empty() && seen.size() == 2, "alle zurückgesetzt: nichts bleibt");
    expect(seen.size() == 2 && seen[0] == "/a=192" && seen[1] == "/b=-1", "Prefix und Wert (-1) kommen an");

    expect(linesToKeep("/gone\t96\n", fake).empty(), "Prefix weg: Zeile entfällt");
    expect(linesToKeep("/bad\t144\n", fake) == "/bad\t144\n", "Fehlschlag: Zeile bleibt");
    expect(linesToKeep("/a\t1\n/bad\t-1\n/b\t2\n/bad2\t3\n", fake) == "/bad\t-1\n/bad2\t3\n",
           "gemischt: nur die gescheiterten bleiben");
    expect(linesToKeep("\t96\n/a\t1\n", fake).empty(), "leerer Prefix: Zeile entfällt");
    seen.clear();
    expect(linesToKeep("/bad\t1", fake) == "/bad\t1\n" && seen.size() == 1 && seen[0] == "/bad=1",
           "letzte Zeile ohne Zeilenende zählt");
    expect(linesToKeep("/bad\tabc\n", fake).empty(), "beschädigte Zeile entfällt, bleibt nicht stehen");
    expect(linesToKeep("/bad\n/bad2\t\n", fake).empty(), "Zeile ohne Zahl entfällt");

    seen.clear();
    linesToKeep("/a\n", fake);
    expect(seen.empty(), "Zeile ohne Tab: beschädigt, entfällt");

    testSplit();
    testParse();
    testFind();
    testRead();
    testAppend();

    printf("%s\n", failures ? "FEHLGESCHLAGEN" : "alles ok");
    return failures ? 1 : 0;
}
