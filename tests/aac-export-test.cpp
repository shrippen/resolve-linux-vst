// Test der Teile des AAC-Exports, die ohne Resolve laufen: welche Pfade das Export-Plugin für
// sich beansprucht (src/aac_export_path.h), die Umrechnung der Tonwerte (src/aac_export_pcm.h),
// die höchste Bitrate (src/aac_encoder.h) und das Ersetzen einer eingebundenen Funktion (replaceImport in src/patch.cpp).
#include "../src/aac_encoder.h"
#include "../src/aac_export_path.h"
#include "../src/aac_export_pcm.h"
#include "../src/patch.h"
#include "expect.h"

#include <string>
#include <unistd.h>

namespace {

void testPaths()
{
    expect(isPluginFolder("/opt/resolve/IOPlugins") && isPluginFolder("/opt/resolve/IOPlugins//"), "Ordner der Export-Plugins");
    expect(!isPluginFolder("/opt/resolve/MyIOPlugins") && !isPluginFolder("/opt/resolve/IOPlugins/a") && !isPluginFolder("/IOPlugins")
               && !isPluginFolder(""),
           "andere Ordner nicht");

    const std::string bundle = std::string("/opt/resolve/IOPlugins/") + kBundleName;
    expect(insideBundle(bundle) && insideBundle(bundle + "/Contents/Linux-x86-64/resolve_linux_vst_aac.dvcp"), "das eigene Bündel und sein Inhalt");
    expect(!insideBundle(bundle + "2") && !insideBundle("/opt/resolve/IOPlugins/aac_fdk_plugin.dvcp.bundle"), "fremde Bündel nicht");
    expect(!insideBundle(std::string("/home/x/") + kBundleName) && !insideBundle(kBundleName), "derselbe Name anderswo nicht");
}

void testPcm()
{
    const uint8_t half16[] = {0x00, 0x40}, low16[] = {0x00, 0x80};
    const uint8_t half24[] = {0x00, 0x00, 0xc0}, one24[] = {0x01, 0x00, 0x00};
    const uint8_t half32[] = {0x00, 0x00, 0x00, 0x40};
    expect(pcmToFloat(half16, 2, false) == 0.5f && pcmToFloat(low16, 2, false) == -1.0f, "16 Bit");
    expect(pcmToFloat(half24, 3, false) == -0.5f && pcmToFloat(one24, 3, false) == 1.0f / 8388608.0f, "24 Bit");
    expect(pcmToFloat(half32, 4, false) == 0.5f, "32 Bit ganzzahlig");
    const float value = -0.125f;
    expect(pcmToFloat(reinterpret_cast<const uint8_t *>(&value), 4, true) == value, "32 Bit Gleitkomma");
}

void testBitRate()
{
    expect(aacBitRate(256000, 48000, 2) == 256000 && aacBitRate(512000, 44100, 6) == 512000, "Bitrate wie gewünscht");
    expect(aacBitRate(512000, 48000, 1) == 288000, "Mono: höchstens 288 kbit/s bei 48 kHz");
}

int ownParent()
{
    return -7;
}

// Das Makefile bindet wie Resolve mit Sprungtabelle (kein -fno-plt).
void testReplaceImport()
{
    expect(getppid() != -7, "vorher das Original");
    expect(replaceImport("getppid", reinterpret_cast<void *>(&ownParent)), "Eintrag gefunden");
    expect(getppid() == -7, "danach der Ersatz");
    expect(!replaceImport("no_such_function", reinterpret_cast<void *>(&ownParent)), "fehlender Name: nichts geschieht");
}

} // namespace

int main()
{
    testPaths();
    testPcm();
    testBitRate();
    testReplaceImport();
    printf("%s\n", failures ? "FEHLGESCHLAGEN" : "alle Tests bestanden");
    return failures ? 1 : 0;
}
