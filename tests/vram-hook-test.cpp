// Steht für Resolve (tests/vram-hook-test.sh nennt es so): holt Speicher aus der nachgebauten
// CUDA-Bibliothek und schreibt die Ergebnisse, 0 = bekommen, 2 = voll.
// Aufruf: resolve <Stelle> <Pause in ms vor jedem Versuch>…
//   again   ruft so wie die Stelle in Resolve, die erneut fragt (findVramSites, src/sites.h)
//   once    ruft wie Resolves Speicher für den RED-Decoder: Der Fehler geht gleich weiter
//   encode  richtet einen Encoder für 8K ein, während ein zweiter Thread alle <Pause> ms so ruft wie
//           bei `again` und nach einer Absage Vorrat freigibt (0: kein zweiter Thread); schreibt das Ergebnis des Encoders
//           und das eines Aufrufs danach, bei wieder voller Karte
//   pitch   wie encode, holt stattdessen 200 MiB beim Treiber (cuMemAllocPitch)
//   stall   belegt die Karte nach einer Anforderung und <Pause> ms ganz, dann braucht der Encoder für 8K seinen
//           Platz und 18 Bildpuffer, während niemand etwas anfordert; schreibt 0 oder den ersten Fehler
//   twice   zweimal stall: Dazwischen ist kurz Speicher frei, den Resolve gleich wieder belegt
//   last    wie stall, danach ruft Resolve zweimal wie bei `again`; schreibt beide Ergebnisse
//   both    wie last, aber zwei Threads zugleich und ohne Polster; schreibt, wie viele beim zweiten Versuch nichts bekamen,
//           und 9, wenn sie zusammen länger als 12 s warteten
//   late    zwei Threads, denen ohne Absage der Speicher fehlt, der zweite 15 ms später; schreibt beide Ergebnisse
//   spare   nach einer Anforderung und <Pause> ms: 0, wenn die 4000 MiB der Reserve frei geblieben sind
//   <Datei> lädt diese Bibliothek erst zur Laufzeit und lässt sie holen, wie ein Plugin
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <thread>
#include <unistd.h>

extern "C" int cudaMalloc(void **out, size_t size) __attribute__((weak));
extern "C" void cudaFakeRelease(size_t size) __attribute__((weak));
extern "C" void cudaFakeFill() __attribute__((weak));
extern "C" void cudaFakeTakeAll() __attribute__((weak));
extern "C" int cudaFakeInfo(size_t *free, size_t *total) __attribute__((weak));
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
    constexpr int kInitialize = 11, kOpen = 29;

    void *const library = dlopen("libcudart.so.12", RTLD_NOW);
    const auto create = reinterpret_cast<int (*)(void *)>(dlsym(library, "NvEncodeAPICreateInstance"));
    if (!create || create(&list) != 0) {
        return -1;
    }

    void *session = nullptr;
    const int error = reinterpret_cast<int (*)(void *, void **)>(list.functions[kOpen])(&params, &session);
    if (error != 0) {
        return error;
    }
    return reinterpret_cast<int (*)(void *, void *)>(list.functions[kInitialize])(nullptr, &params);
}

constexpr size_t kPicture = size_t(200) << 20;

int allocatePitch(size_t size)
{
    void *const library = dlopen("libcudart.so.12", RTLD_NOW);
    const auto allocate = reinterpret_cast<int (*)(unsigned long long *, size_t *, size_t, size_t, unsigned)>(
        dlsym(library, "cuMemAllocPitch_v2"));
    unsigned long long out = 0;
    size_t pitch = 0;
    return allocate(&out, &pitch, size / 1000, 1000, 4);
}

int allocatePicture()
{
    return allocatePitch(kPicture);
}

// So war es bei einem Render: Die fertigen Bilder füllen die Karte und warten auf den Encoder.
void fillCard(int pause)
{
    again(1);
    usleep(useconds_t(pause) * 1000);
    cudaFakeTakeAll();
}

int startRender()
{
    constexpr int kBuffers = 18; // gemessen, in jeder Bildgröße
    constexpr size_t kBuffer8k = 7680 * 4320 * 3 / 2;
    int error = initializeEncoder();
    for (int i = 0; i < kBuffers && error == 0; ++i) {
        error = allocatePitch(kBuffer8k);
    }
    return error;
}

int stall(int pause)
{
    fillCard(pause);
    return startRender();
}

int twice(int pause)
{
    const int first = stall(pause);
    sleep(2); // der Render läuft
    cudaFakeRelease(size_t(3000) << 20);
    usleep(100000); // gemessen: Dann hat Resolve den Platz wieder
    cudaFakeTakeAll();
    return first * 100 + startRender();
}

// Zwei Threads, denen zugleich der Speicher fehlt.
int both(int pause)
{
    fillCard(pause);
    std::atomic<int> failed{0};
    const auto ask = [&] {
        again(100 << 20);
        failed += again(100 << 20) != 0;
    };
    constexpr auto kPatience = std::chrono::seconds(12); // einmal auf klecks-key warten, nicht zweimal
    const auto start = std::chrono::steady_clock::now();
    std::thread other(ask);
    ask();
    other.join();
    return std::chrono::steady_clock::now() - start > kPatience ? 9 : failed.load();
}

// Jeder fragt zweimal wie Resolve, 10 ms auseinander.
void twoTries(int *first, int *second)
{
    *first = again(100 << 20);
    usleep(10000);
    *second = again(100 << 20);
}

void late(int pause)
{
    fillCard(pause);
    int a1 = 0, a2 = 0, b1 = 0, b2 = 0;
    std::thread other([&] {
        usleep(15000);
        twoTries(&b1, &b2);
    });
    twoTries(&a1, &a2);
    other.join();
    printf("%d%d %d%d\n", a1, a2, b1, b2);
}

int spare(int pause)
{
    constexpr size_t kReserve = size_t(4000) << 20; // wie in tests/vram-hook-test.sh
    again(1);
    usleep(useconds_t(pause) * 1000);
    size_t free = 0, total = 0;
    cudaFakeInfo(&free, &total);
    return free < kReserve;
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
           : strcmp(where, "pitch") == 0 ? allocatePicture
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

// Die Arten, die nur eine Pause bekommen und ihr Ergebnis selbst schreiben.
void last(int pause)
{
    fillCard(pause);
    const int first = again(100 << 20);
    printf("%d%d\n", first, again(100 << 20));
}

template <int (*run)(int)>
void number(int pause)
{
    printf("%d\n", run(pause));
}

struct Kind {
    const char *name;
    void (*run)(int pause);
};
constexpr Kind kKinds[] = {
    {"stall", number<stall>}, {"twice", number<twice>}, {"late", late},
    {"spare", number<spare>}, {"both", number<both>},   {"last", last},
};

int main(int argc, char **argv)
{
    for (const Kind &kind : kKinds) {
        if (argc == 3 && strcmp(argv[1], kind.name) == 0) {
            kind.run(atoi(argv[2]));
            return 0;
        }
    }

    if (argc == 3 && besideJob(argv[1])) {
        printf("%d", besideFrames(besideJob(argv[1]), atoi(argv[2])));
        cudaFakeFill();
        usleep(100000); // länger als die Pause zwischen zwei Absagen
        printf("%d\n", again(100 << 20));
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
