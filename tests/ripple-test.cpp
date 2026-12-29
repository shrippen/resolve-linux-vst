// Test des Tangent Ripple (src/ripple_map.h, src/ripple_panel.cpp) mit einem nachgestellten Gerät,
// ohne Resolve (make test).
#include "../src/ripple_map.h"
#include "../src/ripple_panel.h"

#include <poll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <unistd.h>

#include <thread>

#include "expect.h"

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
    expect(one({0, 5, 2}) == packet(5, 0x1300, {5, -2}), "linker Ball rechts oben");
    expect(one({0, 0, 0, 0, 0x81, 0x80}) == packet(5, 0x1301, {-127, 128}), "mittlerer Ball, Grenzwerte");
    expect(one({0, 0, 0, 0xf5}) == packet(4, 0x1310, {-11}), "linker Regler");
    expect(one({0, 0, 0, 0, 0, 0, 3}) == packet(4, 0x1311, {3}), "mittlerer Regler");
    expect(one({0, 0, 0, 0, 0, 0, 0, 1, 0, 2}) == packet(5, 0x1302, {1, 0}) + packet(4, 0x1312, {2}), "rechts Ball und Regler");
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

void testArgs()
{
    char t[] = "-t", type[] = "BMDL", s[] = "-s", fd[] = "42";
    char *argv[] = {t, type, s, fd, nullptr};
    const PanelArgs args = panelArgs(5, argv);
    expect(args.type == "BMDL" && args.socket == 42, "Aufruf von Resolve gelesen");
    expect(panelArgs(1, argv).type.empty(), "Schalter ohne Wert");
}

int replug = -1;

int openReplug()
{
    const int fd = replug;
    replug = -1;
    return fd;
}

// Anmelden, Bericht, Statusfrage, abziehen, wieder anstecken, anhalten.
void testLoop()
{
    int app[2], first[2], second[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, app) || socketpair(AF_UNIX, SOCK_SEQPACKET, 0, first)
        || socketpair(AF_UNIX, SOCK_SEQPACKET, 0, second)) {
        expect(false, "Sockets");
        return;
    }
    const int stop = eventfd(0, 0);
    replug = second[1];
    std::thread panel(servePanel, app[1], stop, first[1], openReplug);
    expect(arrives(app[0], packet(1024, 0, {0, 0, 1, 0})), "meldet ein Panel an");

    const uint8_t report[kRippleReport] = {0, 5, 2};
    (void)!write(first[0], report, sizeof report);
    expect(arrives(app[0], packet(5, 0x1300, {5, -2})), "Bericht kommt bei Resolve an");

    const std::string ask = packet(10, 0x3000, {});
    (void)!write(app[0], ask.data(), ask.size());
    expect(arrives(app[0], packet(10, 0x3000, {0, 0, 0, 0})), "Status beantwortet");

    close(first[0]);
    (void)!write(second[0], report, sizeof report);
    expect(arrives(app[0], packet(5, 0x1300, {5, -2})), "nach dem Wiederanstecken geht es weiter");

    eventfd_write(stop, 1);
    panel.join();
    expect(true, "hält an");
}

// Resolve legt auf: Der Dienst endet von selbst.
void testHangup()
{
    int app[2], device[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, app) || socketpair(AF_UNIX, SOCK_SEQPACKET, 0, device)) {
        expect(false, "Sockets");
        return;
    }
    std::thread panel(servePanel, app[1], eventfd(0, 0), device[1], openReplug);
    close(app[0]);
    panel.join();
    expect(true, "endet, wenn Resolve auflegt");
}

} // namespace

int main()
{
    testMapping();
    testKeysOnce();
    testRequests();
    testArgs();
    testLoop();
    testHangup();
    return failures ? 1 : 0;
}
