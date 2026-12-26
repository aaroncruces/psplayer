# PSP controls and volume on Now Playing

The player keeps its output at 100%. Only the PSP controls the listening
level. The UI samples device status about ten times a second on Now Playing.
Changes request one frame even while the song is paused. The audio
thread does no extra work.

| Reading | Source | What the player shows |
| --- | --- | --- |
| Wired headphones | [Headphone jack query](https://pspdev.github.io/pspsdk/psphprm_8h.html) | Headphones when plugged in. Speakers when unplugged. A failed read leaves the label blank. |
| HOLD | [Controller sample](https://pspdev.github.io/pspsdk/group__Ctrl.html) | HOLD while the console switch is engaged. The remote's own lock is separate. |
| Volume | [System driver](https://pspdev.github.io/pspsdk/pspimpose__driver_8h.html) | Classic draws two pixels per step from 0 to 30. |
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
the headphone jack and HOLD. Release HOLD before pressing SELECT. A PSPLink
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

### [`psp_status_read`](../src/lib/psp_status.c#L34)

The system reads the headphone jack directly. The [input reader](functions/controls.md#controls_read)
already checked the HOLD switch for this turn. Reusing that value lets
the status display update without reading the controller twice. The
volume build also asks the system for its current listening level.

<details>
<summary>Read the full function</summary>

```c
PspStatus psp_status_read(int hold) {
    /* The jack reports a connected plug, not whether audio is playing.
     * Preserve an error so the main thread can omit an uncertain output label. */
    PspStatus status;
    status.headphones = sceHprmIsHeadphoneExist();
    /* The switch stays visible even on a turn with no new press. */
    status.hold = hold;
#ifdef PSPLAYER_VOLUME_READER
    /* The build script defines PSPLAYER_VOLUME_READER for the player
     * linked to the separate PSPLink reader. Only that build can ask
     * whether the system is muted and which level is saved. */
    status.volume = psplayer_system_volume();
#else
    /* The player sends sound at full strength even when the listener
     * turns the speakers down. We cannot infer the saved system setting
     * from the samples, so leave the volume display blank here. */
    status.volume = PSP_VOLUME_UNKNOWN;
#endif
    /* Copy all three small integers back to the caller. */
    return status;
}
```

</details>

### [`now_playing_poll`](../src/screens/now_playing.c#L53)

These values can change without any of the navigation buttons going down. We
check right away, then skip five calls and check on the sixth. At about 60
calls per second that gives about ten checks per second. If all readings are
the same we keep the old picture.

<details>
<summary>Read the full function</summary>

```c
int now_playing_poll(int hold) {
    /* A static variable remembers its value between calls. C starts skip
     * at zero so we read the PSP immediately the first time. */
    static int skip;
    /* While skip is positive, subtract one and leave the screen alone.
     * After five such visits it reaches zero and the next call reads the
     * hardware again. */
    if (skip > 0) {
        --skip;
        return 0;
    }
    skip = 5;

    /* Compare the actual numbers below. The compiler may leave unused
     * bytes between fields in a struct, so comparing every byte could
     * find a difference the listener cannot see. */
    PspStatus next = psp_status_read(hold);
    /* All three fields must match to reuse the old frame. A change to any
     * one of them falls through to the assignment. */
    if (next.headphones == device.headphones && next.hold == device.hold &&
        next.volume == device.volume) return 0;

    /* Keep this reading for every draw until the next hardware change. */
    device = next;
    /* The display now has new data. Return one so main schedules a single
     * redraw. */
    return 1;
}
```

</details>

### [`draw_device_status`](../src/screens/now_playing.c#L231)

Think of a PSP muted at volume 15. The saved number is still 15, but drawing
a half-full bar would hide the reason you hear nothing. We show Muted
instead. A level of zero and an unavailable reading have their own outcomes,
an empty meter and no meter.

The speaker and headphone symbols share a center at (216, 209). A
separate padlock lets the listener see HOLD with either output. The
60-pixel meter leaves room for both symbols and their labels. Volume
15 fills 30 pixels. This changes only the display.

<details>
<summary>Read the full function</summary>

```c
static void draw_device_status(void) {
    /* Read across the strip at y = 209. Coordinates are horizontal
     * centers for icons and left edges for text or bars.
     *
     *   216  230          312  323   364  390           450  456
     *    |    |            |    |     |    [60 pixels    )    |
     *   jack Headphones   lock HOLD  Vol   [blue  | gray )   15
     *                                    or mute + Muted
     *
     * At step 15, blue stops just before x = 420. At step zero
     * the empty meter is still meaningful. Unknown volume hides it. */
    /* A disconnected wired jack normally means the built-in speakers.
     * Leave unknown readings blank. HOLD is visible only while engaged. */
    if (device.headphones == 1) {
        framebuffer_icon(ICON_HEADPHONES, 216, 209);
        framebuffer_text(230, 205, "Headphones", GRAY);
    }
    /* Only a confirmed disconnected jack implies speakers. An error code
     * must leave both labels absent. */
    else if (device.headphones == 0) {
        framebuffer_icon(ICON_SPEAKER, 216, 209);
        framebuffer_text(230, 205, "Speakers", GRAY);
    }
    /* HOLD can accompany either output device. Test it independently of
     * the jack label. */
    if (device.hold) {
        framebuffer_icon(ICON_LOCK, 312, 209);
        framebuffer_text(323, 205, "HOLD", BLUE);
    }

    /* Mute is a system flag, distinct from a volume setting of zero.
     * Neither mute nor a missing reading should draw a misleading level. */
    if (device.volume == PSP_VOLUME_MUTED) {
        framebuffer_icon(ICON_MUTE, 410, 209);
        framebuffer_text(423, 205, "Muted", BLUE);
        /* Muted already describes the output. Leave before the numeric
         * meter can overwrite that message. */
        return;
    }
    /* Reject an unknown or out-of-range reading before scaling it into a
     * width. */
    if (device.volume < 0 || device.volume > PSP_VOLUME_STEPS) return;

    /* Use two pixels per volume step so the lock and output name fit
     * together. At 15, half the 60-pixel bar is blue. %2d reserves
     * two digits and the final zero needs one more byte. */
    char level[3];
    snprintf(level, sizeof(level), "%2d", device.volume);
    framebuffer_text(364, 205, "Vol", GRAY);
    framebuffer_fill_rect(390, 206, PSP_VOLUME_STEPS * 2, 5, 0xffe7e4e1);
    framebuffer_fill_rect(390, 206, device.volume * 2, 5, BLUE);
    framebuffer_text(456, 205, level, INK);
}
```

</details>

### [`module_start`](../tests/psplink/volume_reader.c#L34)

The PSP expects a standard entry point when it loads this module. We have no
files to open or settings to change. Returning zero makes the reader
available. The first actual reading waits until the screen asks for it.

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

### [`module_stop`](../tests/psplink/volume_reader.c#L52)

Reading a value takes one direct call. No background thread or audio channel
is left running between calls, so there is nothing to close when the test
module goes away.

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

### [`psplayer_system_volume`](../tests/psplink/volume_reader.c#L69)

The system can remember level 25 while muted. Asking for mute first avoids
drawing a nearly full bar while the listener hears silence. If the first
answer is unclear, report Unknown. Only a confirmed unmuted state makes the
level useful.

<details>
<summary>Read the full function</summary>

```c
int psplayer_system_volume(void) {
    /* Mute takes priority over the saved volume. Reject errors and
     * unexpected flag values without issuing another driver call. */
    int muted = sceImposeGetParam(PSP_IMPOSE_MUTE);
    /* A saved level is irrelevant while muted. Return the dedicated label
     * immediately. */
    if (muted == 1) return PSP_VOLUME_MUTED;
    /* Only exactly zero means unmuted here. An error or unknown flag
     * cannot justify displaying a numeric level. */
    if (muted != 0) return PSP_VOLUME_UNKNOWN;

    /* Only a known, unmuted level can determine the bar's pixel width. */
    int level = sceImposeGetParam(PSP_IMPOSE_MAIN_VOLUME);
    /* A valid meter spans zero through the maximum inclusive. Never turn a
     * negative driver result into a bar width. */
    if (level < 0 || level > PSP_VOLUME_STEPS) return PSP_VOLUME_UNKNOWN;
    /* The returned integer is the system step. The application's audio
     * channel stays at full gain. */
    return level;
}
```

</details>

### [`__wrap_psp_status_read`](../tests/psplink/status_preview.c#L29)

The three numbers in each PspStatus are the headphone reading, HOLD and
volume, in that order. A playing song gives us a partly filled bar. At the
end we can see whether the bar reaches its full width and whether HOLD
appears. The default case checks the distinct Muted label.

<details>
<summary>Read the full function</summary>

```c
PspStatus __wrap_psp_status_read(int hold) {
    /* Select each example by the state observed by the main thread. */
    (void)hold;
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
