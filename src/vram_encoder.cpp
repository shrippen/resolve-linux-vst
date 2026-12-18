// Resolve holt die Funktionen für den Encoder zur Laufzeit mit dlsym. Diese Datei gibt auf zwei
// Namen eigene Funktionen heraus; NVIDIAs Bibliotheken bleiben unverändert:
//
//   NvEncodeAPICreateInstance ──► Liste ──► nvEncOpenEncodeSessionEx, nvEncInitializeEncoder
//                                           vorher Platz machen: Nach einem Fehlschlag gibt Resolve auf
//                                           oder die Sitzung ist unbrauchbar
//   cuMemAllocPitch (Bildpuffer)   bei "Speicher voll" Platz machen, noch einmal rufen
#include "vram_encoder.h"

#include "patch.h"
#include "sites.h"
#include "vram_rule.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <dlfcn.h>

namespace {

// Aus nvEncodeAPI.h (NVENC 8 bis 13), ohne den Header zum Bauen zu brauchen.
constexpr int kNvencSuccess = 0;
struct FunctionList {
    uint32_t version, reserved;
    void *before[11];
    int (*initializeEncoder)(void *session, void *params);
    void *between[17];
    int (*openSession)(void *params, void **session);
};
static_assert(offsetof(FunctionList, initializeEncoder) == 0x60 && offsetof(FunctionList, openSession) == 0xf0);
struct InitializeParams {
    uint32_t version;
    uint8_t encodeId[16], presetId[16];
    uint32_t width, height;
};

// Aus cuda.h.
constexpr int kCudaOutOfMemory = 2;
using DevicePointer = unsigned long long;

void (*gNeed)(size_t);
void (*gDone)(size_t);
GiveMemory gGive;

// NVIDIAs Funktionen, gesetzt, bevor Resolve die eigenen bekommt.
std::atomic<int (*)(FunctionList *)> gCreate{nullptr};
std::atomic<int (*)(void *, void *)> gInitialize{nullptr};
std::atomic<int (*)(void *, void **)> gOpen{nullptr};
std::atomic<int (*)(DevicePointer *, size_t *, size_t, size_t, unsigned)> gAllocPitch{nullptr};

template <class Call>
auto withRoom(size_t bytes, Call call)
{
    gNeed(bytes);
    const auto result = call();
    gDone(bytes);
    return result;
}

int openSession(void *params, void **session)
{
    return withRoom(kSessionRoom, [&] { return gOpen.load()(params, session); });
}

int initializeEncoder(void *session, void *params)
{
    const auto call = [&] { return gInitialize.load()(session, params); };
    if (!params) {
        return call();
    }

    InitializeParams size;
    memcpy(&size, params, sizeof size);
    return withRoom(encoderRoom(size.width, size.height), call);
}

// Merkt sich NVIDIAs Funktion und setzt die eigene in die Liste.
template <class Function>
void replaceEntry(std::atomic<Function> &original, Function &entry, Function own)
{
    if (entry && entry != own) {
        original = entry;
        entry = own;
    }
}

int createInstance(FunctionList *list)
{
    const int result = gCreate.load()(list);
    if (result == kNvencSuccess) {
        replaceEntry(gOpen, list->openSession, &openSession);
        replaceEntry(gInitialize, list->initializeEncoder, &initializeEncoder);
    }
    return result;
}

int allocPitch(DevicePointer *out, size_t *pitch, size_t width, size_t height, unsigned elementSize)
{
    const auto call = [&] { return gAllocPitch.load()(out, pitch, width, height, elementSize); };
    int result = call();
    while (result == kCudaOutOfMemory && gGive(width * height) > 0) {
        result = call();
    }
    return result == kCudaOutOfMemory ? withRoom(bufferRoom(width * height), call) : result;
}

// Merkt sich NVIDIAs Funktion und gibt die eigene heraus.
template <class Function>
void *replaced(std::atomic<Function> &original, void *found, Function own)
{
    original = reinterpret_cast<Function>(found);
    return reinterpret_cast<void *>(own);
}

void *findSymbol(void *library, const char *name)
{
    void *const found = dlsym(library, name);
    if (!found || !name) {
        return found;
    }
    if (strcmp(name, "NvEncodeAPICreateInstance") == 0) {
        return replaced(gCreate, found, &createInstance);
    }
    if (strcmp(name, "cuMemAllocPitch_v2") == 0) {
        return replaced(gAllocPitch, found, &allocPitch);
    }
    return found;
}

} // namespace

bool watchEncoder(void (*need)(size_t), void (*done)(size_t), GiveMemory give)
{
    gNeed = need;
    gDone = done;
    gGive = give;
    return replaceImport(kImpDlsym, reinterpret_cast<void *>(&findSymbol));
}
