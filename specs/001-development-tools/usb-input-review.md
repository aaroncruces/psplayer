# USB input on the PSP-3000

The [USB test target](../../makefile#L56) builds `tmp/psplayer-usb.prx`
from the same player objects as the regular PRX. It adds two C functions
and the [USBHostFS imports](../../tests/psplink/usb_host.S) only at link
time. Nothing needs to be installed on the Memory Stick beyond PSPLink.

The linker option `--wrap` sends calls to a function named `__wrap_`
followed by the original SDK name. Calling the corresponding `__real_`
function reaches the actual SDK implementation. These names follow the
linker's naming convention. The normal build goes straight to the SDK.

## 1. Read the physical controller and add one tap

[`__wrap_sceCtrlReadBufferPositive`](../../tests/psplink/usb_input.c#L102)
runs when the main loop asks for a controller sample. The first call
registers a 4 KiB queue on PSPLink channel 5. If another client owns the
channel, physical input still works. The driver updates the queue size,
so the C declaration uses `volatile` to read the current value.


For example, the computer sends 0xAE for Cross. The A at the front marks a
request, and E is hexadecimal for 14. Shifting a single 1 left by 14 places
selects the Cross bit. If that bit is allowed, turn it on for this reading
and send 0xBE back to acknowledge it.

The next reading comes from the real controller again. A single test press
therefore releases on its own unless the listener is holding the physical
button.

```c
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
```

The [Python sender](../../scripts/psplink-button.py) sends one byte on
local port 10005. Its low four bits specify a button position. For Cross,
the byte is `0xAE`. The position is 14, so `1u << 14` gives the PSP
Cross mask `0x4000`. The operator `|=` adds that bit while preserving
buttons already pressed on the console. The next read starts from fresh
physical input, so there is no separate USB release to lose.

The receipt for Cross is `0xBE`. Circle uses `0xAD` and `0xBD`. The
receipt confirms that the sample includes the button. The screen code
decides what that button does after the wrapper returns. A missing or
incorrect receipt makes the task fail. The sender never retries a tap.

## 2. Release the USB channel on exit

[`__wrap_sceKernelExitGame`](../../tests/psplink/usb_input.c#L149)
handles the final exit call from the main loop. The PSP callback only
sets the flag that tells the loop to shut down.
The queue lives in the test program's memory. Detaching it before exit
keeps the driver from referring to that storage once the program ends.


The PSPLink driver has the address of the test program's input storage. Tell
it to stop using that address before the program goes away. Then call the
ordinary exit function, even if we could never open the test channel.

```c
void __wrap_sceKernelExitGame(void) {
    /* Negative values mean we own no channel. Always proceed to the real
     * exit routine, even if USB registration failed. */
    if (channel >= 0) {
        usbAsyncUnregister(channel);
    }
    __real_sceKernelExitGame();
}
```

## Checks

Run `python3 -B -m unittest discover -s tests` to test the VS Code sender
without a device. The simulated socket covers all 12 picker options, a
closed connection, an echoed request, a wrong receipt and a timeout.

On a PSP-3000 running PSPLink 3.2.1, the test build acknowledged Cross
and Circle. PSPLink screenshots of Files and Home each differed by zero
pixels from their PPSSPP references. A fresh USB build matched the PRX
on the device. The regular PRX and EBOOT checksums stayed unchanged.

The physical test used the shell commands behind the tasks. Launch and
reload were checked separately with simulated PSPLink processes. Full
VS Code testing on both Nix machines remains open.
