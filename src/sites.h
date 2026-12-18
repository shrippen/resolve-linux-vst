// Stellen in Resolve, die der Lader im Speicher anpasst, gesucht über Byte-Muster statt über
// feste Adressen: Nach einem Update von Resolve liegen sie woanders, der Code drumherum bleibt
// meist gleich. Dieselbe Suche läuft beim Start in Resolve (aac_mov.cpp) und offline im Werkzeug
// resolve-check (tools/resolve-check.cpp, `resolve-linux-vst check`), das ohne Resolve zu starten
// meldet, ob alle Stellen noch passen.
#pragma once

#include <dlfcn.h>

#include <cstddef>
#include <cstdint>
#include <string>

// Ausführbarer Teil eines Programms: Bytes ab Adresse addr (Laufzeitadresse, ohne PIE).
struct CodeImage {
    const uint8_t *data = nullptr;
    uintptr_t addr = 0;
    size_t size = 0;
};

// Code von Resolve im eigenen Prozess (Executable ohne PIE).
bool runningImage(CodeImage *image);

// Code einer geladenen Bibliothek (PIE/.so), deren Pfad auf `suffix` endet (z. B. "/REDR3D-x64.so"):
// Laufzeitadresse = Ladebasis + p_vaddr des ausführbaren Segments. false, wenn nicht geladen.
bool loadedImage(const char *suffix, CodeImage *image);

// Eine ELF-Datei, gelesen über mmap.
class ElfFile {
public:
    explicit ElfFile(const char *path);
    ~ElfFile();
    ElfFile(const ElfFile &) = delete;
    ElfFile &operator=(const ElfFile &) = delete;

    bool ok() const { return base_ != nullptr; }
    bool isExecutable() const; // ET_EXEC: Adressen der Symbole sind Laufzeitadressen
    // Wert eines definierten Symbols (Funktion oder Variable); `dynamic`: .dynsym statt .symtab.
    uintptr_t symbol(const char *name, bool dynamic = false) const;
    // Importiert die Datei `name` in der Version `version` (z. B. LIBAVFORMAT_60)?
    bool imports(const char *name, const char *version) const;
    // Adresse des GOT-Eintrags, über den die PLT `name` ruft; 0, wenn es keinen gibt.
    uintptr_t importSlot(const char *name) const;
    // Steht `text` irgendwo in der Datei? Für Versionsangaben, die eine Bibliothek über sich macht.
    bool contains(const char *text) const;
    bool code(CodeImage *image) const; // erstes ausführbares PT_LOAD

private:
    const uint8_t *base_ = nullptr;
    size_t size_ = 0;
};

// AAC in MP4/MOV (aac_mov.cpp): Weiche des QuickTime-Lesers, Öffnen des FFmpeg-Decoders und
// die Tabelle FourCC → AVCodecID.
struct AacSites {
    uintptr_t switchAt = 0;      // 14 Byte: cmp r12d, 'alac'; setne cl; or cl, al; jne verwerfen
    uintptr_t switchAlac = 0;    // Zweig für alac (direkt dahinter)
    uintptr_t switchFfmpeg = 0;  // Zweig für .mp3 und flac, nach dem Holen der Quelle (rbx)
    uintptr_t switchDiscard = 0; // Spur verwerfen
    uintptr_t codecAt = 0;       // 24 Byte: mov ecx, [r13+0x20]; ALAC? FLAC? sonst weiter
    uintptr_t codecExtradata = 0; // Zusatzdaten der Spur als extradata (ALAC, FLAC)
    uintptr_t codecOther = 0;    // ohne Zusatzdaten weiter
    uintptr_t codecMap = 0;      // std::map<uint32_t, int> (libc++), in .bss
};

// Sucht alle Stellen; bei Fehlschlag steht in `error`, welches Muster nicht passte.
bool findAacSites(const CodeImage &code, AacSites *sites, std::string *error);

// AC-3 und E-AC-3 in MP4/MOV (aac_mov.cpp): wo der QuickTime-Leser den FourCC der Spur einträgt.
struct Ac3Sites {
    uintptr_t ac3At = 0; // kAc3EntryLen Byte: mov [rbx+0x218], FourCC; mov edx, FourCC; jmp weiter
    uintptr_t eac3At = 0;
    uintptr_t next = 0; // gemeinsames Ziel beider Sprünge
};
constexpr size_t kAc3EntryLen = 17;

bool findAc3Sites(const CodeImage &code, Ac3Sites *sites, std::string *error);

// Ton in MKV/WebM (sound_mkv.cpp): Auswahl der Tonspuren, Funktionen des MKV-Lesers und zwei
// Vergleiche in der FFmpeg-Decoderklasse.
struct MkvSites {
    uintptr_t idAt = 0;        // kMkvIdLen Byte: CodecID der Spur (r12) laden, Länge nach rdx
    uintptr_t idNext = 0;      // dahinter: nach der Länge verzweigen
    uintptr_t idAc3 = 0;       // Zweig für AC-3
    uintptr_t releaseAt = 0;   // kMkvReleaseLen Byte: erstes Paket freigeben, dann auswerten
    uintptr_t pool = 0;        // () → Verwaltung der Puffer
    uintptr_t release = 0;     // (Verwaltung, Puffer)
    uintptr_t parseMp3 = 0;    // wie parse, für MP3
    uintptr_t parsed = 0;      // hinter der Auswertung
    uintptr_t parse = 0;       // (?, ?, Paket, Länge, Angaben): AC-3-Kopf → Kanäle, Rate, Samples je Paket
    uintptr_t trackInfo = 0;   // (Leser, Spurnummer, Ausgabe)
    uintptr_t lookup = 0;      // (Quelle, Paketnummer, …): Paket in der Datei suchen
    uintptr_t description = 0; // (Quelle, Ausgabe): Rate, FourCC, …
    uintptr_t extension = 0;   // (Quelle, std::vector<uint8_t>*): Zusatzdaten der Spur
    uintptr_t read = 0;         // (Decoder, Sample, Zahl*, Ausgabe): Samples lesen
    uintptr_t prerollAt = 0;    // kMkvPrerollLen Byte: FourCC ac-3 oder .mp3? (r12 = Decoder)
    uintptr_t prerollYes = 0;   // dahinter: Decoder leeren, vier Pakete früher beginnen
    uintptr_t prerollNo = 0;    // gleich mit dem gesuchten Paket beginnen
    uintptr_t startCompare = 0; // jae rel32: Paketanfang ohne Vorzeichen verglichen
    uintptr_t loopCompare = 0;  // jb rel32, am Ende der Schleife
};
constexpr size_t kMkvIdLen = 28;
constexpr size_t kMkvReleaseLen = 21;
constexpr size_t kMkvPrerollLen = 23;
constexpr size_t kMkvPrologLen = 14;            // parse, trackInfo, lookup, extension, read
constexpr size_t kMkvDescriptionPrologLen = 15; // ganze Befehle, ohne RIP-Bezug

bool findMkvSites(const CodeImage &code, MkvSites *sites, std::string *error);

// N-RAW (nraw.cpp): die Dekodierfunktion von fastticolib in REDR3D-x64.so.
struct NrawSites {
    uintptr_t decode = 0; // Anfang; die ersten kNrawPrologLen Byte sind frei von RIP-Bezug
};

constexpr size_t kNrawPrologLen = 17; // sub rsp,0x60; pxor xmm0,xmm0; mov rax,fs:0x28

// Sucht die Stelle; bei Fehlschlag steht in `error`, welches Muster nicht passte.
bool findNrawSites(const CodeImage &code, NrawSites *sites, std::string *error);

// Fundstellen einer Konstante (4 Byte, Little Endian) im Code, als Hilfe zum Wiederfinden von
// Hand (objdump -d --start-address=…). Höchstens `max` Adressen, Rückgabe die Anzahl.
size_t findConstant(const CodeImage &code, uint32_t value, uintptr_t *out, size_t max);

// GPU-Speicher (vram_reserve.cpp): die Aufrufe dieser Funktionen in Resolves eigener
// Speicherklasse. Nur sie gibt bei "Speicher voll" Vorrat frei und fragt immer erneut; der
// RED-Decoder zum Beispiel gibt den Fehler gleich weiter.
constexpr const char *kVramFunctions[] = {"cudaMalloc", "cudaMallocArray", "cudaMalloc3DArray"};
constexpr size_t kVramCalls = sizeof kVramFunctions / sizeof *kVramFunctions;

struct VramSites {
    uintptr_t after[kVramCalls] = {}; // Rücksprungadresse des Aufrufs, Reihenfolge wie kVramFunctions
};

// Sucht zu jeder Funktion den Aufruf, dem die Fehlerprüfung dieser Klasse folgt. `slots`: ihre
// Einträge in der GOT (ElfFile::importSlot). Bei Fehlschlag steht in `error`, welche fehlt.
bool findVramSites(const CodeImage &code, const uintptr_t (&slots)[kVramCalls], VramSites *sites, std::string *error);
bool findVramSites(const ElfFile &elf, VramSites *sites, std::string *error);

// Funktionen in Resolves Importtabelle, die die Bibliothek austauscht (replaceImport). Jeder Teil
// nimmt seine Namen von hier, resolve-check prueft dieselben.
constexpr const char *kImpDlopen = "dlopen";
constexpr const char *kImpStat = "__xstat";
constexpr const char *kImpReaddir = "readdir";
constexpr const char *kImpOpendir = "opendir";
constexpr const char *kImpDlsym = "dlsym";
// Die Importe des AAC-Exports, in der Reihenfolge, in der aac_export.cpp sie austauscht.
constexpr const char *kAacImports[] = {kImpDlopen, kImpStat, kImpReaddir, kImpOpendir};

// CUDA-Bibliothek, aus der Resolve seinen GPU-Speicher holt, zugleich die Version der Symbole
// (vram_reserve.cpp, src/vram.map, resolve-check).
constexpr const char *kCudaRuntime = "libcudart.so.12";

// Qts Filter beim Ziehen: das xcb-Plugin ruft ihn über die PLT (drag.cpp, resolve-check).
constexpr const char *kSymDragFilter = "_ZN10QBasicDrag11eventFilterEP7QObjectP6QEvent";
// Die einzige Qt-Version, deren QBasicDrag geprüft ist, und wie libQt5Core sie nennt.
#define RESOLVE_QT_VERSION "5.15.2"
constexpr const char *kQtVersion = RESOLVE_QT_VERSION;
constexpr const char *kQtVersionText = "This is the QtCore library version Qt " RESOLVE_QT_VERSION " ";

// Funktionen aus Resolves Qt, die die Bibliothek beim Namen ruft (findQt).
constexpr const char *kQtVersionFn = "qVersion";
constexpr const char *kQtPrimaryScreen = "_ZN15QGuiApplication13primaryScreenEv";
constexpr const char *kQtScreenAt = "_ZN15QGuiApplication8screenAtERK6QPoint";
constexpr const char *kQtScreenRatio = "_ZNK7QScreen16devicePixelRatioEv";
constexpr const char *kQtWindowRatio = "_ZNK7QWindow16devicePixelRatioEv";
constexpr const char *kQtScreenScale = "_ZN15QHighDpiScaling14scaleAndOriginEPK7QScreenP6QPoint";
constexpr const char *kQtWindowScale = "_ZN15QHighDpiScaling14scaleAndOriginEPK7QWindowP6QPoint";
constexpr const char *kQtFindWidget = "_ZN7QWidget4findEy";
constexpr const char *kQtWidgetHandle = "_ZNK7QWidget12windowHandleEv";
constexpr const char *kQtTopLevel = "_ZNK7QWidget6windowEv";

// Dieselben je Bibliothek, für resolve-check.
constexpr const char *kQtCoreSymbols[] = {kQtVersionFn};
constexpr const char *kQtGuiSymbols[] = {kQtPrimaryScreen, kQtScreenAt, kQtScreenRatio, kQtWindowRatio, kQtScreenScale, kQtWindowScale};
constexpr const char *kQtWidgetsSymbols[] = {kQtFindWidget, kQtWidgetHandle, kQtTopLevel};

// Sucht eine davon im laufenden Prozess; false, wenn das Programm sie nicht geladen hat.
template<typename T>
bool findQt(T &f, const char *name)
{
    f = reinterpret_cast<T>(dlsym(RTLD_DEFAULT, name));
    return f != nullptr;
}

// Symbole im VstScanner (.symtab des Executables), die die Bibliothek umleitet oder braucht.
// Eine Liste für Lader, Scanner-Teil und resolve-check: Benennt Blackmagic eine um, ändert
// sich nur diese Stelle.
constexpr const char *kSymLoad = "_ZN15VSTPluginLoader4LoadEPKwPFlP7AEffectiilPvfERb";
constexpr const char *kSymClose = "_ZN15VSTPluginLoader5CloseEv";
constexpr const char *kSymMaskIn = "_ZNK15AudioPluginHost23GetPluginCategoryMaskInEi";
constexpr const char *kSymMaskOut = "_ZNK15AudioPluginHost24GetPluginCategoryMaskOutEi";
constexpr const char *kSymMaskTable = "_ZN15AudioPluginHost19_pluginCategoryMaskE"; // Tabelle zu MaskIn
constexpr const char *kSymMapTable = "_ZN15AudioPluginHost18_pluginCategoryMapE";   // Tabelle zu MaskOut

constexpr const char *kScannerSymbols[] = {kSymLoad, kSymClose, kSymMaskIn, kSymMaskOut, kSymMaskTable, kSymMapTable};
