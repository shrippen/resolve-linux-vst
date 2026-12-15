// Aufruf von REDs Dekodierfunktion: jeder der neun Werte kommt an seiner Stelle an.
#include "expect.h"
#include <cstdio>

#include "nraw_watch.h"

namespace {

char gCtx, gHandle, gA3, gCodestream;
uint16_t gDst[1];

// Nachgebaute Funktion von RED: prüft jeden Wert gegen seinen eigenen, unterscheidbaren Wert.
int fakeRed(void *ctx, void *handle, void *a3, size_t size, const uint8_t *codestream, size_t dstBytes,
            uint16_t *dst, long a8, long a9)
{
    int wrong = 0;
    wrong += ctx != &gCtx;
    wrong += handle != &gHandle;
    wrong += a3 != &gA3;
    wrong += size != 4u;
    wrong += codestream != reinterpret_cast<const uint8_t *>(&gCodestream);
    wrong += dstBytes != 5u;
    wrong += dst != gDst;
    wrong += a8 != 8;
    wrong += a9 != 9;
    return wrong;
}

} // namespace

int main()
{
    const RedCall call{&gCtx, &gHandle, &gA3, 4, reinterpret_cast<const uint8_t *>(&gCodestream), 5, gDst, 8, 9};
    expect(callRed(fakeRed, call) == 0, "neun Werte an ihrer Stelle");

    RedCall swapped = call;
    swapped.a8 = 9;
    swapped.a9 = 8;
    expect(callRed(fakeRed, swapped) == 2, "vertauschte a8, a9 fallen auf");

    return failures ? 1 : 0;
}
