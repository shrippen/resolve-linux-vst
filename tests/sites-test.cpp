// Test der Mustersuche (src/sites.cpp) an selbst gebautem Code: dieselben Befehle wie in
// Resolve 21.1.1, an anderen Adressen und mit anderen Sprungweiten. Prüft, dass alle Ziele
// aus den Befehlen berechnet werden (nicht aus festen Abständen) und dass mehrdeutige oder
// veränderte Stellen abgelehnt werden. Läuft ohne Resolve (make test).
#include "../src/sites.h"
#include "expect.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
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

// QuickTime-Leser: Eintrag von 'ac-3' (kurzer Sprung) und 'ec-3' (weiter Sprung) in die Spur.
constexpr uintptr_t kAc3Entry = 0x401100, kEac3Entry = 0x401000, kAc3Next = 0x401140;

Code ac3Code()
{
    Code code;
    code.put(kAc3Entry, {0xc7, 0x83, 0x18, 0x02, 0, 0, 0x33, 0x2d, 0x63, 0x61, 0xba, 0x33, 0x2d, 0x63, 0x61, 0xeb,
                         uint8_t(kAc3Next - (kAc3Entry + 17))});
    code.put(kEac3Entry, {0xc7, 0x83, 0x18, 0x02, 0, 0, 0x33, 0x2d, 0x63, 0x65, 0xba, 0x33, 0x2d, 0x63, 0x65, 0xe9});
    code.rel32(kEac3Entry + 16, kAc3Next, kEac3Entry + 20);
    return code;
}

void testAc3Sites()
{
    Ac3Sites s;
    std::string error;
    expect(findAc3Sites(ac3Code().image(), &s, &error), ("AC-3: Einträge gefunden " + error).c_str());
    expect(s.ac3At == kAc3Entry && s.eac3At == kEac3Entry && s.next == kAc3Next, "AC-3: Adressen und gemeinsames Ziel");

    Code apart = ac3Code();
    apart.rel32(kEac3Entry + 16, kAc3Next + 8, kEac3Entry + 20);
    expect(!findAc3Sites(apart.image(), &s, &error), "AC-3: verschiedene Ziele abgelehnt");
}

// MKV-Leser und Decoderklasse, dieselben Befehle wie in Resolve 21.2.2 an anderen Adressen.
constexpr uintptr_t kMkvId = 0x401000, kMkvAc3 = 0x401080, kMkvFirst = 0x401100, kMkvParse = 0x401200;
constexpr uintptr_t kMkvPool = 0x403800, kMkvRelease = 0x403900, kMkvMp3 = 0x403a00, kMkvAc3Parser = 0x402000;
constexpr uintptr_t kMkvInfo = 0x402100, kMkvLookup = 0x402200, kMkvDescription = 0x402300, kMkvExtension = 0x402380;
constexpr uintptr_t kMkvRead = 0x402500, kMkvPreroll = 0x402600, kMkvNoPreroll = 0x402700, kMkvLoop = 0x402800;

Code mkvCode()
{
    Code c;
    c.put(kMkvId, {0x41, 0x0f, 0xb6, 0x4c, 0x24, 0x78, 0xf6, 0xc1, 0x01, 0x74, 0x0a, 0x49, 0x8b, 0x94, 0x24, 0x80, 0, 0, 0,
                   0xeb, 0x07, 0x89, 0xca, 0xd0, 0xea, 0x0f, 0xb6, 0xd2, 0x48, 0x83, 0xc2, 0xfb});
    c.put(kMkvAc3, {0xb8, 3, 0, 0, 0, 0x31, 0xdb, 0x48, 0x8d, 0x4c, 0x24, 0x38});
    c.put(kMkvFirst, {0x45, 0x85, 0xf6, 0x0f, 0x85, 1, 2, 3, 4, 0xe8, 0, 0, 0, 0, 0x48, 0x89, 0xc7, 0x48, 0x89, 0xee, 0xe8, 0, 0,
                      0, 0, 0xe9});
    c.rel32(kMkvFirst + 10, kMkvPool, kMkvFirst + 14);
    c.rel32(kMkvFirst + 21, kMkvRelease, kMkvFirst + 25);
    c.rel32(kMkvFirst + 26, kMkvParse, kMkvFirst + 30);
    c.put(kMkvParse, {0x48, 0x8b, 0x54, 0x24, 0x60, 0x48, 0x8b, 0x4c, 0x24, 0x78, 0x84, 0xdb, 0x4c, 0x8b, 0x34, 0x24, 0x74, 0x0c,
                      0x4c, 0x8d, 0x44, 0x24, 0x30, 0xe8, 0, 0, 0, 0, 0xeb, 0x0a, 0x4c, 0x8d, 0x44, 0x24, 0x30, 0xe8});
    c.rel32(kMkvParse + 24, kMkvMp3, kMkvParse + 28);
    c.rel32(kMkvParse + 36, kMkvAc3Parser, kMkvParse + 40);
    c.put(kMkvAc3Parser, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x68, 0x4d, 0x89, 0xc6});

    c.put(kMkvInfo, {0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x48, 0xb8, 3, 0, 0, 0, 0x85,
                     0xf6, 0x0f, 0x88, 1, 2, 3, 4, 0x48, 0x89, 0xd3, 0x49, 0x89, 0xfe, 0x41, 0x89, 0xf4});
    c.put(kMkvLookup, {0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x28, 0x48, 0x83, 0xbf, 0x98,
                       0, 0, 0, 0, 0x0f, 0x84, 1, 2, 3, 4, 0x48, 0x89, 0xfb, 0x48, 0x89, 0x54, 0x24, 0x10});
    c.put(kMkvDescription, {0x8b, 0x47, 0x3c, 0xf2, 0x48, 0x0f, 0x2a, 0xc0, 0xf2, 0x0f, 0x11, 0x06, 0x8b, 0x47, 0x30, 0xff, 0xc8,
                            0x83, 0xf8, 0x06, 0x77});
    c.put(kMkvExtension, {0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x28, 0x48, 0x89, 0xf3,
                          0x48, 0x8b, 0x4f, 0x28});
    c.put(kMkvRead, {0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x50, 0x49, 0x89, 0xce, 0x48, 0x89, 0xd3, 0x49,
                     0x89, 0xff, 0x8b, 0x2a, 0x48, 0x8b, 0x7f, 0x08, 0x48, 0x8b, 0x07, 0xff, 0x50, 0x20});
    c.put(kMkvPreroll, {0x41, 0x8b, 0x44, 0x24, 0x30, 0x3d, 0x33, 0x2d, 0x63, 0x61, 0x74, 0x0b, 0x3d, 0x33, 0x70, 0x6d, 0x2e, 0x0f,
                        0x85});
    c.rel32(kMkvPreroll + 19, kMkvNoPreroll, kMkvPreroll + 23);
    c.put(kMkvLoop, {0x48, 0x39, 0x2c, 0x24, 0x0f, 0x83, 1, 2, 3, 4, 0x49, 0x8d, 0x84, 0x24, 0x98, 0, 0, 0});
    c.put(kMkvLoop + 0x400, {0x48, 0x39, 0x2c, 0x24, 0x0f, 0x82, 1, 2, 3, 4});
    return c;
}

void testMkvSites()
{
    MkvSites s;
    std::string error;
    expect(findMkvSites(mkvCode().image(), &s, &error), ("MKV: alle Stellen gefunden " + error).c_str());
    expect(s.idAt == kMkvId && s.idNext == kMkvId + 28 && s.idAc3 == kMkvAc3, "MKV: Auswahl der Tonspuren");
    expect(s.releaseAt == kMkvFirst + 9 && s.pool == kMkvPool && s.release == kMkvRelease, "MKV: Freigabe des ersten Pakets");
    expect(s.parseMp3 == kMkvMp3 && s.parse == kMkvAc3Parser && s.parsed == kMkvParse + 40, "MKV: Auswertung des ersten Pakets");
    expect(s.trackInfo == kMkvInfo && s.lookup == kMkvLookup && s.read == kMkvRead, "MKV: Funktionen");
    expect(s.description == kMkvDescription && s.extension == kMkvExtension, "MKV: Beschreibung und Zusatzdaten");
    expect(s.prerollYes == kMkvPreroll + 23 && s.prerollNo == kMkvNoPreroll, "MKV: Beginn vor dem Paket");
    expect(s.startCompare == kMkvLoop + 4 && s.loopCompare == kMkvLoop + 0x404, "MKV: Vergleiche der Schleife");

    Code elsewhere = mkvCode();
    elsewhere.rel32(kMkvFirst + 26, kMkvParse + 5, kMkvFirst + 30);
    expect(!findMkvSites(elsewhere.image(), &s, &error), "MKV: Freigabe führt nicht zur Auswertung");

    Code parser = mkvCode();
    parser.put(kMkvAc3Parser, {0x55});
    expect(!findMkvSites(parser.image(), &s, &error), "MKV: anderer Anfang der Auswertung abgelehnt");

    Code twice = mkvCode();
    twice.put(0x403000, {0x41, 0x8b, 0x44, 0x24, 0x30, 0x3d, 0x33, 0x2d, 0x63, 0x61, 0x74, 0x0b, 0x3d, 0x33, 0x70, 0x6d, 0x2e,
                         0x0f, 0x85, 0, 0, 0, 0});
    expect(!findMkvSites(twice.image(), &s, &error), "MKV: doppelte Stelle abgelehnt");
}

// Importe und Symbole aus der eigenen Programmdatei; abgeschnitten liefert sie nichts.
void testElfFile()
{
    const ElfFile self("/proc/self/exe");
    expect(self.imports("mmap", "GLIBC_2.2.5"), "Import mit Version gefunden");
    expect(!self.imports("mmap", "GLIBC_9.9"), "andere Version abgelehnt");
    expect(!self.imports("gibt_es_nicht", "GLIBC_2.2.5"), "fremder Name abgelehnt");
    expect(self.symbol("main") != 0 && self.symbol("gibt_es_nicht") == 0, "Symbol nach Namen");

    const std::string cut = "build/sites-test-cut";
    std::filesystem::copy_file("/proc/self/exe", cut, std::filesystem::copy_options::overwrite_existing);
    std::filesystem::resize_file(cut, std::filesystem::file_size(cut) - 1);
    const ElfFile broken(cut.c_str());
    expect(broken.ok() && !broken.imports("mmap", "GLIBC_2.2.5") && broken.symbol("main") == 0
               && broken.importSlot("mmap") == 0,
           "abgeschnittene Datei liefert nichts");
    std::filesystem::remove(cut);
}

int main()
{
    testAc3Sites();
    testMkvSites();
    testVramSites();
    testNrawSites();
    testScannerSymbols();
    testElfFile();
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
