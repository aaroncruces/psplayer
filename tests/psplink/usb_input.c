/**
 * @file usb_input.c
 * @brief Make a button sent by the computer reach the same code as a real
 *        PSP press.
 *
 * A desktop test may want to press Circle and check which screen appears. In
 * this test build the linker directs the player's controller call through
 * the wrapper below. A wrapper runs a little extra code around the normal
 * function. It reads the real buttons first, then adds one requested press
 * to that reading.
 *
 * The computer gets a reply only once the press is in a controller reading.
 * That reply means the input arrived. A screenshot or another observation
 * must still show whether the player responded correctly. The normal player
 * has no USB input wrapper.
 */
#include <pspctrl.h>
#include <psploadexec.h>

/* PSPLink channel 5 carries test input. The desktop sender connects to port
 * 10005 with the default bridge port. */
#define INPUT_CHANNEL 5
/* Each allowed button has its own bit. The vertical bars combine them
 * into one number so the check below can tell whether a request is
 * allowed. A backslash at the end of a line continues the same
 * definition. */
#define ALLOWED_BUTTONS (PSP_CTRL_SELECT | PSP_CTRL_START | PSP_CTRL_UP | \
    PSP_CTRL_RIGHT | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_LTRIGGER | \
    PSP_CTRL_RTRIGGER | PSP_CTRL_TRIANGLE | PSP_CTRL_CIRCLE | PSP_CTRL_CROSS | PSP_CTRL_SQUARE)

/* This structure must have the same fields in the same order as the
 * PSPLink driver expects. Incoming bytes wait in buffer. When we reach
 * the end of that array, new bytes can use the space at the beginning
 * again. Keep the structure alive until the channel closes. */
static struct AsyncEndpoint {
    unsigned char buffer[4096]; /* Ring storage in bytes. */
    int read_pos; /* Next byte the receiver will use this count to check that we supplied audio. */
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
 * @brief Add one valid test press to the controller reading without losing
 *        real buttons.
 *
 * For example, the computer sends 0xAE for Cross. The A at the front marks a
 * request, and E is hexadecimal for 14. Shifting a single 1 left by 14
 * places selects the Cross bit. If that bit is allowed, turn it on for this
 * reading and send 0xBE back to acknowledge it.
 *
 * The next reading comes from the real controller again. A single test press
 * therefore releases on its own unless the listener is holding the physical
 * button.
 *
 * @param pad Caller buffer for count samples. Only a successful read can be
 *            modified.
 * @param count Number of controller samples requested.
 * @return Original SDK sample count or error, even when USB is unavailable.
 */
int __wrap_sceCtrlReadBufferPositive(SceCtrlData *pad, int count) {
    /* Ask the real PSP controller for its readings first. samples counts
     * how many it returned. We must give that same number back because we
     * edit a reading in place rather than adding another one. */
    int samples = __real_sceCtrlReadBufferPositive(pad, count);
    /* Register on the first read only. The value -2 changes even if
     * registration fails, keeping later controller polls inexpensive. */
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
    /* Request one byte with a timeout of zero so an empty connection
     * cannot freeze the buttons. The mask 0xf0 keeps the upper four bits.
     * Accept only the A pattern there. The second mask 0x0f keeps the
     * lower four bits for the button number. */
    if (usbAsyncReadWithTimeout(channel, &tap, 1, 0) == 1 && (tap & 0xf0) == 0xa0) {
        unsigned int button = 1u << (tap & 0x0f);
        /* Check the requested bit against the buttons allowed above. The
         * operation |= turns on the new bit while preserving every button
         * already held on the PSP. */
        if (button & ALLOWED_BUTTONS) {
            pad[0].Buttons |= button;
            /* Turning on bit 4 changes A to B and leaves the button
             * number untouched. The computer can match the answer to the
             * button it asked for. */
            unsigned char receipt = tap | 0x10;
            usbAsyncWrite(channel, &receipt, 1);
        }
    }
    /* The caller expects a count of controller samples, unchanged by a tap. */
    return samples;
}

/**
 * @brief Stop accepting USB presses before leaving the test player.
 *
 * The PSPLink driver has the address of the test program's input storage.
 * Tell it to stop using that address before the program goes away. Then call
 * the ordinary exit function, even if we could never open the test channel.
 */
void __wrap_sceKernelExitGame(void) {
    /* Negative values mean we own no channel. Always proceed to the real
     * exit routine, even if USB registration failed. */
    if (channel >= 0) {
        usbAsyncUnregister(channel);
    }
    __real_sceKernelExitGame();
}
