# Prototype navigation walkthrough

This is a historical record of the original Home and Files prototype.
For the current MP3 tests, use the [playback test walkthrough](../003-playback-tests.md).

This review captures the two functions from the initial
[navigation test](../../tests/ppsspp-navigation.mjs). The test drives a
private PPSSPP instance. A separate command handles the optional physical
PSP button presses.

## Sending one debugger request

[`request`](../../tests/ppsspp-navigation.mjs#L20) registers a listener
before sending so it can catch even an immediate reply. PPSSPP also sends
unsolicited events. We send one command at a time and wait for the matching
event or an error. The timeout prevents a missing reply from blocking the test.

```js
async function request(event, fields = {}) {
    const messages = on(socket, 'message', { signal: AbortSignal.timeout(3000) });
    socket.send(JSON.stringify({ event, ...fields }));
    for await (const [message] of messages) {
        const reply = JSON.parse(message.data);
        if (reply.event === 'error') throw new Error(reply.message);
        if (reply.event === event) return reply;
    }
}
```

## Reading a stable screen

[`capture`](../../tests/ppsspp-navigation.mjs#L83) reads the prototype's two
framebuffers. Each row stores 512 pixels, of which 480 are visible. Each pixel
uses four bytes. The emulator can pause while the CPU is drawing part of the
menu, so we compare both buffers across successive samples and accept a stable
frame. The screenshot crops the 32 padding pixels on the right.

```js
const size = 512 * 272 * 4;
async function capture(name, expected) {
    let previous = [];
    for (let attempt = 0; attempt < 10; attempt++) {
        await delay(100);
        await request('cpu.stepping');
        const reply = await request('memory.read', { address: 0x04000000, size: size * 2 });
        await request('cpu.resume');
        const pixels = Buffer.from(reply.base64, 'base64');
        assert.equal(pixels.length, size * 2);
        const frames = [pixels.subarray(0, size), pixels.subarray(size)];
        for (const frame of frames) {
            if (!previous.some(old => old.equals(frame))) continue;
            const digest = createHash('sha256').update(frame).digest('hex');
            if (expected && digest !== expected && attempt < 9) continue;
            execFileSync('magick', ['-size', '512x272', '-depth', '8', 'rgba:-',
                '-crop', '480x272+0+0', '+repage', process.argv[2] + '/' + name + '.png'],
                { input: frame });
            if (expected) assert.equal(digest, expected, 'Unexpected screen: ' + name);
            return digest;
        }
        previous = frames;
    }
    throw new Error('No stable frame for ' + name);
}
```

## Checking the interaction

The test remembers the opening Home frame, holds Cross until it sees the
known FILE label, then holds Circle until Home matches the original frame.
Each button is released in a `finally` block. A new theme can change Home.
An intentional redesign of Files requires a new reference. This test cannot
tell whether Home used the intended theme, so asset checks remain separate.

## Trying the physical controls

The optional [session startup](../../scripts/psplink-session.py) requests
RemoteJoy and checks the PSPLink log before starting the prototype. The
[button sender](../../scripts/psplink-button.py) uses the selected button's
bit mask for both events. A press sets that bit and the matching release
clears it. PSPLink transports the events over USB. Confirm the resulting
screen on the PSP because sending bytes to the host bridge cannot prove the
device acted on the input.

## Preventing partial frames on the PSP-3000

The physical Cross button switched to Files. One PSPLink capture of that
screen had 3,506 pixels different from PPSSPP. Only the lower half of
the letters was visible. Other captures showed the entire word. The
emulator test accepts a stable frame from either buffer and can therefore
pass even if the LCD is reading a buffer during a redraw.

The original CPU version of [`framebuffer_swap_buffers`](../functions/framebuffer.md#framebuffer_swap_buffers)
ran after `render_current_screen` in the main loop. The PSP reads a frame
one row at a time. Vertical blank is the interval between frames.
`PSP_DISPLAY_SETBUF_NEXTFRAME` schedules a change for the next vertical
blank. Waiting first left the change pending when the renderer started
clearing the previous display buffer.

```c
void framebuffer_swap_buffers(void) {
	unsigned int *nextDrawFramebuffer;

	/* Queue the finished frame for the next vertical blank. */
	sceDisplaySetFrameBuf(
		drawFramebuffer,
		PSP_FRAMEBUFFER_WIDTH,
		PSP_DISPLAY_PIXEL_FORMAT_8888,
		PSP_DISPLAY_SETBUF_NEXTFRAME
	);

	/* The LCD still reads the old buffer until the queued change takes effect. */
	sceDisplayWaitVblankStart();

	/* Reuse the old display buffer as the next draw target. */
	nextDrawFramebuffer = displayFramebuffer;
	displayFramebuffer = drawFramebuffer;
	drawFramebuffer = nextDrawFramebuffer;
}
```

The order matters. Queue the completed frame, wait for the display to
switch, then exchange the two pointers. This moves no pixels. The next
call to `framebuffer_clear` can safely overwrite the old screen.

To retest, launch the built PRX through PSPLink, press Cross, and look
for a steady black `FILE` label on white. Take multiple `scrshot` captures
while the screen is stationary. Compare them with the PPSSPP Files
reference and check both buffer addresses in the shell output. Press
Circle to check the return to Home.

The rebuilt prototype passed the PPSSPP navigation test. On the PSP-3000
with PSPLink 3.2.1 and RemoteJoy omitted, all three Home captures, eight
Files captures and two return captures matched the emulator pixel for
pixel. The physical buttons worked and both screens appeared stable on
the LCD. A separate host simulation of the display calls failed on the
first swap with the original order and passed 120 swaps with the new order.
