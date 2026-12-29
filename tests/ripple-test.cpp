// Test des Tangent Ripple (src/ripple_map.h, src/ripple_panel.cpp) mit einem nachgestellten Gerät,
// ohne Resolve (make test).
#include "../src/ripple_map.h"
#include "../src/ripple_panel.h"

#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <chrono>
#include <future>
#include <thread>

#include "expect.h"
#include "temp_base.h"

namespace {

constexpr int kWaitMs = 5000;

// Paket, wie es Blackmagics Dienst schickt (am Original mitgeschnitten).
std::string packet(uint16_t command, uint16_t control, std::initializer_list<int16_t> values)
{
    std::string out;
    appendPacket(out, PanelCommand(command), control, values.begin(), uint32_t(values.size() * sizeof(int16_t)));
    return out;
}

std::string one(const uint8_t (&report)[kRippleReport])
{
    uint8_t held = 0;
    return rippleToPanel(report, held);
}

// Liest, bis want da ist oder nichts mehr kommt.
bool arrives(int fd, const std::string &want)
{
    std::string got;
    pollfd p{fd, POLLIN, 0};
    while (got.size() < want.size() && poll(&p, 1, kWaitMs) > 0) {
        char data[256];
        const ssize_t n = read(fd, data, sizeof data);
        if (n <= 0) {
            break;
        }
        got.append(data, size_t(n));
    }
    return got == want;
}

void testMapping()
{
    expect(one({}).empty(), "Ruhe: kein Paket");
    expect(one({0, 5, 2}) == packet(5, 0x1300, {-5, 2}), "linker Ball rechts oben");
    expect(one({0, 0, 0, 0, 0x81, 0x80}) == packet(5, 0x1301, {127, -128}), "mittlerer Ball, Grenzwerte");
    expect(one({0, 0, 0, 0xf5}) == packet(4, 0x1310, {-11}), "linker Regler");
    expect(one({0, 0, 0, 0, 0, 0, 3}) == packet(4, 0x1311, {3}), "mittlerer Regler");
    expect(one({0, 0, 0, 0, 0, 0, 0, 1, 0, 2}) == packet(5, 0x1302, {-1, 0}) + packet(4, 0x1312, {2}), "rechts Ball und Regler");
    expect(one({0x81}) == packet(3, 0x2294, {1}) + packet(3, 0x2240, {1}), "A und B");
}

void testKeysOnce()
{
    uint8_t held = 0;
    const uint8_t down[kRippleReport] = {0x02}, both[kRippleReport] = {0x06}, up[kRippleReport] = {};
    expect(rippleToPanel(down, held) == packet(3, 0x1210, {1}), "Taste gedrückt");
    expect(rippleToPanel(down, held).empty(), "gehalten: kein zweites Paket");
    expect(rippleToPanel(both, held) == packet(3, 0x1211, {1}), "zweite Taste dazu");
    expect(rippleToPanel(up, held).empty(), "Loslassen: kein Paket");
    expect(!rippleToPanel(down, held).empty(), "erneut gedrückt");
}

void testRequests()
{
    std::string stream = packet(18, 0x3000, {1, 2, 3}) + packet(10, 0x3000, {}) + packet(10, 0x3000, {7});
    std::string part = stream.substr(0, stream.size() - 1);
    expect(takeStatusRequests(part) == 1 && part.size() == kPanelHeader + 1, "halbes Paket bleibt liegen");
    part += stream.back();
    expect(takeStatusRequests(part) == 1 && part.empty(), "Rest nachgereicht");
}

// So ruft Resolve den Dienst auf: ohne Socket, der Dienst lauscht selbst.
void testType()
{
    char t[] = "-t", type[] = "BMDL", p[] = "-p", path[] = "/opt/resolve";
    char *argv[] = {t, type, p, path, nullptr};
    expect(panelType(5, argv) == "BMDL", "Aufruf von Resolve gelesen");
    expect(panelType(1, argv).empty(), "Schalter ohne Wert");
}

int plugged = -1;

int openPlugged()
{
    const int fd = plugged;
    plugged = -1;
    return fd;
}

// Steckt einen Ripple an, liefert seine andere Seite.
int plugIn()
{
    int pair[2] = {-1, -1};
    if (socketpair(AF_UNIX, SOCK_SEQPACKET, 0, pair) == 0) {
        plugged = pair[1];
    }
    return pair[0];
}

int callPanel(const std::string &path)
{
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, path.c_str());
    const int app = socket(AF_UNIX, SOCK_STREAM, 0);
    for (int waited = 0; waited < kWaitMs; waited += 10) {
        if (connect(app, reinterpret_cast<const sockaddr *>(&address), sizeof address) == 0) {
            return app;
        }
        usleep(10000);
    }
    return app;
}

// Anrufen, Bericht, Statusfrage, abziehen, anstecken, auflegen, neu anrufen, anhalten.
void testPanel()
{
    const std::string path = tempBase() / ("ripple-test-" + std::to_string(getpid()));
    const std::string init = packet(1024, 0, {0, 0, 1, 0}), moved = packet(5, 0x1300, {-5, 2});
    const uint8_t report[kRippleReport] = {0, 5, 2};
    const int stop = eventfd(0, 0);
    int ripple = plugIn();
    std::thread panel([&] { expect(servePanel(path.c_str(), stop, openPlugged), "Socket geöffnet"); });

    int app = callPanel(path);
    expect(arrives(app, init), "meldet ein Panel an");
    (void)!write(ripple, report, sizeof report);
    expect(arrives(app, moved), "Bericht kommt bei Resolve an");
    const std::string ask = packet(10, 0x3000, {});
    (void)!write(app, ask.data(), ask.size());
    expect(arrives(app, packet(10, 0x3000, {0, 0, 0, 0})), "Status beantwortet");

    const int again = plugIn();
    close(ripple);
    (void)!write(again, report, sizeof report);
    expect(arrives(app, moved), "nach dem Wiederanstecken geht es weiter");

    ripple = plugIn();
    close(app);
    app = callPanel(path);
    expect(arrives(app, init), "Resolve legt auf und ruft neu an");

    eventfd_write(stop, 1);
    panel.join();
    expect(access(path.c_str(), F_OK) != 0, "hält an und räumt den Socket weg");
    close(app);
    close(ripple);
    close(again);
}

// Ein Signal vor dem ersten Anruf darf den Halt nicht aufhalten.
void testSignal()
{
    const std::string path = tempBase() / ("ripple-test-" + std::to_string(getpid()));
    const int stop = eventfd(0, 0);
    signal(SIGUSR1, [](int) {});
    std::promise<void> done;
    std::future<void> ended = done.get_future();
    std::thread panel([&] {
        servePanel(path.c_str(), stop, openPlugged);
        done.set_value();
    });
    while (access(path.c_str(), F_OK) != 0) {
        usleep(1000);
    }
    usleep(50000);
    pthread_kill(panel.native_handle(), SIGUSR1);
    usleep(50000);
    eventfd_write(stop, 1);

    const bool stopped = ended.wait_for(std::chrono::seconds(2)) == std::future_status::ready;
    expect(stopped, "hält auch nach einem Signal an");
    if (!stopped) {
        close(callPanel(path)); // weckt accept
    }
    panel.join();
}

} // namespace

int main()
{
    testMapping();
    testKeysOnce();
    testRequests();
    testType();
    testPanel();
    testSignal();
    return failures ? 1 : 0;
}
