// Der AAC-Decoder aus der zweiten libavcodec (Hintergrund in aac.cpp).
#pragma once

// Die zweite libavcodec; nullptr, wenn sie fehlt oder abgeschaltet ist.
void *aacLibrary();
