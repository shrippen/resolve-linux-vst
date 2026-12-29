// Eingriffe in Code und Datenstrukturen von Resolve, die kein Feature allein braucht: einen
// Sprung in Resolves Programmcode schreiben (Lader, Scanner, AAC), Funktionen des Programms
// über ihre Namen umleiten (Namen in sites.h) und Tabellen (std::map) aus Resolves
// C++-Bibliothek lesen und in sie einfügen (Scanner, AAC). Die Byte-Muster zum Finden der
// Stellen stehen allein in sites.cpp.
#pragma once

#include <cstddef>
#include <cstdint>

#include "sites.h"

constexpr size_t kJumpRaxLen = 12;      // movabs rax, dest; jmp rax
constexpr size_t kJumpIndirectLen = 14; // jmp [rip+0]; dq dest

// Baut `movabs rax, dest; jmp rax` (kJumpRaxLen Byte) nach out.
void buildJumpRax(void *dest, uint8_t *out);

// Baut `jmp [rip+0]; dq dest` (kJumpIndirectLen Byte) nach out, die restlichen Bytes bis
// len sind int3. Verändert kein Register. len muss mindestens kJumpIndirectLen sein.
void buildJumpIndirect(void *dest, uint8_t *out, size_t len);

// Schreibt `len` Bytes Code nach `addr`: Seiten beschreibbar machen, kopieren, wieder
// schützen, Befehlszwischenspeicher leeren. Bei false (mprotect fehlgeschlagen) steht der
// Fehler in errno und nichts ist geschrieben.
bool writeCode(uintptr_t addr, const uint8_t *code, size_t len);

// Überschreibt den Anfang von `target` mit buildJumpRax. Der Grund eines Fehlschlags
// ("mprotect: <strerror>") kommt ins Protokoll (log.h).
bool patchJumpRax(uintptr_t target, void *dest);

// Überschreibt `len` Bytes (14 bis 32) ab `addr` mit buildJumpIndirect. Fehlschläge wie bei
// patchJumpRax, dazu eine Länge außerhalb von 14 bis 32.
bool patchJumpIndirect(uintptr_t addr, size_t len, void *dest);

// Kopiert `len` Byte ab `addr` in eigenen ausführbaren Speicher und hängt einen Sprung auf
// addr+len an: Aufrufbar wie das Original, auch wenn dessen Anfang überschrieben ist. Die Bytes
// dürfen keinen RIP-Bezug und keine Sprünge haben (Aufrufer prüft das). nullptr bei Fehler
// (Grund im Protokoll). Der Speicher wird nie freigegeben.
void *buildTrampoline(uintptr_t addr, size_t len);

// Eine Funktion in Resolves Programmdatei (Symbolname, siehe sites.h) und ihr Ersatz.
struct Redirect {
    const char *name;
    void *replacement; // nullptr: diese Funktion nicht umleiten
};

// Soll umgeleitet werden? Nur mit gefundenem Symbol (addr != 0), einem Ersatz und wenn nicht
// schon der Ersatz an der Stelle liegt.
bool redirectWanted(uintptr_t addr, const void *replacement);

// Leitet jede Funktion von `list` im geöffneten Executable `elf` (Pfad `exe` fürs Log) auf
// ihren Ersatz um (Sprung an den Anfang) und protokolliert je Umleitung
// "<exe>: <Name> bei <Adresse> umgeleitet" bzw. "NICHT umgeleitet". Ist das Executable ein PIE
// oder fehlt ein Symbol, geschieht dafür nichts.
void redirectFunctions(const ElfFile &elf, const char *exe, const Redirect *list, size_t count);

// Ersetzt im Hauptprogramm (nicht in seinen Bibliotheken) die eingebundene Funktion `name`:
// Seine Aufrufe landen bei `replacement`. false, wenn es sie nicht einbindet.
bool replaceImport(const char *name, void *replacement);

// Das Original einer Funktion, die die Bibliothek durch ihr Symbol ersetzt; nullptr, wenn es fehlt.
// Resolve lädt seine Bibliotheken global, dort findet RTLD_NEXT es. Programme, die das Preload erben
// und `library` erst mit dlopen laden (Python mit PyQt5), haben es nicht global: dann die schon
// geladene Bibliothek.
void *originalOf(const char *name, const char *library);

// libc++ std::vector<uint8_t>.
struct ByteVector {
    uint8_t *begin, *end, *capacity;
};

// libc++ __tree_node<pair<const K, int>> und std::map: begin, end_node (nur left = Wurzel),
// size. K ist uint32_t (AAC) oder int (Kategorien des Laders); beide 4 Byte, gleiche Bits. Der Schlüssel liegt ab 0x1c, der Wert ab 0x20; stimmt das nicht mehr,
// bricht der Bau ab.
struct MapNode {
    MapNode *left, *right, *parent;
    bool black;
    uint32_t key;
    int value;
};
static_assert(offsetof(MapNode, key) == 0x1c && offsetof(MapNode, value) == 0x20);

struct MapHeader {
    MapNode *begin;
    MapNode *root;
    size_t size;
    MapNode *endNode() { return reinterpret_cast<MapNode *>(&root); }
};

// Besucht jeden Eintrag in aufsteigender Schlüsselfolge.
using MapVisit = void (*)(uint32_t key, int value, void *ctx);
void mapEach(const MapHeader *map, MapVisit visit, void *ctx);

// Schreibt die Einträge in aufsteigender Folge nach keys/values und liefert ihre Zahl; bei mehr
// als `max` Einträgen -1 (dann sind keys/values bis max gefüllt).
int mapCollect(const MapHeader *map, uint32_t *keys, int *values, int max);

// Trägt key → value ein (Knoten mit malloc; libc++ gibt ihn mit operator delete = free frei),
// pflegt begin und size und gleicht den Baum aus. Ein vorhandener Schlüssel wird nicht geprüft.
void mapInsert(MapHeader *map, uint32_t key, int value);
