// Nachgebaute libcudart.so.12 für tests/vram-hook-test.sh: FAKE_FREE MiB (sonst 1000)
// von FAKE_TOTAL sind frei (sonst eine Karte, zu klein für ein Polster), eine Anforderung gelingt, solange es reicht. Dazu ein nachgebauter Encoder wie in libnvidia-encode
// und eine Funktion wie in libcuda. Gebaut mit tests/fake-cudart.map, damit die Namen Resolves Version tragen.
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

#define EXPORT extern "C" __attribute__((visibility("default")))

namespace {

size_t startFree()
{
    const char *mib = getenv("FAKE_FREE");
    return (mib ? size_t(atoi(mib)) : size_t(1000)) << 20;
}
std::atomic<size_t> gFree{startFree()};

} // namespace

// Wie Resolve, das nach einer Absage Vorrat freigibt.
EXPORT void cudaFakeRelease(size_t size)
{
    gFree += size;
}

EXPORT void cudaFakeFill()
{
    gFree = startFree();
}

// Resolve braucht alles, was noch frei ist.
EXPORT void cudaFakeTakeAll()
{
    gFree = 0;
}

// Gibt es die Datei FAKE_PARKED, hat klecks-key die Karte verlassen: Dann ist sein Platz frei.
void leaveCard()
{
    constexpr size_t kModel = size_t(4000) << 20;
    static std::atomic<bool> left{false};
    const char *parked = getenv("FAKE_PARKED");
    if (parked && access(parked, F_OK) == 0 && !left.exchange(true)) {
        gFree += kModel;
    }
}

// Die Adresse ist die Größe: So weiß cudaFree, was frei wird.
EXPORT int cudaMalloc(void **out, size_t size)
{
    leaveCard();
    if (gFree < size) {
        return 2;
    }
    gFree -= size;
    *out = reinterpret_cast<void *>(size);
    return 0;
}

EXPORT int cudaFree(void *memory)
{
    gFree += reinterpret_cast<size_t>(memory);
    return 0;
}

EXPORT int cudaSetDevice(int)
{
    return 0;
}

// Nur da, damit tests/vram-hook-test.cpp sie ruft wie Resolve.
EXPORT int cudaMallocArray(void **out, const void *, size_t, size_t, unsigned)
{
    return cudaMalloc(out, 0);
}

EXPORT int cudaMalloc3DArray(void **out, const void *, size_t, size_t, size_t, unsigned)
{
    return cudaMalloc(out, 0);
}

EXPORT int cudaMemGetInfo(size_t *free, size_t *total)
{
    leaveCard();
    *free = gFree;
    const char *mib = getenv("FAKE_TOTAL");
    *total = (mib ? size_t(atoi(mib)) : size_t(400)) << 20;
    return 0;
}

// Dasselbe ohne die vorgeladene Bibliothek, für das Testprogramm.
EXPORT int cudaFakeInfo(size_t *free, size_t *total)
{
    return cudaMemGetInfo(free, total);
}

EXPORT int cudaGetDevice(int *device)
{
    *device = 0;
    return 0;
}

EXPORT int cudaDeviceGetPCIBusId(char *id, int size, int)
{
    strncpy(id, "FFFF:FF:1F.0", size_t(size)); // gibt es nicht: niemand belegt dort etwas
    return 0;
}

// Wie ein Plugin, das Speicher holt: über die PLT, also über eine vorgeladene Bibliothek.
EXPORT int allocate(size_t size)
{
    void *out = nullptr;
    return cudaMalloc(&out, size);
}

namespace {

constexpr size_t kSessionNeeds = size_t(10) << 20;  // gemessen: 2 bis 10 MiB
constexpr size_t kEncoderNeeds = size_t(510) << 20; // gemessen: HEVC in 8K

// nvEncOpenEncodeSessionEx; NVIDIA meldet auf voller Karte "Gerät nicht unterstützt".
int openSession(void *, void **)
{
    return gFree < kSessionNeeds ? 2 : 0;
}

// NV_ENC_ERR_OUT_OF_MEMORY, wenn der Platz fehlt, und wie bei NVIDIA ist die Sitzung dann hin.
int initializeEncoder(void *, void *)
{
    static bool broken = false;
    if (broken) {
        return 8;
    }
    broken = gFree < kEncoderNeeds;
    if (broken) {
        return 10;
    }
    gFree -= kEncoderNeeds;
    return 0;
}

} // namespace

// libcuda
EXPORT int cuMemAllocPitch_v2(unsigned long long *, size_t *, size_t width, size_t height, unsigned)
{
    if (gFree < width * height) {
        return 2;
    }
    gFree -= width * height;
    return 0;
}

EXPORT int NvEncodeAPICreateInstance(void *list)
{
    constexpr size_t kInitializeAt = 0x60, kOpenAt = 0xf0; // NV_ENCODE_API_FUNCTION_LIST
    const auto initialize = &initializeEncoder;
    const auto open = &openSession;
    memcpy(static_cast<char *>(list) + kInitializeAt, &initialize, sizeof initialize);
    memcpy(static_cast<char *>(list) + kOpenAt, &open, sizeof open);
    return 0;
}
