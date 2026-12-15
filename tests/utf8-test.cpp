// Test von encodeUtf8 (src/utf8.h): je Länge das kleinste und größte Zeichen. Läuft ohne Resolve.
#include "../src/utf8.h"
#include "expect.h"

#include <cstring>

namespace {

void check(uint32_t c, const char *want, const char *what)
{
    char b[kUtf8Max];
    const size_t n = encodeUtf8(c, b);
    expect(n == strlen(want) && memcmp(b, want, n) == 0, what);
}

} // namespace

int main()
{
    check('A', "A", "ASCII");
    check(0x7F, "\x7F", "größtes mit 1 Byte");
    check(0x80, "\xC2\x80", "kleinstes mit 2 Byte");
    check(0x7FF, "\xDF\xBF", "größtes mit 2 Byte");
    check(0x800, "\xE0\xA0\x80", "kleinstes mit 3 Byte");
    check(0xFFFF, "\xEF\xBF\xBF", "größtes mit 3 Byte");
    check(0x10000, "\xF0\x90\x80\x80", "kleinstes mit 4 Byte");
    check(0x10FFFF, "\xF4\x8F\xBF\xBF", "größtes mit 4 Byte");
    check(0x1F3B5, "\xF0\x9F\x8E\xB5", "Note, 4 Byte");
    return failures ? 1 : 0;
}
