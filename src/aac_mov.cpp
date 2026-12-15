// AAC in MP4/MOV: Anpassungen an Resolves QuickTime-Leser im Speicher.
//
// Für MP4/MOV fragt Resolve FFmpeg gar nicht erst nach AAC: Sein QuickTime-Leser (der
// aus mp4a den FourCC 'aac ' macht) schickt nur bestimmte FourCCs an die FFmpeg-Decoderklasse
// und schlägt dort den Codec in einer Tabelle nach (alac, flac, .mp3, ac-3). Darum passt der
// Lader in Resolve drei Stellen im Speicher an (patchResolve, beim Start von main,
// nachdem Resolve die Tabelle angelegt hat): 'aac ' und mp4a → AAC in die Tabelle, beide in
// der Weiche auf den Weg von .mp3 und flac, und beim Öffnen die AudioSpecificConfig aus der
// Spurbeschreibung als extradata (sonst kennt der Decoder die Kanäle nicht). Die Stellen findet
// er über Byte-Muster (sites.cpp); fehlt eine (andere Version), ändert er nichts und schreibt
// das ins Log.

#include <dlfcn.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>

#include "aac.h"
#include "aac_config.h"
#include "ffmpeg60.h"
#include "log.h"
#include "patch.h"
#include "process.h"
#include "sites.h"

#define EXPORT extern "C" __attribute__((visibility("default"), used))

// Anpassungen in Resolve (Executable ohne PIE). Die Stellen sucht sites.cpp über Byte-Muster
// (Adressen hier aus 21.1.1); `resolve-linux-vst check` prüft sie ohne Resolve zu starten.
//
// Weiche (Spur eines QuickTime-Clips → Decoder): Vergleiche auf den FourCC in r12d; was
// keinen eigenen Zweig hat ('aac ', mp4a), landet im allgemeinen Zweig, der die Quelle holt
// (rbx, rax = rbx == 0) und nur alac nimmt (0x5deaedd), sonst verwirft (0x5deaf36). Ersatz
// ab 0x5deaecf: dasselbe, dazu 'aac ' und mp4a → 0x5deaf15, der Zweig von .mp3 und flac
// (FFmpeg-Decoderklasse) nach dem Holen der Quelle.
//
// Decoderklasse: Nach avcodec_alloc_context3 holt sie für ALAC und FLAC die Zusatzdaten der
// Spur (virtuelle Funktion 0x50 der Quelle, std::vector<uint8_t>) als extradata, für andere
// Codecs nicht. Ersatz ab 0x5ddfdeb: dieselben Vergleiche, für AAC vorher
// resolveVstAacPrepare (rbx = Decoder, rax = AVCodecContext; rax bleibt erhalten).
//
// Resolve erwartet zu jedem Paket einen Frame (wie von den Decodern des Systems unter Windows
// und macOS) und wertet EAGAIN als Fehler. FFmpeg verwirft aber Vorlauf-Frames (skip_samples,
// etwa 1024 Samples bei Dateien von libfaac). Mit AV_CODEC_FLAG2_SKIP_MANUAL gibt es jeden
// Frame aus und meldet den Vorlauf nur als Zusatzdaten.
//
// Tabelle FourCC → AVCodecID: std::map<uint32_t, int> (libc++, 0x297ed7f0), angelegt beim
// Start von Resolve.

extern "C" {
__attribute__((visibility("hidden"))) uintptr_t resolveVstSwitchTargets[3];
__attribute__((visibility("hidden"))) uintptr_t resolveVstCodecTargets[2];
__attribute__((visibility("hidden"))) void resolveVstAacPrepare(void *decoder, void *context);
void resolveVstSwitch();
void resolveVstCodec();
}

// Die Zahlen im Assembler unten sind die aus ffmpeg60.h.
static_assert(kCodecAlac == 0x15010 && kCodecFlac == 0x1500c && kCodecAac == 0x15002);

asm(R"(
    .intel_syntax noprefix
    .text
    .p2align 4
    .type resolveVstSwitch, @function
resolveVstSwitch:
    test rbx, rbx                           # keine Quelle
    jz 1f
    cmp r12d, 0x616c6163                    # 'alac'
    jne 2f
    jmp qword ptr [rip + resolveVstSwitchTargets]
2:  cmp r12d, 0x61616320                    # 'aac ': wie '.mp3' und 'flac'
    je 3f
    cmp r12d, 0x6d703461                    # 'mp4a'
    jne 1f
3:  jmp qword ptr [rip + resolveVstSwitchTargets + 8]
1:  jmp qword ptr [rip + resolveVstSwitchTargets + 16]
    .size resolveVstSwitch, . - resolveVstSwitch

    .p2align 4
    .type resolveVstCodec, @function
resolveVstCodec:
    mov ecx, dword ptr [r13 + 0x20]         # AVCodecID aus der Tabelle
    cmp ecx, 0x15010                        # ALAC
    je 2f
    cmp ecx, 0x1500c                        # FLAC
    je 2f
    cmp ecx, 0x15002                        # AAC
    jne 1f
    push rax
    sub rsp, 8
    mov rdi, rbx
    mov rsi, rax
    call resolveVstAacPrepare
    add rsp, 8
    pop rax
1:  jmp qword ptr [rip + resolveVstCodecTargets]
2:  jmp qword ptr [rip + resolveVstCodecTargets + 8]
    .size resolveVstCodec, . - resolveVstCodec
    .att_syntax prefix
)");

namespace {

constexpr uint32_t kFourccAac = 0x61616320; // 'aac '
constexpr uint32_t kFourccMp4a = 0x6d703461;

struct ByteVector { // libc++ std::vector<uint8_t>
    uint8_t *begin, *end, *capacity;
};

std::string hex(const uint8_t *p, size_t n)
{
    std::string s;
    char b[4];
    for (size_t i = 0; i < n && i < 48; ++i) {
        snprintf(b, sizeof b, "%02x", p[i]);
        s += b;
    }
    return n > 48 ? s + "…" : s;
}

void patchResolve()
{
    CodeImage code;
    AacSites sites;
    std::string error;
    if (!runningImage(&code) || !findAacSites(code, &sites, &error)) {
        logMessage("AAC: Stelle in Resolve nicht gefunden (%s), MP4/MOV-Ton bleibt aus; resolve-linux-vst check",
                   error.c_str());
        return;
    }

    auto *map = reinterpret_cast<MapHeader *>(sites.codecMap);
    uint32_t keys[8];
    int values[8];
    const int n = mapCollect(map, keys, values, 8);
    const uint32_t wantKeys[] = {0x2e6d7033, 0x61632d33, 0x616c6163, 0x666c6163}; // .mp3 ac-3 alac flac
    const int wantValues[] = {kCodecMp3, kCodecAc3, kCodecAlac, kCodecFlac};
    if (n != 4 || map->size != 4 || !map->begin || memcmp(keys, wantKeys, sizeof wantKeys) != 0
        || memcmp(values, wantValues, sizeof wantValues) != 0 || map->begin->key != wantKeys[0]) {
        logMessage("AAC: Codec-Tabelle in Resolve unerwartet (%d Einträge), MP4/MOV-Ton bleibt aus", n);
        return;
    }

    resolveVstSwitchTargets[0] = sites.switchAlac;
    resolveVstSwitchTargets[1] = sites.switchFfmpeg;
    resolveVstSwitchTargets[2] = sites.switchDiscard;
    resolveVstCodecTargets[0] = sites.codecOther;
    resolveVstCodecTargets[1] = sites.codecExtradata;
    mapInsert(map, kFourccAac, kCodecAac);
    mapInsert(map, kFourccMp4a, kCodecAac);
    bool ok = patchJumpIndirect(sites.codecAt, 24, reinterpret_cast<void *>(&resolveVstCodec))
              && patchJumpIndirect(sites.switchAt, kJumpIndirectLen, reinterpret_cast<void *>(&resolveVstSwitch));
    using UL = unsigned long;
    if (ok)
        logMessage("AAC: Resolve angepasst (aac/mp4a → FFmpeg; Weiche %#lx, Decoder %#lx, Tabelle %#lx)",
                   UL(sites.switchAt), UL(sites.codecAt), UL(sites.codecMap));
    else
        logMessage("AAC: Anpassen fehlgeschlagen");
}

using MainFunction = int (*)(int, char **, char **);
MainFunction gMain = nullptr;

int wrappedMain(int argc, char **argv, char **env)
{
    patchResolve();
    return gMain(argc, argv, env);
}

} // namespace

// Vor avcodec_open2 (aus resolveVstCodec, nur für AAC): Spurbeschreibung → extradata,
// Vorlauf nicht verwerfen.
void resolveVstAacPrepare(void *decoder, void *context)
{
    auto *ctx = static_cast<uint8_t *>(context);
    *reinterpret_cast<int *>(ctx + kContextFlags2) |= kFlag2SkipManual;
    void *&extradata = *reinterpret_cast<void **>(ctx + kContextExtradata);
    int &extradataSize = *reinterpret_cast<int *>(ctx + kContextExtradataSize);
    if (extradata)
        return;

    void *source = *reinterpret_cast<void **>(static_cast<uint8_t *>(decoder) + 8);
    using Extension = bool (*)(void *, ByteVector *);
    Extension extension = (*reinterpret_cast<Extension **>(source))[0x50 / sizeof(void *)];
    ByteVector data{};
    const bool have = extension(source, &data);
    const size_t n = data.end - data.begin;

    const uint8_t *asc = nullptr;
    size_t ascLen = 0;
    int objectType = -1;
    static std::once_flag logged;
    if (have && audioSpecificConfig(data.begin, n, &asc, &ascLen, &objectType)) {
        using Alloc = void *(*)(size_t);
        static auto avMallocz = reinterpret_cast<Alloc>(dlsym(RTLD_DEFAULT, "av_mallocz"));
        if (avMallocz)
            if (void *p = avMallocz(ascLen + kInputPadding)) {
                memcpy(p, asc, ascLen);
                extradata = p;
                extradataSize = int(ascLen);
            }
        std::call_once(logged, [&] {
            logMessage("AAC: AudioSpecificConfig %s (Spurdaten %s, Objekttyp %#x)", hex(asc, ascLen).c_str(),
                       hex(data.begin, n).c_str(), objectType);
        });
    } else {
        logMessage("AAC: keine AudioSpecificConfig in der Spur (%s, %zu Bytes: %s)", have ? "da" : "fehlt", n,
                   hex(data.begin, n).c_str());
    }
    free(data.begin);
}

// Startet main über wrappedMain, damit patchResolve nach Resolves statischen Konstruktoren
// läuft (die Tabelle entsteht erst dort). Nur im Prozess resolve; ohne AAC-Bibliothek nicht.
EXPORT int __libc_start_main(MainFunction main, int argc, char **argv, void (*init)(), void (*fini)(),
                             void (*rtldFini)(), void *stackEnd)
{
    using F = int (*)(MainFunction, int, char **, void (*)(), void (*)(), void (*)(), void *);
    auto real = reinterpret_cast<F>(dlvsym(RTLD_NEXT, "__libc_start_main", "GLIBC_2.2.5"));
    if (!real)
        real = reinterpret_cast<F>(dlsym(RTLD_NEXT, "__libc_start_main"));
    if (isResolveMain() && aacLibrary()) {
        gMain = main;
        main = wrappedMain;
    }
    return real(main, argc, argv, init, fini, rtldFini, stackEnd);
}
