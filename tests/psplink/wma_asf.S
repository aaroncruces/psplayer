/* The ordinary test program uses these four functions from Sony's ASF
 * parser. Require the module at launch so a missing reader stops the
 * real PSP from starting this hardware test with unresolved calls.
 * The identifiers match LightMP3's libasfparser/sceAsfParser.S. */
#include "pspimport.s"
IMPORT_START "sceAsfParser", 0x00010000
IMPORT_FUNC "sceAsfParser", 0x2CB147F7, sceAsfGetFrameData
IMPORT_FUNC "sceAsfParser", 0x6B3AE857, sceAsfSeekTime
IMPORT_FUNC "sceAsfParser", 0x91B11F3A, sceAsfInitParser
IMPORT_FUNC "sceAsfParser", 0x95AD7B34, sceAsfCheckNeedMem
