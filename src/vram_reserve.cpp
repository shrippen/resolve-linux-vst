// VRAM-Reserve: Resolve lässt einem anderen Programm und seinem eigenen Encoder Platz auf der
// Grafikkarte.
//
// Resolve behält GPU-Speicher, den es einmal hatte, als Vorrat und füllt so die Karte. Ein
// Programm, das für ein OFX-Plugin rechnet (z. B. der Keying-Dienst klecks-key), findet dann
// keinen Platz. Es schreibt darum in eine Datei, was es braucht, und hält sie gesperrt:
//
//   klecks-key ──► $XDG_RUNTIME_DIR/klecks-key/reserve ("PID MiB Karte", flock)
//                                   │
//   Resolve ── cudaMalloc… ──► diese Bibliothek ──► libcudart.so.12
//                  ▲                │
//                  └─ "Speicher voll": Resolve gibt Vorrat frei und fragt erneut
//
// Auch Resolves eigenem Encoder fehlt auf voller Karte der Platz, und Resolve bricht den Render ab ("Cannot
// find appropriate codec", "Failed to encode the video frame"). Dann fordert Resolve oft nichts mehr an: Die
// fertigen Bilder füllen die Karte und warten auf den Encoder, eine Absage träfe niemanden. Darum hält die
// Bibliothek selbst ein Polster auf der Karte (vram_ballast.cpp) und gibt es her, wenn vram_encoder.cpp eine
// dieser Stellen meldet. Fehlt am Polster etwas, macht Resolve dafür Platz wie für ein anderes Programm.
//
// Eigene Bibliothek, weil die Funktionen genau zu libcudart.so.12 gehören müssen (src/vram.map):
// Eine andere Bibliothek in Resolve benutzt libcudart.so.11.0, deren Aufrufe bleiben unberührt.
// Ohne Reserve und mit vollem Polster geht jeder Aufruf unverändert durch.
#include "key_service.h"
#include "log.h"
#include "process.h"
#include "sites.h"
#include "vram_ballast.h"
#include "vram_encoder.h"
#include "vram_rule.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dlfcn.h>
#include <fcntl.h>
#include <iterator>
#include <mutex>
#include <string>
#include <sys/file.h>
#include <unistd.h>

namespace {

constexpr const char *kSwitch = "RESOLVE_LINUX_VST_VRAM";
constexpr double kEncoderPatience = 10; // Sekunden, die ein Encoder auf Platz wartet; gemessen bis 2,8
constexpr useconds_t kEncoderStep = 10000;
constexpr double kLogPause = 60; // Sekunden zwischen zwei Zeilen im Protokoll

// Aus cuda_runtime_api.h (CUDA 12), ohne die Header zum Bauen zu brauchen.
using CudaError = int;
constexpr CudaError kCudaSuccess = 0;
constexpr CudaError kCudaOutOfMemory = 2;
constexpr CudaError kCudaNotInitialized = 3;
struct CudaFormat {
    int x, y, z, w; // Bits je Kanal
    int kind;
};
struct CudaExtent {
    size_t width, height, depth;
};

// Aus nvml.h.
constexpr int kNvmlSuccess = 0;
constexpr unsigned kMaxProcesses = 128;
constexpr unsigned long long kNotAvailable = ~0ull;
struct NvmlProcess {
    unsigned pid;
    unsigned long long usedGpuMemory;
    unsigned gpuInstance, computeInstance;
};

// libcudart.so.12, null solange niemand sie geladen hat (ein Plugin kann das später tun).
void *runtime()
{
    static std::atomic<void *> handle{nullptr};
    if (!handle) {
        handle = dlopen(kCudaRuntime, RTLD_LAZY | RTLD_NOLOAD);
    }
    return handle;
}

// Die Funktion gleichen Namens in libcudart.so.12, sonst null. Nie dlsym ohne Bibliothek: Das
// fände unsere eigene, die sich dann endlos selbst ruft.
template <class Function>
Function original(const char *name)
{
    void *const library = runtime();
    return library ? reinterpret_cast<Function>(dlsym(library, name)) : nullptr;
}

double now()
{
    timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return double(time.tv_sec) + double(time.tv_nsec) / 1e9;
}

// Leer: kein Ort dafür.
const std::string &keyFolder()
{
    static const std::string path = [] {
        const char *dir = getenv("XDG_RUNTIME_DIR");
        if (!dir || !*dir) {
            return std::string();
        }
        return std::string(dir) + "/klecks-key";
    }();
    return path;
}

// Die Reserve, wenn ihr Programm noch lebt: Es hält die Datei gesperrt, nach seinem Ende
// (auch nach einem Absturz) gibt der Kernel die Sperre frei.
bool readReserve(Reserve *out)
{
    if (keyFolder().empty()) {
        return false;
    }

    const int file = open((keyFolder() + "/reserve").c_str(), O_RDONLY | O_CLOEXEC);
    if (file < 0) {
        return false;
    }

    char text[96] = {};
    const bool alive = flock(file, LOCK_SH | LOCK_NB) != 0;
    const bool found = alive && read(file, text, sizeof text - 1) > 0 && parseReserve(text, out);
    close(file); // gibt auch eine eben bekommene Sperre frei
    return found;
}

// Gilt die Reserve für die Karte, auf der Resolve gerade anfordert?
bool onThisCard(const char *card)
{
    static const auto getDevice = original<CudaError (*)(int *)>("cudaGetDevice");
    static const auto getBusId = original<CudaError (*)(char *, int, int)>("cudaDeviceGetPCIBusId");
    int device = 0;
    char id[32] = {};
    if (!getDevice || !getBusId || getDevice(&device) != kCudaSuccess || getBusId(id, sizeof id, device) != kCudaSuccess) {
        return false;
    }
    return strcasecmp(id, card) == 0;
}

// Was der Prozess auf der Karte belegt, 0 wenn unbekannt.
size_t usedBy(unsigned pid, const char *card)
{
    static void *const nvml = dlopen("libnvidia-ml.so.1", RTLD_LAZY);
    if (!nvml) {
        return 0;
    }

    static const auto init = reinterpret_cast<int (*)()>(dlsym(nvml, "nvmlInit_v2"));
    static const auto byBusId = reinterpret_cast<int (*)(const char *, void **)>(dlsym(nvml, "nvmlDeviceGetHandleByPciBusId_v2"));
    static const auto processes = reinterpret_cast<int (*)(void *, unsigned *, NvmlProcess *)>(dlsym(nvml, "nvmlDeviceGetComputeRunningProcesses_v3"));
    static const bool ready = init && byBusId && processes && init() == kNvmlSuccess;
    void *device = nullptr;
    if (!ready || byBusId(card, &device) != kNvmlSuccess) {
        return 0;
    }

    NvmlProcess list[kMaxProcesses];
    unsigned count = kMaxProcesses;
    if (processes(device, &count, list) != kNvmlSuccess) {
        return 0;
    }

    for (unsigned i = 0; i < count; ++i) {
        if (list[i].pid == pid && list[i].usedGpuMemory != kNotAvailable) {
            return size_t(list[i].usedGpuMemory);
        }
    }
    return 0;
}

void logRefusal(size_t free, size_t needed)
{
    static double last = -kLogPause;
    if (now() - last < kLogPause) {
        return;
    }

    last = now();
    logMessage("VRAM: %zu MiB frei, %zu MiB sollen frei bleiben: Resolve soll seinen Vorrat leeren", free / kMiB, needed / kMiB);
}

// Die Aufrufe aus der Speicherklasse, die nach einer Absage erneut fragt (sites.h). Leer, wenn
// sie nicht gefunden sind: Dann wird niemandem abgesagt.
VramSites &pool()
{
    static VramSites sites;
    return sites;
}

bool fromPool(const void *caller)
{
    const VramSites &sites = pool();
    return std::find(std::begin(sites.after), std::end(sites.after), reinterpret_cast<uintptr_t>(caller)) != std::end(sites.after);
}

// Was klecks-key auf der Karte des rufenden Threads noch fehlt.
size_t keepForKey()
{
    Reserve reserve{};
    if (!readReserve(&reserve) || !onThisCard(reserve.card)) {
        return 0;
    }
    return stillNeeded(reserve.bytes, usedBy(reserve.pid, reserve.card));
}

// Was das Polster von der Karte braucht (BallastCard).
bool useCard(int device)
{
    static const auto use = original<CudaError (*)(int)>("cudaSetDevice");
    return use && use(device) == kCudaSuccess;
}

bool cardMemory(size_t *free, size_t *total)
{
    static const auto memory = original<CudaError (*)(size_t *, size_t *)>("cudaMemGetInfo");
    return memory && memory(free, total) == kCudaSuccess;
}

bool freeMemory(size_t *free)
{
    size_t total = 0;
    return cardMemory(free, &total);
}

void *takeMemory(size_t size)
{
    static const auto take = original<CudaError (*)(void **, size_t)>("cudaMalloc");
    void *memory = nullptr;
    return take && take(&memory, size) == kCudaSuccess ? memory : nullptr;
}

void giveMemory(void *memory)
{
    static const auto give = original<CudaError (*)(void *)>("cudaFree");
    if (give) {
        give(memory);
    }
}

// Die Karte, auf der das Polster liegt; -1: keins, weil Resolves Encoder nicht zu sehen ist oder noch
// nichts angefordert wurde.
std::atomic<bool> gEncoderSeen{false};
std::atomic<int> gBallastCard{-1};

int currentCard()
{
    static const auto getDevice = original<CudaError (*)(int *)>("cudaGetDevice");
    int device = -1;
    return getDevice && getDevice(&device) == kCudaSuccess ? device : -1;
}

// Mit Resolves erster Anforderung: Vorher ist CUDA nicht bereit. Danach: Gilt das Polster für die Karte des
// rufenden Threads?
bool onBallastCard()
{
    static std::atomic<bool> started{false};
    const int device = currentCard();
    if (gEncoderSeen && device >= 0 && !started.exchange(true)) {
        gBallastCard = device;
        startBallast({useCard, cardMemory, takeMemory, giveMemory, keepForKey}, device);
    }
    return device >= 0 && device == gBallastCard;
}

// Die letzte Anforderung dieses Threads bekam nichts.
thread_local bool gFailed = false;

// Was Encoder gerade brauchen.
std::atomic<size_t> gEncoders{0};

// So viele Encoder nehmen sich gerade ihren Platz: Resolves Anforderungen warten so lange, sonst ist er wieder weg.
std::atomic<int> gTaking{0};
constexpr useconds_t kTakingStep = 1000;
constexpr double kTakingPatience = 1; // Sekunden; die Einrichtung dauert rund 0,1

void waitForEncoder()
{
    const double start = now();
    while (gTaking > 0 && now() - start < kTakingPatience) {
        usleep(kTakingStep);
    }
}

// Soll Resolve für diese Anforderung "Speicher voll" hören? Nur beim ersten Versuch (allocate): Nach
// rund 10 ms fragt Resolve erneut, und was es dann noch will, braucht es wirklich. Nach einer zweiten
// Absage fragt es nicht mehr dasselbe (gemessen).
bool refused(size_t wanted, const void *caller)
{
    if (!fromPool(caller)) {
        return false; // auch abgeschaltet: Dann ist keine Stelle bekannt
    }

    const size_t encoders = gEncoders + (onBallastCard() ? missingBallast() : 0);
    Reserve reserve{};
    const bool program = readReserve(&reserve);
    if (!program && encoders == 0) {
        return false;
    }

    size_t free = 0;
    if (!freeMemory(&free) || free >= wanted + encoders + reserve.bytes) {
        return false; // reicht, auch ohne zu fragen, was das Programm schon belegt
    }
    const bool here = program && onThisCard(reserve.card);

    static std::mutex mutex;
    static RefusalRule rule;
    const std::lock_guard<std::mutex> lock(mutex);
    const size_t needed = encoders + (here ? stillNeeded(reserve.bytes, usedBy(reserve.pid, reserve.card)) : 0);
    if (!rule.refuse(free, wanted, needed, now())) {
        return false;
    }
    logRefusal(free, needed);
    return true;
}

// Bittet klecks-key, die Karte zu verlassen. Höchstens einmal je Pause, auch wenn es nicht antwortet: Wer
// gleichzeitig schneidet und stanzt, soll nicht nach jedem Bild auf das Modell warten.
bool parkKey()
{
    constexpr double kPause = 30; // Sekunden
    static std::mutex mutex;
    static double last = -kPause;
    static bool parked = false;
    const double start = now();
    const std::lock_guard<std::mutex> lock(mutex);
    if (last > start) {
        return parked; // ein anderer Thread hat gefragt, während dieser wartete
    }
    if (keyFolder().empty() || now() - last < kPause) {
        return false;
    }

    parked = askToPark(keyFolder());
    last = now();
    if (parked) {
        logMessage("VRAM: klecks-key hat die Karte verlassen");
    }
    return parked;
}

// Eine Anforderung von Resolve: `call` ruft NVIDIAs Funktion. Bekommt ein Thread auch beim zweiten Versuch
// nichts, muss klecks-key von der Karte. Das Polster bleibt dem Encoder: Danach leert Resolve seinen Vorrat
// selbst ("Flushing GPU memory") und fragt noch einmal, gemessen meist mit Erfolg.
template <class Call>
CudaError allocate(size_t wanted, const void *caller, Call call)
{
    waitForEncoder();
    const bool secondTry = gFailed && fromPool(caller);
    gFailed = true;
    if (!secondTry && refused(wanted, caller)) {
        return kCudaOutOfMemory;
    }

    CudaError result = call();
    if (result == kCudaOutOfMemory && secondTry && parkKey()) {
        result = call();
    }
    gFailed = result == kCudaOutOfMemory;
    return result;
}

// Macht Platz, damit der Encoder `room` findet: aus dem Polster, und reicht das nicht, sollen klecks-key die
// Karte verlassen und Resolve Vorrat freigeben.
void makeRoom(size_t room)
{
    size_t free = 0;
    if (!freeMemory(&free) || free >= room) {
        return;
    }

    const size_t before = free;
    const double start = now();
    if (giveBallast(room - free) > 0 && !freeMemory(&free)) {
        return;
    }
    if (free < room) {
        parkKey();
    }
    while (free < room && now() - start < kEncoderPatience) {
        usleep(kEncoderStep);
        if (!freeMemory(&free)) {
            break;
        }
    }
    logMessage("VRAM: Platz für den Encoder: %zu MiB frei statt %zu, %zu gewünscht, nach %.2f s", free / kMiB, before / kMiB, room / kMiB,
               now() - start);
}

void encoderNeeds(size_t room)
{
    gEncoders += room;
    makeRoom(room);
    ++gTaking;
    size_t free = 0;
    if (freeMemory(&free) && free < room) {
        giveBallast(room - free); // in der letzten Millisekunde belegt
    }
}

void encoderDone(size_t room)
{
    --gTaking;
    gEncoders -= room;
}

size_t pixelBytes(const CudaFormat *format)
{
    constexpr int kBitsPerByte = 8;
    return format ? size_t(format->x + format->y + format->z + format->w) / kBitsPerByte : 0;
}

size_t atLeastOne(size_t n)
{
    return n ? n : 1;
}

size_t volume(const CudaExtent &extent)
{
    return extent.width * atLeastOne(extent.height) * atLeastOne(extent.depth);
}

__attribute__((constructor)) void start()
{
    if (switchedOff(kSwitch) || !isResolveMain()) {
        return;
    }

    openLog();
    if (!runtime()) {
        logMessage("VRAM: Resolve benutzt %s nicht, die VRAM-Reserve ist aus", kCudaRuntime);
        return;
    }

    VramSites found;
    std::string error;
    if (!findVramSites(ElfFile("/proc/self/exe"), &found, &error)) {
        logMessage("VRAM: Aufruf in Resolve nicht gefunden (%s), die VRAM-Reserve ist aus", error.c_str());
        return;
    }
    pool() = found;
    gEncoderSeen = watchEncoder(encoderNeeds, encoderDone, giveBallast);
    if (!gEncoderSeen) {
        logMessage("VRAM: Resolve bindet dlsym nicht ein, kein Platz für den Encoder");
    }
}

} // namespace

// Ruft die Funktion gleichen Namens in libcudart.so.12, wenn Resolve den Speicher haben soll.
#define PASS_OR_REFUSE(name, wanted, ...)                                                                    \
    static const auto function = original<decltype(&name)>(#name);                                           \
    if (!function) {                                                                                         \
        return kCudaNotInitialized;                                                                          \
    }                                                                                                        \
    return allocate(wanted, __builtin_return_address(0), [&] { return function(__VA_ARGS__); })

#define EXPORT extern "C" __attribute__((visibility("default")))

EXPORT CudaError cudaMalloc(void **out, size_t size)
{
    PASS_OR_REFUSE(cudaMalloc, size, out, size);
}

EXPORT CudaError cudaMallocArray(void **out, const CudaFormat *format, size_t width, size_t height, unsigned flags)
{
    PASS_OR_REFUSE(cudaMallocArray, width * atLeastOne(height) * pixelBytes(format), out, format, width, height, flags);
}

EXPORT CudaError cudaMalloc3DArray(void **out, const CudaFormat *format, CudaExtent extent, unsigned flags)
{
    PASS_OR_REFUSE(cudaMalloc3DArray, volume(extent) * pixelBytes(format), out, format, extent, flags);
}
