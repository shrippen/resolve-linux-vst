// Nachgebaute libcudart.so.12 für tests/vram-hook-test.sh: 1000 MiB sind immer frei, jede
// Anforderung gelingt. Gebaut mit tests/fake-cudart.map, damit die Namen Resolves Version tragen.
#include <cstddef>
#include <cstring>

#define EXPORT extern "C" __attribute__((visibility("default")))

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
    *free = size_t(1000) << 20;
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
