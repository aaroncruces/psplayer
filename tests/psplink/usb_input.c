/**
 * @file
 * Optional controller input for the PSPLink test PRX. The linker redirects
 * only this executable's controller reads and exit calls to the wrappers.
 */
#include <pspctrl.h>
#include <psploadexec.h>

/* PSPLink channel 5 carries test input. The desktop sender connects to port
 * 10005 with the default bridge port. */
#define INPUT_CHANNEL 5
/* OR the supported button bits into a single mask. The trailing backslashes
 * continue this macro across physical lines. */
#define ALLOWED_BUTTONS (PSP_CTRL_SELECT | PSP_CTRL_START | PSP_CTRL_UP | \
    PSP_CTRL_RIGHT | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_LTRIGGER | \
    PSP_CTRL_RTRIGGER | PSP_CTRL_TRIANGLE | PSP_CTRL_CIRCLE | PSP_CTRL_CROSS | PSP_CTRL_SQUARE)

/* PSPLinkUSB usbhostfs/usbasync.h ABI. The driver owns the queue while
 * registered. Its storage must remain valid until we detach the channel. */
static struct AsyncEndpoint {
    unsigned char buffer[4096]; /* Ring storage in bytes. */
    int read_pos; /* Next byte the receiver will consume. */
    int write_pos; /* Next slot the driver will fill. */
    volatile int size; /* Pending bytes, updated by the driver. */
} endpoint;

/**
 * @brief Attach the test queue to the PSPLink USB driver.
 * @param channel Requested channel number, 5 for button tests.
 * @param queue Storage borrowed by the driver until unregistration.
 * @return Registered channel number or a negative error.
 */
extern int usbAsyncRegister(unsigned int channel, struct AsyncEndpoint *queue);
/**
 * @brief Detach the queue before the test program's storage disappears.
 * @param channel Number returned by a successful registration.
 * @return Driver status, ignored on the exit path.
 */
extern int usbAsyncUnregister(unsigned int channel);
/**
 * @brief Read pending bytes into a caller-owned buffer.
 * @param channel Registered channel number.
 * @param data Writable destination for up to length bytes.
 * @param length Requested byte count, one for a button tap.
 * @param timeout_us Wait interval in microseconds. The wrapper passes zero.
 * @return Bytes read or a negative error. Only one byte qualifies as a tap.
 */
extern int usbAsyncReadWithTimeout(unsigned int channel, unsigned char *data, int length, int timeout_us);
/**
 * @brief Send a receipt after merging a tap into a controller sample.
 * @param channel Registered channel number.
 * @param data Borrowed receipt bytes.
 * @param length Number of bytes to send.
 * @return Driver result, ignored because the tap has already been applied.
 */
extern int usbAsyncWrite(unsigned int channel, const void *data, int length);
/**
 * @brief Call the physical controller reader through the linker's real symbol.
 * @param pad Caller-owned array of controller samples.
 * @param count Number of sample slots requested.
 * @return Original sample count or SDK error passed through by the wrapper.
 */
extern int __real_sceCtrlReadBufferPositive(SceCtrlData *pad, int count);
/** @brief Enter the SDK exit routine without calling the wrapper again. */
extern void __real_sceKernelExitGame(void);

static int channel = -2; /* -2 before first read, -1 if channel is busy. */

/**
 * @brief Read physical controls and merge at most one allowed USB tap into
 *        the first sample. A receipt acknowledges the merge.
 * @param pad Caller buffer for count samples. Only a successful read can be
 *            modified.
 * @param count Number of controller samples requested.
 * @return Original SDK sample count or error, even when USB is unavailable.
 */
int __wrap_sceCtrlReadBufferPositive(SceCtrlData *pad, int count) {
    /* Preserve the physical read result. The -2 sentinel limits
     * registration to the initial read, even when the channel is busy. */
    int samples = __real_sceCtrlReadBufferPositive(pad, count);
    if (channel == -2) {
        channel = usbAsyncRegister(INPUT_CHANNEL, &endpoint);
    }
    /* A failed read gives us no sample to edit. An unavailable or empty USB
     * queue also leaves the physical result untouched. */
    if (samples <= 0 || channel < 0 || endpoint.size == 0) {
        return samples;
    }

    /* One byte per tap avoids partial packets and stuck buttons on disconnect. */
    unsigned char tap;
    /* Only a complete byte with high nibble A is a tap. Its low nibble
     * specifies the bit position, so 0xAE selects bit 14 for Cross. */
    if (usbAsyncReadWithTimeout(channel, &tap, 1, 0) == 1 && (tap & 0xf0) == 0xa0) {
        unsigned int button = 1u << (tap & 0x0f);
        /* Ignore unlisted bits. OR preserves any buttons held on the
         * device. */
        if (button & ALLOWED_BUTTONS) {
            pad[0].Buttons |= button;
            /* Set bit 4 to turn the A request into a B receipt for the same
             * button. */
            unsigned char receipt = tap | 0x10;
            usbAsyncWrite(channel, &receipt, 1);
        }
    }
    /* The caller expects a count of controller samples, unchanged by a tap. */
    return samples;
}

/**
 * @brief Detach the test channel if registered before calling the real PSP
 *        exit routine.
 */
void __wrap_sceKernelExitGame(void) {
    /* Negative values mean we own no channel. Always proceed to the real
     * exit routine, even if USB registration failed. */
    if (channel >= 0) {
        usbAsyncUnregister(channel);
    }
    __real_sceKernelExitGame();
}
