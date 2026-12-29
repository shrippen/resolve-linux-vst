// resolve-check: prüft, ob die Stellen, an denen sich libresolve-linux-vst.so in Resolve einhängt, in
// der installierten Version noch da sind, ohne Resolve zu starten. Für die Zeit nach einem
// Update von Resolve (`resolve-linux-vst check`).
//
//   build/resolve-check [Resolve-Ordner]    (Standard /opt/resolve)
//
// Geprüft wird alles, was nicht über Standard-Symbole läuft: die Symbole des VST-Laders in
// libFairlightPage.so und im VstScanner, die Qt-Funktionen, die die Bibliothek beim Namen ruft,
// und die AAC-Stellen im Executable resolve (dieselbe Mustersuche wie beim Start, src/sites.cpp). Was sich erst zur Laufzeit zeigt (Inhalt der
// Codec-Tabelle), steht beim Start im Log. Exit-Code 1, wenn etwas fehlt.
#include "../src/ffmpeg60.h"
#include "../src/sites.h"

#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <string>
#include <unistd.h>

namespace {

constexpr const char *kGlibcBase = "GLIBC_2.2.5"; // erste glibc für x86_64

int failures = 0;

void report(bool ok, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void report(bool ok, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    printf("  %s  ", ok ? "ok     " : "MISSING");
    vprintf(fmt, ap);
    putchar('\n');
    va_end(ap);
    failures += !ok;
}

void checkSymbols(const std::string &path, bool dynamic, const char *const *names, size_t count)
{
    printf("%s\n", path.c_str());
    ElfFile elf(path.c_str());
    if (!elf.ok()) {
        report(false, "not readable");
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        uintptr_t addr = elf.symbol(names[i], dynamic);
        report(addr != 0, "%s %#lx", names[i], static_cast<unsigned long>(addr));
    }
}

// Wo die Konstanten der Stellen im Code vorkommen, zum Weitersuchen mit objdump.
void hint(const CodeImage &code, const char *what, uint32_t value)
{
    uintptr_t hits[12];
    size_t n = findConstant(code, value, hits, 12);
    printf("        %s (%#x) in code: %zu×", what, value, n);
    for (size_t i = 0; i < n && i < 12; ++i)
        printf(" %#lx", static_cast<unsigned long>(hits[i]));
    printf("%s\n", n > 12 ? " …" : "");
}

// Resolves Aufrufe für GPU-Speicher, denen vram_reserve.cpp absagen darf.
void checkVram(const ElfFile &elf)
{
    VramSites s;
    std::string error;
    if (!findVramSites(elf, &s, &error)) {
        report(false, "room on the graphics card: call not found: %s", error.c_str());
        return;
    }
    for (size_t k = 0; k < kVramCalls; ++k) {
        report(true, "%s in the memory pool %#lx (room on the graphics card)", kVramFunctions[k],
               static_cast<unsigned long>(s.after[k]));
    }
}

// Ton in MKV/WebM (sound_mkv.cpp) und AC-3 in MP4/MOV (aac_mov.cpp).
void checkSound(const CodeImage &code)
{
    using UL = unsigned long;
    std::string error;
    Ac3Sites ac3;
    if (findAc3Sites(code, &ac3, &error)) {
        report(true, "AC-3 and E-AC-3 in MP4/MOV %#lx, %#lx", UL(ac3.ac3At), UL(ac3.eac3At));
    } else {
        report(false, "AC-3 in MP4/MOV: %s", error.c_str());
    }
    MkvSites mkv;
    if (findMkvSites(code, &mkv, &error)) {
        report(true, "sound in MKV/WebM: track selection %#lx, first packet %#lx, decode loop %#lx", UL(mkv.idAt),
               UL(mkv.releaseAt), UL(mkv.startCompare));
    } else {
        report(false, "sound in MKV/WebM: %s", error.c_str());
    }
}

void checkResolve(const std::string &path)
{
    printf("%s\n", path.c_str());
    ElfFile elf(path.c_str());
    CodeImage code;
    if (!elf.ok() || !elf.isExecutable() || !elf.code(&code)) {
        report(false, "not a non-PIE executable");
        return;
    }
    checkVram(elf);
    checkSound(code);

    timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    AacSites s;
    std::string error;
    const bool ok = findAacSites(code, &s, &error);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    const double ms = (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
    if (!ok) {
        report(false, "AAC: %s", error.c_str());
        printf("        anchors to search by hand (objdump -d -M intel --start-address=… %s):\n", path.c_str());
        hint(code, "'alac'", 0x616c6163);
        hint(code, "'flac'", 0x666c6163);
        hint(code, "AV_CODEC_ID_ALAC", kCodecAlac);
        hint(code, "AV_CODEC_ID_FLAC", kCodecFlac);
        return;
    }
    using UL = unsigned long;
    report(true, "AAC track switch %#lx (alac %#lx, FFmpeg %#lx, discard %#lx)", UL(s.switchAt), UL(s.switchAlac),
           UL(s.switchFfmpeg), UL(s.switchDiscard));
    report(true, "AAC decoder open %#lx (extradata %#lx, other %#lx)", UL(s.codecAt), UL(s.codecExtradata),
           UL(s.codecOther));
    report(true, "AAC codec table %#lx (contents are checked at startup)", UL(s.codecMap));
    printf("        search: %.0f ms\n", ms);
}

// Die Dekodierfunktion von fastticolib in REDR3D-x64.so (nraw.cpp); fehlt die Datei, ist das
// kein Fehler.
void checkNraw(const std::string &path)
{
    printf("%s\n", path.c_str());
    ElfFile elf(path.c_str());
    if (!elf.ok()) {
        printf("        not installed, N-RAW decoding not checked\n");
        return;
    }
    CodeImage code;
    if (!elf.code(&code)) {
        report(false, "N-RAW: no code segment");
        return;
    }
    NrawSites s;
    std::string error;
    if (!findNrawSites(code, &s, &error)) {
        report(false, "N-RAW: %s", error.c_str());
        return;
    }
    report(true, "N-RAW decode function %#lx (offset in the library)", static_cast<unsigned long>(s.decode));
}

} // namespace

int main(int argc, char **argv)
{
    if (argc > 2) {
        fprintf(stderr, "usage: %s [resolve-dir]\n", argv[0]);
        return 2;
    }
    const std::string dir = argc == 2 ? argv[1] : "/opt/resolve";

    // resolve ruft Load/Close über die PLT von libFairlightPage.so (Preload gewinnt).
    const char *loader[] = {kSymLoad, kSymClose};
    checkSymbols(dir + "/libs/libFairlightPage.so", true, loader, 2);

    // VstScanner: direkte Aufrufe, umgeleitet über die Symboltabelle (Load/Close in
    // resolve_linux_vst.cpp, Kategorien in scanner.cpp).
    checkSymbols(dir + "/bin/VstScanner", false, kScannerSymbols, sizeof kScannerSymbols / sizeof *kScannerSymbols);

    // Der AAC-Decoder (make aac) ist FFmpeg 6.0 und muss zu Resolves libavcodec passen.
    printf("%s/libs\n", dir.c_str());
    report(access((dir + "/libs/libavcodec.so.60").c_str(), F_OK) == 0, "libavcodec.so.60 (FFmpeg 6.x)");

    // Ersetzte FFmpeg-Funktionen (aac.cpp, aac_render.cpp): Resolve bzw. seine libavformat rufen sie über die
    // PLT, die Strukturen im Lader sind die von FFmpeg 6.x (Version 60).
    struct Import {
        const char *file, *name, *version, *purpose;
    } const imports[] = {
        {"/bin/resolve", "avcodec_find_decoder", kAvcodecVersion, "AAC import"},
        {"/libs/libavformat.so.60", "avcodec_find_decoder", kAvcodecVersion, "AAC import"},
        {"/libs/libavformat.so.60", "av_parser_init", kAvcodecVersion, "AAC import"},
        {"/bin/resolve", "avformat_write_header", kAvformatVersion, "AAC render"},
    };
    for (const auto &i : imports) {
        ElfFile elf((dir + i.file).c_str());
        report(elf.imports(i.name, i.version), "%s%s imports %s@%s (%s)", dir.c_str(), i.file, i.name, i.version,
               i.purpose);
    }

    // Das eingebaute Export-Plugin (aac_export.cpp), der Platz fuer den Encoder (vram_encoder.cpp) und
    // der GPU-Speicher (vram_reserve.cpp): die Namen kommen aus sites.h.
    ElfFile resolve((dir + "/bin/resolve").c_str());
    for (const char *name : kAacImports) {
        report(resolve.imports(name, kGlibcBase), "%s/bin/resolve imports %s@%s (AAC encoder)", dir.c_str(), name,
               kGlibcBase);
    }
    for (const char *name : kVramFunctions) {
        report(resolve.imports(name, kCudaRuntime), "%s/bin/resolve imports %s@%s (room on the graphics card)",
               dir.c_str(), name, kCudaRuntime);
    }
    report(resolve.imports(kImpDlsym, kGlibcBase), "%s/bin/resolve imports %s@%s (room for the render encoder)",
           dir.c_str(), kImpDlsym, kGlibcBase);

    // Qts Filter beim Ziehen (drag.cpp): das xcb-Plugin ruft ihn über die PLT.
    const char *qpa = "/libs/libQt5XcbQpa.so.5";
    report(ElfFile((dir + qpa).c_str()).imports(kSymDragFilter, "Qt_5_PRIVATE_API"), "%s%s imports %s (drag between screens)",
           dir.c_str(), qpa, kSymDragFilter);
    const char *core = "/libs/libQt5Core.so.5";
    report(ElfFile((dir + core).c_str()).contains(kQtVersionText), "%s%s is Qt %s (drag between screens)", dir.c_str(), core,
           kQtVersion);

    // Qt-Funktionen beim Namen (scale.cpp, drag.cpp).
    checkSymbols(dir + core, true, kQtCoreSymbols, sizeof kQtCoreSymbols / sizeof *kQtCoreSymbols);
    checkSymbols(dir + "/libs/libQt5Gui.so.5", true, kQtGuiSymbols, sizeof kQtGuiSymbols / sizeof *kQtGuiSymbols);
    checkSymbols(dir + "/libs/libQt5Widgets.so.5", true, kQtWidgetsSymbols,
                 sizeof kQtWidgetsSymbols / sizeof *kQtWidgetsSymbols);

    // Panel-Dienst und Auswahlliste (ripple.cpp): Resolve ruft beide über die PLT.
    for (const char *name : {kSymRunPanel, kSymStopPanel}) {
        report(resolve.importSlot(name) != 0, "%s/bin/resolve imports %s (Tangent Ripple)", dir.c_str(), name);
    }
    report(resolve.imports(kSymInsertItem, "Qt_5"), "%s/bin/resolve imports %s (Tangent Ripple)", dir.c_str(), kSymInsertItem);

    checkResolve(dir + "/bin/resolve");
    checkNraw(dir + "/libs/REDR3D-x64.so");

    if (failures)
        printf("\n%d hook(s) missing; see the README, \"After a Resolve update\".\n", failures);
    return failures ? 1 : 0;
}
