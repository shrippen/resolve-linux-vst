// Test des VST3-Zustands im Projekt (src/vst3_state.h): Byteformat 'R3VS', Version 1, Länge und
// Daten der Komponente, Länge und Daten des Controllers. Die erwarteten Bytes stehen
// ausgeschrieben da, weil das Format in den Projekten der Nutzer steckt. Läuft ohne Resolve
// (make test; mit -fsanitize=address,undefined prüft es auch das Lesen hinter dem Puffer).
#include "expect.h"
#include "../src/vst3_state.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

using Bytes = std::vector<char>;

Bytes bytes(std::initializer_list<int> l)
{
    Bytes b;
    for (int v : l) {
        b.push_back(char(v));
    }
    return b;
}

Bytes packed(const Bytes &comp, const Bytes &ctrl)
{
    Bytes out;
    vst3::packState(out, comp, ctrl);
    return out;
}

// Liest einen Puffer, der genau size Bytes groß ist (so findet der Sanitizer jedes Lesen dahinter).
// Die Teile zeigen in die Kopie, die bis zum nächsten Aufruf lebt.
bool unpack(const Bytes &src, size_t size, vst3::StateParts *parts)
{
    static Bytes exact;
    exact = Bytes(src.begin(), src.begin() + long(size)); // nicht assign: das behielte den größeren Block
    return vst3::unpackState(exact.data(), long(exact.size()), parts);
}

bool partsAre(const vst3::StateParts &p, const Bytes &comp, const Bytes &ctrl)
{
    return p.compSize == comp.size() && p.ctrlSize == ctrl.size()
           && (comp.empty() || memcmp(p.comp, comp.data(), comp.size()) == 0)
           && (ctrl.empty() || memcmp(p.ctrl, ctrl.data(), ctrl.size()) == 0);
}

// 'R3VS' = 0x52335653, auf x86 little endian: 53 56 33 52.
const Bytes kExpected = bytes({0x53, 0x56, 0x33, 0x52, // Kennung
                               0x01, 0x00, 0x00, 0x00, // Version 1
                               0x03, 0x00, 0x00, 0x00, 0xAA, 0xBB, 0xCC, // Komponente, 3 Byte
                               0x02, 0x00, 0x00, 0x00, 0x11, 0x22}); // Controller, 2 Byte

void testPack()
{
    const Bytes comp = bytes({0xAA, 0xBB, 0xCC}), ctrl = bytes({0x11, 0x22});
    expect(packed(comp, ctrl) == kExpected, "Packen: erwartete Bytes");

    const Bytes empty = bytes({0x53, 0x56, 0x33, 0x52, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    expect(packed({}, {}) == empty, "Packen: leere Teile, 16 Byte");

    Bytes appended = bytes({0x7F});
    vst3::packState(appended, comp, ctrl);
    expect(appended.size() == kExpected.size() + 1 && appended[0] == 0x7F
               && Bytes(appended.begin() + 1, appended.end()) == kExpected,
           "Packen: hängt an, leert nicht");
}

void testRoundTrip()
{
    Bytes big(100000);
    for (size_t i = 0; i < big.size(); ++i) {
        big[i] = char(i * 31);
    }
    const Bytes parts[][2] = {{bytes({1, 2, 3}), bytes({4})}, {{}, bytes({9, 9})}, {bytes({7}), {}}, {{}, {}}, {big, bytes({5})}};
    bool ok = true;
    for (const auto &p : parts) {
        vst3::StateParts got;
        const Bytes chunk = packed(p[0], p[1]);
        ok = ok && unpack(chunk, chunk.size(), &got) && partsAre(got, p[0], p[1]);
    }
    expect(ok, "Hin und zurück: gefüllt, leer, einseitig leer, groß");
}

void testRead()
{
    vst3::StateParts p;
    expect(unpack(kExpected, kExpected.size(), &p) && partsAre(p, bytes({0xAA, 0xBB, 0xCC}), bytes({0x11, 0x22})),
           "Lesen: erwartete Bytes");

    Bytes v2 = kExpected;
    v2[4] = 9;
    expect(unpack(v2, v2.size(), &p) && partsAre(p, bytes({0xAA, 0xBB, 0xCC}), bytes({0x11, 0x22})),
           "Lesen: Version wird nicht geprüft");

    Bytes tail = kExpected;
    tail.push_back(0x55);
    expect(unpack(tail, tail.size(), &p) && partsAre(p, bytes({0xAA, 0xBB, 0xCC}), bytes({0x11, 0x22})),
           "Lesen: Daten nach dem Controller-Teil werden übergangen");

    Bytes magic = kExpected;
    magic[0] = 0x54;
    expect(!unpack(magic, magic.size(), &p), "Lesen: falsche Kennung");
    expect(!vst3::unpackState(nullptr, 0, &p), "Lesen: kein Puffer");
    expect(!vst3::unpackState(kExpected.data(), -1, &p), "Lesen: negative Größe");
}

// Jede Kürzung eines gültigen Chunks muss abgelehnt werden; nur der volle Chunk ist gültig.
void testTruncated()
{
    const Bytes full = packed(bytes({1, 2, 3, 4, 5}), bytes({6, 7, 8}));
    bool ok = true;
    for (size_t n = 0; n < full.size(); ++n) {
        vst3::StateParts p;
        ok = ok && !unpack(full, n, &p);
    }
    expect(ok, "Abgeschnitten an jeder Länge 0 .. n-1: abgelehnt");

    vst3::StateParts p;
    expect(unpack(full, full.size(), &p), "Voller Chunk: gelesen");

    const Bytes none = packed({}, {});
    ok = true;
    for (size_t n = 0; n < none.size(); ++n) {
        ok = ok && !unpack(none, n, &p);
    }
    expect(ok && unpack(none, none.size(), &p), "Leerer Chunk: nur voll gültig");
}

// Längen, die nicht zum Puffer passen: negativ, größer als der Rest, am Rand von int32.
void testLengths()
{
    const int32_t lengths[] = {-1, INT32_MIN, 4, 5, 1000, INT32_MAX - 11, INT32_MAX - 15, INT32_MAX};
    bool ok = true;
    for (int32_t len : lengths) {
        Bytes chunk = packed(bytes({1, 2, 3}), bytes({4, 5}));
        vst3::StateParts p;
        Bytes a = chunk;
        memcpy(a.data() + 8, &len, 4); // Länge der Komponente
        ok = ok && !unpack(a, a.size(), &p);
        Bytes b = chunk;
        memcpy(b.data() + 8 + 4 + 3, &len, 4); // Länge des Controllers
        ok = ok && !unpack(b, b.size(), &p);
    }
    expect(ok, "Längen negativ, zu groß, nahe INT32_MAX: abgelehnt");

    // Länge der Komponente reicht genau bis ans Ende: kein Platz mehr für die Controller-Länge.
    Bytes edge = packed(bytes({1, 2, 3}), {});
    const int32_t toEnd = 3 + 4;
    memcpy(edge.data() + 8, &toEnd, 4);
    vst3::StateParts p;
    expect(!unpack(edge, edge.size(), &p), "Komponente bis ans Ende: abgelehnt");
}

} // namespace

int main()
{
    testPack();
    testRoundTrip();
    testRead();
    testTruncated();
    testLengths();
    printf(failures ? "%d Fehler\n" : "alle Tests bestanden\n", failures);
    return failures ? 1 : 0;
}
