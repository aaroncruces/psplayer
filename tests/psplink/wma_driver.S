/* Firmware 6.61 on the test PSP exports this Media Engine startup call.
 * The kernel helper is the only code linked to this driver import.
 * The PSP loader resolves the numeric identifier at load time. */
#include "pspimport.s"
IMPORT_START "sceMeCore_driver", 0x00010000
IMPORT_FUNC "sceMeCore_driver", 0x5DFF5C50, sceMeBootStart660
