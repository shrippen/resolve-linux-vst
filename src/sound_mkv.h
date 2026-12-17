// Ton in MKV/WebM (sound_mkv.cpp).
#pragma once

#include "sites.h"

// Passt Resolves MKV-Leser im Speicher an. Vorher müssen die FourCCs aus sound_rule.h in Resolves
// Codec-Tabelle stehen (patchResolve in aac_mov.cpp, das auch aufruft).
void patchMkvSound(const CodeImage &code);
