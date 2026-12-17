// Resolve holt die Funktionen für den Encoder zur Laufzeit mit dlsym. Diese Datei gibt auf drei
// Namen eigene Funktionen heraus; NVIDIAs Bibliotheken bleiben unverändert:
//
//   NvEncodeAPICreateInstance ──► Liste ──► nvEncInitializeEncoder   vorher Platz machen: Nach
//                                           einem Fehlschlag ist die Sitzung unbrauchbar
//   cuMemAllocPitch, cuMemAlloc (Bildpuffer)   bei "Speicher voll" Platz machen, noch einmal rufen
#include "vram_encoder.h"

#include "patch.h"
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
};
static_assert(offsetof(FunctionList, initializeEncoder) == 0x60);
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

// NVIDIAs Funktionen, gesetzt, bevor Resolve die eigenen bekommt.
std::atomic<int (*)(FunctionList *)> gCreate{nullptr};
std::atomic<int (*)(void *, void *)> gInitialize{nullptr};
std::atomic<int (*)(DevicePointer *, size_t *, size_t, size_t, unsigned)> gAllocPitch{nullptr};
std::atomic<int (*)(DevicePointer *, size_t)> gAlloc{nullptr};

template <class Call>
auto withRoom(size_t bytes, Call call)
{
    gNeed(bytes);
    const auto result = call();
    gDone(bytes);
    return result;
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

int createInstance(FunctionList *list)
{
    const int result = gCreate.load()(list);
    if (result == kNvencSuccess && list->initializeEncoder && list->initializeEncoder != initializeEncoder) {
        gInitialize = list->initializeEncoder;
        list->initializeEncoder = initializeEncoder;
    }
    return result;
}

int allocPitch(DevicePointer *out, size_t *pitch, size_t width, size_t height, unsigned elementSize)
{
    const auto call = [&] { return gAllocPitch.load()(out, pitch, width, height, elementSize); };
    const int result = call();
    return result == kCudaOutOfMemory ? withRoom(bufferRoom(width * height), call) : result;
}

int alloc(DevicePointer *out, size_t size)
{
    const auto call = [&] { return gAlloc.load()(out, size); };
    const int result = call();
    return result == kCudaOutOfMemory ? withRoom(bufferRoom(size), call) : result;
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
    if (strcmp(name, "cuMemAlloc_v2") == 0) {
        return replaced(gAlloc, found, &alloc);
    }
    return found;
}

} // namespace

bool watchEncoder(void (*need)(size_t), void (*done)(size_t))
{
    gNeed = need;
    gDone = done;
    return replaceImport("dlsym", reinterpret_cast<void *>(&findSymbol));
}
