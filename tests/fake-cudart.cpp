// Nachgebaute libcudart.so.12 für tests/vram-hook-test.sh: FAKE_FREE MiB (sonst 1000)
// sind frei, jede Anforderung gelingt. Dazu ein nachgebauter Encoder wie in libnvidia-encode
// und zwei Funktionen wie in libcuda. Gebaut mit tests/fake-cudart.map, damit die Namen Resolves Version tragen.
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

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

EXPORT int cudaMalloc(void **out, size_t)
{
    static char memory;
    *out = &memory;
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
    *free = gFree;
    *total = size_t(24000) << 20;
    return 0;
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

constexpr size_t kEncoderNeeds = size_t(510) << 20; // gemessen: HEVC in 8K

// NV_ENC_ERR_OUT_OF_MEMORY, wenn der Platz fehlt, und wie bei NVIDIA ist die Sitzung dann hin.
int initializeEncoder(void *, void *)
{
    static bool broken = false;
    if (broken) {
        return 8;
    }
    broken = gFree < kEncoderNeeds;
    return broken ? 10 : 0;
}

} // namespace

// libcuda: gelingt nur, wenn der Platz wirklich frei ist.
EXPORT int cuMemAllocPitch_v2(unsigned long long *, size_t *, size_t width, size_t height, unsigned)
{
    return gFree < width * height ? 2 : 0;
}

EXPORT int cuMemAlloc_v2(unsigned long long *, size_t size)
{
    return gFree < size ? 2 : 0;
}

EXPORT int NvEncodeAPICreateInstance(void *list)
{
    constexpr size_t kInitializeAt = 0x60; // NV_ENCODE_API_FUNCTION_LIST
    const auto function = &initializeEncoder;
    memcpy(static_cast<char *>(list) + kInitializeAt, &function, sizeof function);
    return 0;
}
