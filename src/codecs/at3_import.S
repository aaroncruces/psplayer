/* Sony exposes the two packet calls on the PSP even though this SDK
 * only names the file interface. Import all four from one user library.
 * IDs match PPSSPP Core/HLE/sceAtrac.cpp's sceAtrac3plus export table. */
#include "pspimport.s"
IMPORT_START "sceAtrac3plus", 0x00010000
IMPORT_FUNC "sceAtrac3plus", 0x780F88D1, sceAtracGetAtracID
IMPORT_FUNC "sceAtrac3plus", 0x1575D64B, sceAtracLowLevelInitDecoder
IMPORT_FUNC "sceAtrac3plus", 0x0C116E1B, sceAtracLowLevelDecode
IMPORT_FUNC "sceAtrac3plus", 0x61EB33F5, sceAtracReleaseAtracID
