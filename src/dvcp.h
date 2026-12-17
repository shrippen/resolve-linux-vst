// Schnittstelle von Resolves Export-Plugins (IO Encode Plugin SDK, /opt/resolve/Developer/
// CodecPlugin): die Nummern und Namen, die ein Ton-Encoder braucht. Der Host ruft das Plugin und
// das Plugin den Host über je eine Funktion (Nachricht, Argumente).
#pragma once

#include <cstddef>
#include <cstdint>

constexpr unsigned kDvcpVersion = 1;

enum DvcpStatus : int {
    kDvcpOk = 0,
    kDvcpMoreData = 1,
    kDvcpFail = -1,
    kDvcpBadVersion = -2,
    kDvcpBadParam = -3,
    kDvcpAlloc = -4,
    kDvcpNoCodec = -5,
    kDvcpUnsupported = -7,
};

enum DvcpMessage : unsigned {
    // beide Richtungen
    kDvcpCreate = 0x00000001,  // const uint8_t uuid[16], void **objekt
    kDvcpRetain = 0x00000002,  // void *objekt, int *zahl
    kDvcpRelease = 0x00000003, // void *objekt, int *zahl
    // an den Host
    kDvcpPropSet = 0x00020001,      // void *eigenschaften, const char *name, int art, const void *wert, int zahl
    kDvcpPropGet = 0x00020002,      // void *eigenschaften, const char *name, int *art, const void **wert, int *zahl
    kDvcpListAppend = 0x00030001,   // void *liste, void *eintrag
    kDvcpBufferResize = 0x00040001, // void *puffer, size_t
    kDvcpBufferLock = 0x00040002,   // void *puffer, uint8_t **daten, size_t *größe
    kDvcpBufferUnlock = 0x00040003, // void *puffer
    // an das Plugin
    kDvcpCodecSettings = 0x00000004, // const uint8_t uuid[16], void *werte, void *liste
    kDvcpStart = 0x10000001,
    kDvcpTerminate = 0x10000002,
    kDvcpListCodecs = 0x10000003,     // void *liste
    kDvcpListContainers = 0x10000004, // void *liste
    kDvcpGetInfo = 0x10000005,        // void *eigenschaften
    // an den Encoder (erstes Argument: sein Objekt)
    kDvcpCodecInit = 0x10010001,        // void *eigenschaften
    kDvcpCodecOpen = 0x10010002,        // void *puffer
    kDvcpCodecFlush = 0x10010003,       //
    kDvcpCodecSetCallback = 0x10010004, // void *empfänger
    kDvcpCodecData = 0x10010005,        // void *puffer (nullptr: Ende); auch an den Empfänger
    kDvcpCodecAccepts = 0x10010006,     // int64_t pts, uint8_t *ja
    kDvcpCodecNextPass = 0x10010007,    // uint8_t *ja
};

enum DvcpType : int { kDvcpUint8 = 2, kDvcpInt32 = 5, kDvcpUint32 = 6, kDvcpInt64 = 7, kDvcpString = 10 };

constexpr uint32_t kDvcpMediaAudio = 1;
constexpr uint32_t kDvcpEncode = 2;
constexpr uint32_t kDvcpSlider = 3;

constexpr uint8_t kDvcpPropertiesUuid[16] = {0x35, 0x97, 0x35, 0x26, 0x5C, 0x1B, 0x41, 0x77,
                                             0xAC, 0x79, 0xE5, 0xCA, 0x72, 0xE0, 0x80, 0xD3};
constexpr uint8_t kDvcpBufferUuid[16] = {0x54, 0xCF, 0xC0, 0x86, 0x5F, 0xE2, 0x11, 0xE7,
                                         0x8C, 0x3F, 0x9A, 0x21, 0x4C, 0xF0, 0x93, 0xAE};

using DvcpHandler = int (*)(unsigned message, ...);

#pragma pack(push, 1)
struct DvcpContext {
    unsigned version;
    DvcpHandler handle;
};
#pragma pack(pop)
static_assert(offsetof(DvcpContext, handle) == 4);
