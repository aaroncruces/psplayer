/* Public USBHostFS user imports from PSPLinkUSB's libusbhostfs/USBHostFS.S.
 * The SDK provides the import macros but does not bundle libusbhostfs. */
#include "pspimport.s"
/* Begin the import table for the library exported by PSPLink. */
IMPORT_START "USBHostFS", 0x40090000
/* Each IMPORT_FUNC pairs the driver's numeric function identifier with
 * the local C symbol used by usb_input.c. Keep the identifier and symbol
 * together so the loader resolves each call to the intended operation. */
IMPORT_FUNC "USBHostFS", 0x75246D41, usbAsyncRegister
IMPORT_FUNC "USBHostFS", 0x587DDEDA, usbAsyncUnregister
IMPORT_FUNC "USBHostFS", 0xE4C00162, usbAsyncReadWithTimeout
IMPORT_FUNC "USBHostFS", 0x5D1F19A0, usbAsyncWrite
