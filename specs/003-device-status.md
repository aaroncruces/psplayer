# PSP controls and volume on Now Playing

The player keeps its output at 100%. Only the PSP controls the listening
level. The UI samples device status about ten times a second on Now Playing.
Changes request one frame even while the song is paused. The audio
thread does no extra work.

| Reading | Source | What the player shows |
| --- | --- | --- |
| Wired headphones | [Headphone jack query](https://pspdev.github.io/pspsdk/psphprm_8h.html) | Headphones when plugged in. Speakers when unplugged. A failed read leaves the label blank. |
| HOLD | [Controller sample](https://pspdev.github.io/pspsdk/group__Ctrl.html) | HOLD while the console switch is engaged. The remote's own lock is separate. |
| Volume | [System driver](https://pspdev.github.io/pspsdk/pspimpose__driver_8h.html) | The test player draws three pixels per step from 0 to 30. |
| Mute | Same driver | Muted replaces the bar. A zero volume setting can still read 0 when mute is off. |

The jack indicates a connected plug. The speaker label assumes ordinary
PSP-3000 playback without TV output. It cannot confirm that sound is audible.
HOLD detection here only displays status. Screen power management is separate.

## Why the separate test build exists

In the project SDK, `sceImposeGetParam` is in `libpspkernel`. The
[user interface to Impose](https://pspdev.github.io/pspsdk/pspimpose_8h.html)
does not expose that getter. Counting +/− presses would miss the starting
level and changes made outside the app. The regular player therefore omits
the bar when the reading is unavailable.

The optional PSPLink module has no main loop. PSPLink loads it into memory
for one test session. The player calls one function with no parameters and
receives an integer. The [export list](../tests/psplink/volume.exp) supplies
the module lifecycle entries and the single user-callable getter. The build
generates the matching import from this list. The module opens no files,
accepts no addresses, changes no settings and installs no persistent plugin.

## Emulator and hardware checks

Run `./pspdev.sh make all volume-preview volume-test`, then
[`bash tests/check-device-status.sh`](../tests/check-device-status.sh).
The test compares the indicator row of six screenshots. Three regular frames
show speakers without a volume value. The preview simulates muted speakers,
headphones at 18 and speakers at 30 with HOLD. Both runs play the piano
recording at full channel gain. No simulated reading establishes a hardware
result.

The hardware build for listening tests uses `PSP_APP_NAME=psplayer-volume` with
`./scripts/psplink-run.sh`. With a test album in `tmp/demo/`, the app
opens silently. The [launcher](001-development-tools/session-review.md#launch)
waits for the reader to load before starting the player. Check +/−, mute,
the headphone jack and HOLD. Release HOLD before pressing START. A PSPLink
reset unloads the reader. Keep the normal launcher for regular development.

The USB button test uses `psplayer-usb.prx`. Like the normal EBOOT, it
has no volume import and hides the bar. Use `psplayer-volume.prx` with
the reader and physical buttons when checking playback with the real
system level. For a [listening run](003-playback-tests.md#decoder-retest-on-psp-3000),
skip PSPLink screenshots until Finished.

### Results

- PPSSPP passed all six indicator checks and the separate folder playback
  test. Two earlier debugger timeouts cleared on retry.
- A host check with simulated driver responses covered all 31 steps, mute,
  invalid flags, negative errors and a step above the maximum.
- The PSP-3000 loaded both test modules. On the silent Ready screen,
  the first framebuffer capture showed Speakers and a full bar at 30.
  This value describes that Ready screen only. It does not establish the
  setting used for the earlier listening test.
- After reconnecting, the hardware showed 90 blue pixels at step 30 and
  84 at step 28. The listener confirmed changes from both volume buttons,
  the HOLD switch and the Headphones label on inserting wired headphones.
- The listener confirmed the mute indication after a long press of ♪.
  To repeat the test, release HOLD and hold ♪ for over one second.
  A short press clears mute. Mute status can update independently of
  the [audio worker stall](003-playback-tests.md#psp-3000-listening-check).
  See the [PSP-3000 Quick Reference, page 9](https://videogameconsolelibrary.com/images/handhelds/manuals/08_sony-psp-3000.pdf#page=9).

## Function review

### [`psp_status_read`](../src/lib/psp_status.c#L22)

The UI already reads the controller. Passing the complete mask reuses that
sample and lets the switch stay visible until released. The compiler includes
the volume import only in the hardware test variant. The regular build can
still report a plug or HOLD without the helper.

<details>
<summary>Read the full function</summary>

```c
PspStatus psp_status_read(unsigned int buttons) {
    /* The jack reports a connected plug, not whether audio is playing.
     * Preserve an error so the UI can omit an uncertain output label. */
    PspStatus status;
    status.headphones = sceHprmIsHeadphoneExist();
    /* A switch stays active across frames. A rising edge alone would
     * make HOLD vanish on the next sample. */
    status.hold = (buttons & PSP_CTRL_HOLD) != 0;
#ifdef PSPLAYER_VOLUME_READER
    /* Only the test player has a matching reader loaded by PSPLink. */
    status.volume = psplayer_system_volume();
#else
    /* The fixed channel gain tells us nothing about system volume. */
    status.volume = PSP_VOLUME_UNKNOWN;
#endif
    /* Copy all three small integers back to the caller. */
    return status;
}
```

</details>

### [`now_playing_poll`](../src/screens/now_playing.c#L37)

The first call samples immediately. Five UI updates separate subsequent
reads. These updates still run while the display is idle. A changed field
requests one presentation. An unchanged reading causes no extra draw.

<details>
<summary>Read the full function</summary>

```c
int now_playing_poll(unsigned int buttons) {
    /* Zero on first entry samples immediately. Skipping five more updates
     * gives roughly ten reads per second at 60 frames per second. */
    static int skip;
    if (skip > 0) {
        --skip;
        return 0;
    }
    skip = 5;

    /* Compare fields explicitly. Padding bytes in a C struct may be
     * unspecified even when all three integers match. */
    PspStatus next = psp_status_read(buttons);
    if (next.headphones == device.headphones && next.hold == device.hold &&
        next.volume == device.volume) return 0;

    /* Keep this reading for every draw until the next hardware change. */
    device = next;
    return 1;
}
```

</details>

### [`draw_device_status`](../src/screens/now_playing.c#L151)

The left edge of the bar is x = 362. Step 18 paints 54 blue pixels and
leaves 36 gray. The maximum is 90 pixels. Checking the value before scaling
prevents a driver error from becoming a negative rectangle width.

<details>
<summary>Read the full function</summary>

```c
static void draw_device_status(void) {
    /* A disconnected wired jack normally means the built-in speakers.
     * Leave unknown readings blank. HOLD is visible only while engaged. */
    if (device.headphones == 1) framebuffer_text(208, 205, "Headphones", GRAY);
    else if (device.headphones == 0) framebuffer_text(208, 205, "Speakers", GRAY);
    if (device.hold) framebuffer_text(291, 205, "HOLD", BLUE);

    /* Mute is a system flag, distinct from a volume setting of zero.
     * Neither mute nor a missing reading should draw a misleading level. */
    if (device.volume == PSP_VOLUME_MUTED) {
        framebuffer_text(423, 205, "Muted", BLUE);
        return;
    }
    if (device.volume < 0 || device.volume > PSP_VOLUME_STEPS) return;

    /* Each of the 30 steps fills three pixels. Two digits and a trailing
     * zero fit in the local label. The screen uses the PSP's native scale. */
    char level[3];
    snprintf(level, sizeof(level), "%2d", device.volume);
    framebuffer_text(336, 205, "Vol", GRAY);
    framebuffer_fill_rect(362, 206, PSP_VOLUME_STEPS * 3, 5, 0xffe7e4e1);
    framebuffer_fill_rect(362, 206, device.volume * 3, 5, BLUE);
    framebuffer_text(456, 205, level, INK);
}
```

</details>

### [`module_start`](../tests/psplink/volume_reader.c#L23)

The PSP loader calls this once. Returning zero leaves the module available
to the test player. The reader does no work between calls.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    /* The loader requires both parameters. No setup or worker is needed. */
    (void)args;
    (void)argp;
    return 0;
}
```

</details>

### [`module_stop`](../tests/psplink/volume_reader.c#L36)

The matching stop entry completes immediately. The module has no audio
channel to release and no worker to join.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    /* The module owns no buffers, handles or background threads. */
    (void)args;
    (void)argp;
    return 0;
}
```

</details>

### [`psplayer_system_volume`](../tests/psplink/volume_reader.c#L47)

Two fixed queries suffice. Checking mute first avoids presenting a stored
level as audible. The UI receives a small integer and handles unavailable
data by hiding the meter. Neither call sets the system volume.

<details>
<summary>Read the full function</summary>

```c
int psplayer_system_volume(void) {
    /* Mute takes priority over the saved volume. Reject errors and
     * unexpected flag values without issuing another driver call. */
    int muted = sceImposeGetParam(PSP_IMPOSE_MUTE);
    if (muted == 1) return PSP_VOLUME_MUTED;
    if (muted != 0) return PSP_VOLUME_UNKNOWN;

    /* Only a known, unmuted level can determine the bar's pixel width. */
    int level = sceImposeGetParam(PSP_IMPOSE_MAIN_VOLUME);
    if (level < 0 || level > PSP_VOLUME_STEPS) return PSP_VOLUME_UNKNOWN;
    return level;
}
```

</details>

### [`__wrap_psp_status_read`](../tests/psplink/status_preview.c#L16)

The preview links this function in place of the normal status query. A
change of playback state drives repeatable examples even when the emulator
has no physical headphone jack. This substitution applies only to the preview.

<details>
<summary>Read the full function</summary>

```c
PspStatus __wrap_psp_status_read(unsigned int buttons) {
    /* Select each example by the state observed by the UI thread. */
    (void)buttons;
    PlaybackState state = mp3_state();
    /* The piano frame uses a partial bar with the headphones plugged in. */
    if (state == PLAYBACK_PLAYING) return (PspStatus){1, 0, 18};
    /* The last frame exercises the maximum width and a held switch. */
    if (state == PLAYBACK_FINISHED) return (PspStatus){0, 1, PSP_VOLUME_STEPS};
    /* Ready and intermediate states show a muted speaker output. */
    return (PspStatus){0, 0, PSP_VOLUME_MUTED};
}
```

</details>
