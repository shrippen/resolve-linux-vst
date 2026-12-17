// Test der Mustersuche (src/sites.cpp) an selbst gebautem Code: dieselben Befehle wie in
// Resolve 21.1.1, an anderen Adressen und mit anderen Sprungweiten. Prüft, dass alle Ziele
// aus den Befehlen berechnet werden (nicht aus festen Abständen) und dass mehrdeutige oder
// veränderte Stellen abgelehnt werden. Läuft ohne Resolve (make test).
#include "../src/sites.h"
#include "expect.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace {

constexpr uintptr_t kBase = 0x400000;

struct Code {
    std::vector<uint8_t> bytes = std::vector<uint8_t>(0x4000, 0xcc);

    void put(uintptr_t addr, std::initializer_list<uint8_t> b) { memcpy(&bytes[addr - kBase], b.begin(), b.size()); }
    void rel32(uintptr_t at, uintptr_t target, uintptr_t next)
    {
        int32_t d = int32_t(target - next);
        memcpy(&bytes[at - kBase], &d, 4);
    }
    CodeImage image() const { return {bytes.data(), kBase, bytes.size()}; }
};

// Adressen im Testcode
constexpr uintptr_t kFlacCmp = 0x401000;   // cmp r12d, 'flac'; je kFlacBranch
constexpr uintptr_t kWindow = 0x401040;    // mov rbx, rax; test; sete; cmp r12d, 'alac' …
constexpr uintptr_t kSwitch = kWindow + 9; // ab dem cmp
constexpr uintptr_t kAlac = kSwitch + 14;
constexpr uintptr_t kFlacBranch = 0x401080; // test rax, rax; je verwerfen; mov rbx, rax
constexpr uintptr_t kFfmpeg = kFlacBranch + 8;
constexpr uintptr_t kDiscard = 0x4010a0;
constexpr uintptr_t kRootLoad = 0x402000; // mov r8, [rip+…]
constexpr uintptr_t kLea = 0x402020;      // lea r13, [rip+…]
constexpr uintptr_t kFindDecoder = 0x402100;
constexpr uintptr_t kCodec = 0x402180;
constexpr uintptr_t kCodecOther = 0x402300;
constexpr uintptr_t kMap = 0x29000000;

Code buildCode()
{
    Code c;
    c.put(kFlacCmp, {0x41, 0x81, 0xfc, 0x63, 0x61, 0x6c, 0x66, 0x74, uint8_t(kFlacBranch - (kFlacCmp + 9))});
    c.put(kWindow, {0x48, 0x89, 0xc3, 0x48, 0x85, 0xc0, 0x0f, 0x94, 0xc0, 0x41, 0x81, 0xfc, 0x63, 0x61, 0x6c, 0x61, 0x0f,
                    0x95, 0xc1, 0x08, 0xc1, 0x75, uint8_t(kDiscard - kAlac)});
    c.put(kAlac, {0xbf, 0xe0, 0x00, 0x00, 0x00});
    c.put(kFlacBranch, {0x48, 0x85, 0xc0, 0x74, uint8_t(kDiscard - (kFlacBranch + 5)), 0x48, 0x89, 0xc3});
    c.put(kFfmpeg, {0xbf, 0xe0, 0x00, 0x00, 0x00});
    c.put(kDiscard, {0xb0, 0x01});

    c.put(kRootLoad, {0x4c, 0x8b, 0x05});
    c.rel32(kRootLoad + 3, kMap + 8, kRootLoad + 7);
    c.put(kLea, {0x4c, 0x8d, 0x2d});
    c.rel32(kLea + 3, kMap + 8, kLea + 7);
    c.put(kFindDecoder, {0x41, 0x8b, 0x7d, 0x20, 0xe8, 0, 0, 0, 0});
    c.put(kCodec, {0x41, 0x8b, 0x4d, 0x20, 0x81, 0xf9, 0x10, 0x50, 0x01, 0x00, 0x74, 0x0c, 0x81, 0xf9, 0x0c, 0x50, 0x01,
                   0x00, 0x0f, 0x85});
    c.rel32(kCodec + 20, kCodecOther, kCodec + 24);
    return c;
}

} // namespace

// Die Symbolliste des VstScanners: eine Liste für Lader, Scanner-Teil und resolve-check.
void testScannerSymbols()
{
    constexpr size_t kCount = sizeof kScannerSymbols / sizeof *kScannerSymbols;
    expect(kCount == 6, "sechs Symbole im VstScanner");

    bool unique = true;
    bool mangled = true;
    for (size_t i = 0; i < kCount; ++i) {
        mangled = mangled && strncmp(kScannerSymbols[i], "_ZN", 3) == 0;
        for (size_t j = i + 1; j < kCount; ++j) {
            unique = unique && strcmp(kScannerSymbols[i], kScannerSymbols[j]) != 0;
        }
    }
    expect(unique, "Symbole ohne Doppelte");
    expect(mangled, "alle Symbole sind C++-Namen (_ZN...)");

    auto listed = [&](const char *name) {
        for (const char *s : kScannerSymbols) {
            if (strcmp(s, name) == 0) {
                return true;
            }
        }
        return false;
    };
    expect(listed(kSymLoad) && listed(kSymClose), "Load und Close in der Liste");
    expect(listed(kSymMaskIn) && listed(kSymMaskOut), "Kategorie-Funktionen in der Liste");
    expect(listed(kSymMaskTable) && listed(kSymMapTable), "Kategorie-Tabellen in der Liste");
}

// REDR3D-x64.so: der Anfang der Dekodierfunktion von fastticolib.
void testNrawSites()
{
    const uint8_t prolog[] = {0x48, 0x83, 0xec, 0x60, 0x66, 0x0f, 0xef, 0xc0, 0x64, 0x48, 0x8b, 0x04, 0x25, 0x28, 0x00,
                              0x00, 0x00, 0x48, 0x89, 0x44, 0x24, 0x50, 0x31, 0xc0, 0x48, 0x8b, 0x44, 0x24, 0x68, 0x4c,
                              0x89, 0x4c, 0x24, 0x08, 0x0f, 0x11, 0x44, 0x24, 0x10, 0x48, 0xc7, 0x44, 0x24, 0x20, 0x00,
                              0x00, 0x00, 0x00};
    constexpr uintptr_t kDecode = 0x401234;
    Code code;
    memcpy(&code.bytes[kDecode - kBase], prolog, sizeof prolog);

    NrawSites s;
    std::string error;
    expect(findNrawSites(code.image(), &s, &error), ("N-RAW: Stelle gefunden " + error).c_str());
    expect(s.decode == kDecode, "N-RAW: Anfang der Dekodierfunktion");

    Code twice = code;
    memcpy(&twice.bytes[0x2000], prolog, sizeof prolog);
    expect(!findNrawSites(twice.image(), &s, &error), "N-RAW: doppelte Stelle abgelehnt");

    Code changed = code;
    changed.bytes[kDecode - kBase + 30] ^= 1;
    expect(!findNrawSites(changed.image(), &s, &error) && !error.empty(), "N-RAW: verändertes Muster abgelehnt");
}

// Aufrufe für GPU-Speicher wie in Resolve 21.2.2: call über die PLT, danach die Fehlerprüfung.
constexpr uintptr_t kPlt = 0x403000, kGot = 0x500000;
constexpr uintptr_t kCalls[] = {0x401000, 0x401100, 0x401200};

Code vramCode()
{
    Code code;
    for (size_t k = 0; k < kVramCalls; ++k) {
        const uintptr_t stub = kPlt + 16 * k, call = kCalls[k];
        code.put(stub, {0xff, 0x25});
        code.rel32(stub + 2, kGot + 8 * k, stub + 6);
        code.put(call, {0xe8, 0, 0, 0, 0, 0x85, 0xc0, 0x0f, 0x84, 9, 9, 0, 0, 0x41, 0x89, 0xc4, 0xe8, 5, 6, 7, 8, 0x84, 0xc0});
        code.rel32(call + 1, stub, call + 5);
    }
    code.put(kCalls[0] + 5, {0x85, 0xc0, 0x74, 0x62, 0x89, 0xc5, 0xe8, 5, 6, 7, 8, 0x84, 0xc0}); // kurzer Sprung
    return code;
}

void testVramSites()
{
    const uintptr_t slots[kVramCalls] = {kGot, kGot + 8, kGot + 16};
    VramSites s;
    std::string error;
    expect(findVramSites(vramCode().image(), slots, &s, &error), ("GPU-Speicher: Aufrufe gefunden " + error).c_str());
    expect(s.after[0] == kCalls[0] + 5 && s.after[2] == kCalls[2] + 5, "GPU-Speicher: Rücksprungadressen");

    Code red = vramCode(); // wie im Speicher des RED-Decoders: Fehler merken, weiter
    red.put(kCalls[1] + 5, {0x89, 0xc5, 0x48, 0x89, 0xdf});
    expect(!findVramSites(red.image(), slots, &s, &error) && error == kVramFunctions[1], "GPU-Speicher: eine Stelle anders");

    Code twice = vramCode();
    memcpy(&twice.bytes[0x1300], &twice.bytes[kCalls[2] - kBase], 23);
    twice.rel32(0x401301, kPlt + 32, 0x401305);
    expect(!findVramSites(twice.image(), slots, &s, &error), "GPU-Speicher: doppelte Stelle abgelehnt");

    const uintptr_t others[kVramCalls] = {kGot + 80, kGot + 88, kGot + 96};
    expect(!findVramSites(vramCode().image(), others, &s, &error), "GPU-Speicher: nur fremde Funktionen passen");
}

int main()
{
    testVramSites();
    testNrawSites();
    testScannerSymbols();
    const Code code = buildCode();
    AacSites s;
    std::string error;
    const bool found = findAacSites(code.image(), &s, &error);
    expect(found, ("alle Stellen gefunden " + error).c_str());
    expect(s.switchAt == kSwitch, "Weiche");
    expect(s.switchAlac == kAlac, "Zweig alac");
    expect(s.switchFfmpeg == kFfmpeg, "Zweig FFmpeg (über den flac-Vergleich)");
    expect(s.switchDiscard == kDiscard, "Verwerfen (Sprungziel des jne)");
    expect(s.codecAt == kCodec, "Decoder");
    expect(s.codecExtradata == kCodec + 24, "extradata");
    expect(s.codecOther == kCodecOther, "sonst (Sprungziel des jne rel32)");
    expect(s.codecMap == kMap, "Tabelle (Endknoten − 8)");

    Code twice = code;
    twice.put(0x403000, {0x41, 0x8b, 0x4d, 0x20, 0x81, 0xf9, 0x10, 0x50, 0x01, 0x00, 0x74, 0x0c, 0x81, 0xf9, 0x0c, 0x50,
                         0x01, 0x00, 0x0f, 0x85, 0, 0, 0, 0});
    expect(!findAacSites(twice.image(), &s, &error), "doppelte Stelle abgelehnt");

    Code changed = code;
    changed.put(kAlac, {0xbf, 0xf0}); // anderer Decoder als im flac-Zweig
    expect(!findAacSites(changed.image(), &s, &error), "verschiedene Zweige abgelehnt");

    Code otherMap = code;
    otherMap.rel32(kRootLoad + 3, kMap + 0x100, kRootLoad + 7);
    expect(!findAacSites(otherMap.image(), &s, &error), "Wurzel und Endknoten verschieden abgelehnt");

    uintptr_t hits[4];
    expect(findConstant(code.image(), 0x616c6163, hits, 4) == 1 && hits[0] == kSwitch + 3, "Konstante 'alac'");

    const ElfFile self("/proc/self/exe");
    expect(self.contains("Konstante 'alac'"), "Text in der Datei gefunden");
    char missing[] = "fehlt überall"; // erst zur Laufzeit gedreht, sonst stünde der Text in der Datei
    for (volatile size_t i = 0; i < 2; ++i) {
        missing[i] = char(missing[i] + 1);
    }
    expect(!self.contains(missing), "fehlender Text nicht gefunden");

    return failures ? 1 : 0;
}
