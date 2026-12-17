// Steht für Resolve (tests/vram-hook-test.sh nennt es so): holt Speicher aus der nachgebauten
// CUDA-Bibliothek und schreibt die Ergebnisse, 0 = bekommen, 2 = voll.
// Aufruf: resolve <Stelle> <Pause in ms vor jedem Versuch>…
//   again   ruft so wie die Stelle in Resolve, die erneut fragt (findVramSites, src/sites.h)
//   once    ruft wie Resolves Speicher für den RED-Decoder: Der Fehler geht gleich weiter
//   encode  richtet einen Encoder für 8K ein, während ein zweiter Thread alle <Pause> ms so ruft wie
//           bei `again` und nach einer Absage Vorrat freigibt (0: kein zweiter Thread); schreibt das Ergebnis des Encoders
//   pitch, linear  wie encode, holt stattdessen 200 MiB beim Treiber (cuMemAllocPitch, cuMemAlloc)
//   <Datei> lädt diese Bibliothek erst zur Laufzeit und lässt sie holen, wie ein Plugin
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <thread>
#include <unistd.h>

extern "C" int cudaMalloc(void **out, size_t size) __attribute__((weak));
extern "C" void cudaFakeRelease(size_t size) __attribute__((weak));
extern "C" int askAgain(void **out, size_t size);

// Dieselben Befehle nach dem Aufruf wie in Resolve 21.2.2; was danach kommt, ist hier egal.
// Mit -DCHANGED sieht einer der drei anders aus, wie nach einem Update von Resolve.
#ifdef CHANGED
#define CHECK_ARRAY "or %eax, %eax"
#else
#define CHECK_ARRAY "test %eax, %eax"
#endif
#define CALL(name, function, check)                                                                          \
    asm(".text\n.globl " name "\n" name ":\n push %rbp\n call " function "@PLT\n " check "\n je 1f\n"      \
        " mov %eax, %ebp\n call quiet\n test %al, %al\n mov %ebp, %eax\n1: pop %rbp\n ret\n")
CALL("askAgain", "cudaMalloc", "test %eax, %eax");
CALL("askArray", "cudaMallocArray", CHECK_ARRAY);
CALL("ask3DArray", "cudaMalloc3DArray", "test %eax, %eax");
asm(".text\nquiet:\n xor %eax, %eax\n ret\n");

namespace {

int again(size_t size)
{
    void *out = nullptr;
    return askAgain(&out, size);
}

int once(size_t size)
{
    void *out = nullptr;
    const int error = cudaMalloc(&out, size);
    usleep(0); // damit hier ein Aufruf steht und kein Sprung
    return error;
}

// Resolve holt die Funktionen des Encoders mit dlsym aus NVIDIAs Bibliothek.
int initializeEncoder()
{
    struct {
        uint32_t version, reserved;
        void *functions[64];
    } list{};
    struct {
        uint32_t version;
        uint8_t ids[32];
        uint32_t width, height;
    } params{1, {}, 7680, 4320};
    constexpr int kInitialize = 11;

    void *const library = dlopen("libcudart.so.12", RTLD_NOW);
    const auto create = reinterpret_cast<int (*)(void *)>(dlsym(library, "NvEncodeAPICreateInstance"));
    if (!create || create(&list) != 0) {
        return -1;
    }
    return reinterpret_cast<int (*)(void *, void *)>(list.functions[kInitialize])(nullptr, &params);
}

constexpr size_t kPicture = size_t(200) << 20;

int allocatePitch()
{
    void *const library = dlopen("libcudart.so.12", RTLD_NOW);
    const auto allocate = reinterpret_cast<int (*)(unsigned long long *, size_t *, size_t, size_t, unsigned)>(
        dlsym(library, "cuMemAllocPitch_v2"));
    unsigned long long out = 0;
    size_t pitch = 0;
    return allocate(&out, &pitch, kPicture / 1000, 1000, 4);
}

int allocateLinear()
{
    void *const library = dlopen("libcudart.so.12", RTLD_NOW);
    const auto allocate = reinterpret_cast<int (*)(unsigned long long *, size_t)>(dlsym(library, "cuMemAlloc_v2"));
    unsigned long long out = 0;
    return allocate(&out, kPicture);
}

// Ruft `work`, während ein zweiter Thread Bilder rechnet.
int besideFrames(int (*work)(), int pause)
{
    std::atomic<bool> done{false};
    std::thread frames([&] {
        while (!done && pause > 0) {
            if (again(100 << 20) != 0) {
                cudaFakeRelease(size_t(3000) << 20);
            }
            usleep(useconds_t(pause) * 1000);
        }
    });
    const int result = work();
    done = true;
    frames.join();
    return result;
}

// Was die Stelle <where> ruft, null bei den übrigen.
int (*besideJob(const char *where))()
{
    return strcmp(where, "encode") == 0 ? initializeEncoder
           : strcmp(where, "pitch") == 0 ? allocatePitch
           : strcmp(where, "linear") == 0 ? allocateLinear
                                          : nullptr;
}

using Allocate = int (*)(size_t);

Allocate allocator(const char *where)
{
    if (strcmp(where, "again") == 0) {
        return again;
    }
    if (strcmp(where, "once") == 0) {
        return once;
    }
    void *const cuda = dlopen(where, RTLD_NOW | RTLD_LOCAL);
    return cuda ? reinterpret_cast<Allocate>(dlsym(cuda, "allocate")) : nullptr;
}

} // namespace

int main(int argc, char **argv)
{
    if (argc == 3 && besideJob(argv[1])) {
        printf("%d\n", besideFrames(besideJob(argv[1]), atoi(argv[2])));
        return 0;
    }

    const Allocate allocate = argc > 1 ? allocator(argv[1]) : nullptr;
    if (!allocate) {
        fprintf(stderr, "%s\n", dlerror());
        return 1;
    }

    for (int i = 2; i < argc; ++i) {
        usleep(useconds_t(atoi(argv[i])) * 1000);
        printf("%d", allocate(100 << 20));
    }
    printf("\n");
    return 0;
}
