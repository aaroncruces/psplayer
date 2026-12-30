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
## Listening with HOLD

Slide HOLD down on any tab. Player commands stop immediately. The picture
dims after 30 ms of steady lock readings. Returning the switch to the middle
for 60 ms restores the picture on the next qualifying controller reading.
Unlock after five seconds to return to the same tab at normal brightness.
Leave the switch down for ten seconds and the screen goes black. A song
can finish and the next one can start without turning the display on.

```mermaid
stateDiagram-v2
    [*] --> Open
    Open --> Dim: HOLD down for 30 ms
    Dim --> Open: Open for 60 ms
    Dim --> Dark: 10 seconds elapsed
    Dark --> Open: Open for 60 ms
```

[Input](functions/controls.md#controls_read) blocks all app commands,
including SELECT. The [timer](functions/controls.md#controls_hold_phase)
uses system time even when paused. The [main loop](003-now-playing.md#main)
draws one black frame, then sleeps between checks. It still processes
the queue, cover and clock. A playing song resets the automatic suspend
timer as the clock advances. Pausing permits ordinary sleep.

Both builds leave physical brightness and backlight with the firmware.
Black pixels can still be backlit. [HOLD behavior](functions/settings.md#hold-behavior)
selects the POWER grace interval and whether to handle volume and mute.
If the optional driver cannot start, unlock to use normal sound controls. [Sony's PSP guide](https://www.playstation.com/content/dam/global_pdc/en-gb/corporate/support/manuals/psp-docs/psp-3004/PSP-3004-QR%24en-gb.pdf#page=10)
describes HOLD as locking the system buttons. The [SDK power lock](https://pspdev.github.io/pspsdk/psppower_8h.html)
would deliver a POWER press when the lock expires. It cannot discard
an accidental press, so this build does not use it.

**First hardware trial.** The listener reported an immediate freeze
on engaging HOLD followed by a full reboot. In a separate silent check
without a physical switch movement, the temporary kernel helper returned
from its dim request. PSPLink lost the connection before the restore
completed. The listener had to restart the PSP. The test never requested
a sound key report. These observations narrow the failure to the first
experiment without identifying the exact failing instruction.

**Recovery.** Removed all HOLD calls into the helper. The original
read-only meter imports only `sceImposeGetParam`. Compile the helper
with `-G0` so code called from another module does not rely on a shared
global pointer for small variables. This is a precaution. The prototype
used that register for saved brightness and key state.

**Checks.** Desktop tests covered the deadline, clock wrap, early
release and accidental SELECT. PPSSPP ran both status builds and a
temporary build mapping START to HOLD. Audio submissions continued
while the picture was black with no further drawing commands. Unlock
restored the same player layout with an updated clock. Slowing the test
clock separately allowed inspection of the dim picture.

**Recovery check on the PSP-3000.** The listener saw the padlock and
black screen. After the screen went black only unlocking had an effect.
Touching the locked switch during dimming could disturb the picture.
The cause of the changing readings has not been measured.

**Switch stability.** The previous build trusted one controller reading.
The listener saw flicker both ways when touching the latch. The
[input reader](functions/controls.md#controls_read) now waits for consistent
readings before changing the padlock, shade or timer. A failed read cancels
the proposed change. Any key already down when the picture returns must be
released before it can act again. The [POWER guard](hold-guard.md)
defaults to one second to reach POWER and up to three seconds from that push
to release it, without delaying these buttons.

**Replay check.** The [timed test](functions/controls.md#replay-a-flickering-switch)
substitutes switch readings in a separate player build. Both runs rejected
the initial false lock and 31 short releases, including one while black.
The first fresh R after wake opened Playlist. The test observes the phase
on the next controller turn, so these times include polling delays.

| Run | Dim to black | First open reading to observed wake | Unexpected states |
| --- | ---: | ---: | ---: |
| PPSSPP | 10.042 s | 77 ms | 0 |
| PSP-3000 via PSPLink | 10.042 s | 76 ms | 0 |

**Physical switch on PSP-3000.** The listener reported no flicker and
better stability. A light touch left HOLD engaged. Firmer pressure could
still unlock it. A sustained open signal looks the same as an intentional
release to the player. The duration under pressure and the condition of
the contacts were not measured.

**Sleep and wake.** In the first 250 ms test, sliding up through the
middle to POWER put the PSP to sleep. On wake the listener saw Cannot
play and the screen stopped responding. PSPLink reported a coprocessor
exception on user_main. The saved instruction address was four bytes
into the main thread stack, outside the executable. The saved return
address followed the idle display wait. There was no audio worker left.
This identifies a stopped UI thread without explaining what caused
the exception. A PSPLink reset recovered the session. We then tried a
one-second button delay before separating unlock from POWER.

**Second hardware trial.** The listener slid from HOLD through to POWER
with the one-second filter. The PSP slept and showed Cannot play on wake.
PSPLink again reported a stopped main thread at `0x0BE80004`, with the
same exception. Delaying normal button input cannot intercept POWER.

**Current PSPLink retest.** The longer release allowance worked on
the physical slider. [Actual sleep still failed on wake](hold-guard.md#what-happened-with-a-longer-push).
Three sampled code regions had been cleared. Test the same build from
the card before attributing the failure to either startup path.

### Recover a song after system sleep

Keep the selected song, play intent and [elapsed time](#wake-7--protect-decoder-startup-and-resume-at-the-saved-time) in RAM. The exit bookmark is
still written only when leaving the app. The [power callback](playback-review.md#power_callback)
follows the [SDK registration example](https://github.com/pspdev/pspsdk/blob/master/src/samples/power/main.c).
It hands [three flags](playback-review.md#psp_take_power_events) to
[main](003-now-playing.md#service_sleep). Battery changes alone do nothing.

```mermaid
flowchart TD
    A[Sleep notification] --> B{Open song?}
    B -->|Playing or loading| C[Keep selection and stop audio]
    B -->|Paused| D[Keep selection and stop audio]
    B -->|No| E[Leave selection alone]
    C -->|Wake| F[Reopen same song near saved time]
    D -->|Wake| G[Keep clock paused until Play]
    E -->|Wake| H[Redraw without starting audio]
```

When sleep and wake arrive together, close the old stream first.
The [SDK](https://github.com/pspdev/pspsdk/blob/master/src/power/psppower.h#L23-L33)
warns that completion may be delayed until another power event. Main
checks for an exit or a second sleep while it waits. It keeps the same
bookmark across duplicate sleep notices.

| What main hears | When it may request playback again |
| --- | --- |
| Completion, with or without an earlier signal | At completion or 500 ms after the first wake signal, whichever is later |
| Early wake alone | 1 second after that signal |
| Neither | 2.5 seconds of running clock time after the sleep preparation |

A paused song stays quiet at its saved second. A failed reopen keeps the selected
song available for the Play button. These waits do not prevent sleep.

**Earlier saved-time check.** A temporary PPSSPP build sent simulated suspend and
wake notices. Active playback released its output and resumed on the same
song. A paused song released output and stayed silent until Cross. The normal
bookmark and both volume indicator checks passed. Only the physical PSP can
tell us whether the main thread survives the original fault.

**Personal check on the PSP-3000.** With HOLD untouched, a short POWER
press still led to a frozen player on wake. The listener reproduced it
with the new callback and again with a temporary build that put thread
stacks at lower addresses. We removed that experiment and its heap limit.

**What PSPLink saw.** The first run reported two exceptions at
`0x0BE80004`. In the second, the callback thread stopped at `0x09988E04`,
four bytes into its stack. Its second argument `0x000210DD` includes
`0x00020000`, the SDK flag for resuming. The PSP had killed the main thread.
Its stack marker and the sampled instructions at the start of the player
(`0x08804000`) and callback thread (`0x0880C7A0`) all read as zero.
The callback and file threads still had their stack markers. This explains
why simply reopening a song cannot fix this freeze. It does not identify
what cleared memory. Suspending during an album scan or cover read is
still unverified.

**Standalone comparison.** The original stack layout is back. PPSSPP
passed the bookmark and tab tests on the rebuilt package. For the
Categories plugin, the test lives beside PSPLink in
`ms0:/PSP/GAME/TOOLS/PSPlayerWake`. Its EBOOT and seven Classic files
matched the host copies byte for byte. The bridge is closed. Launch
**Game → TOOLS → psplayer** without the debugger or meter. The listener
confirmed playback resumed after sleep and reported no problems. There
was no separate paused-time measurement. The freeze is reproducible
in the PSPLink setup. This comparison also changed the loader, storage
path and volume module, so it cannot isolate the debugger by itself.
The later [guard trials](hold-guard.md#earlier-experiments) included one
successful resume under PSPLink and another failed deliberate suspend.
The listener chose to defer further sleep diagnosis in the debugger.

### Sleep with the player loaded and never started

On this PSP-3000 the PSPLink v3.2.1 launcher requests `MEMSIZE=1`.
PSPLink reported 57,671,680 bytes (55 MiB) for the application partition.
The [standalone player](../makefile) requests `MEMSIZE=0`. These are
different launch conditions even when both runs use the same source.

**What to compare.** Use PSPLink `modload host0:/psplayer.prx` without
starting it. Verify that no player threads or helpers are active. Read
the address and text size with `modinfo @psplayer`. Here “text” means
compiled instructions. Use `savemem` for exactly that region before
and after one brief POWER sleep with HOLD off. Check the module ID and
address again before reading back. Never start a module with missing code.
Reset the debugger and verify a clean prompt and module list instead.

**First run.** The listener put the PSP to sleep and woke it once.
USB reconnected. The same inactive module (`0x00EF2821`) was registered
at `0x08804000`. All 342,200 bytes of its code read back as zero. Before
sleep 245,992 bytes were nonzero, including the first instructions of
main and the power callback. The player had never opened a song, registered
a callback or even executed its first instruction. This rules out those
operations as prerequisites for the failure. This test does not tell us
which component clears the bytes or whether the installed player is affected.

**Second run.** The listener launched a temporary copy of the same PSPLink
installation. Only its displayed title and `MEMSIZE` request changed. Readback
verified all 11 files. The copy received 25,165,824 bytes (24 MiB). The
listener repeated the same POWER sleep and wake with HOLD off. The inactive
module retained its ID (`0x0479FF37`) and address. PSPLink reconnected both times.

| PSPLink application RAM | Before sleep, nonzero bytes | After wake, nonzero bytes |
| --- | ---: | ---: |
| 55 MiB | 245,992 | 0 |
| 24 MiB | 245,992 | 0 |

The two starting images matched byte for byte. Both wake images consisted
of 342,200 zeros. Reducing the debugger's memory request did not help.
After the test we verified and removed the temporary copy, checked the
original launcher against its backup and returned to the PSP menu.

**How far this narrows it down.** These were user modules loaded through
`host0:`, with a working PSPLink shell after wake. It remains possible that
the loading path, firmware or readback itself contributes. A debugger test
with a different inactive user program could help isolate that. Do not
infer that the standalone game loses its code, or that a longer wait for
the Memory Stick would restore it. No permanent settings were changed.

[PSPLink issue 74](https://github.com/pspdev/psplinkusb/issues/74) describes
USB communication after host sleep. Another [PSP project's sleep notes](https://github.com/bruder-grimm/re4_psp/blob/main/docs/me.md)
report a USB disconnect and use a standalone test. Neither documents this
specific code comparison after console wake.

### Installed v0.1 sleep retest

The listener started the installed v0.1 from the PSP menu and played
an Eve MP3. After the POWER press, the screen and power light went out.
On the next attempt to wake, the PSP played its startup chime. This
suggests a fresh boot. We do not know if failure occurred on the way
into sleep or during resume. [Sony's manual](https://www.playstation.com/content/dam/global_pdc/en-gb/corporate/support/manuals/psp-docs/psp-3004/PSP-3004-QR%24en-gb.pdf#page=10)
shows that the light goes out for both sleep and shutdown.

The earlier standalone success was a different build. v0.1 includes
the system volume reader and predates the new HOLD guard and locked
sound key reader. The older success and this failure alone do not
establish that any one module caused the problem. The inactive PSPLink
test kept a live shell, so it also cannot prove why the installed
player went through startup.

The listener confirmed that the PSP menu wakes where it was. So far the
installed player has failed intermittently only during playback. An idle
launch does not exercise the same audio cleanup.

### Standalone wake test

The earlier callback always returned after 100 ms. Releasing the output
alone can take 250 ms, and main allows the audio thread 500 ms to stop.
This gap is a possible cause. The listener's startup chime cannot tell
us which instruction was running when the console stopped.

```mermaid
sequenceDiagram
    participant P as PSP callback
    participant M as Main loop
    participant A as Audio worker
    P->>M: Sleep requested
    M->>A: Save time in RAM and request stop
    A-->>M: Worker finished or main waited 500 ms
    M-->>P: Stop attempt finished
    P->>M: Early wake or completion
    M->>A: Reopen only if previously playing
```

The callback checks for the [reply](playback-review.md#psp_sleep_prepared)
in up to 110 sleeps of 5 ms. Actual scheduling can take longer. Low
battery and combined sleep and wake skip this wait. A timeout leaves
the worker's resources with the worker. The reply cannot guarantee that
the firmware waits for us.

**PPSSPP.** A temporary test fed a quiet generated MP3 to the real player
at zero output gain. It delayed audio release by 150 ms, then checked
that release preceded the callback return on each cycle. Late completion,
early wake alone, paused completion alone and missing wake all passed.
The paused song stayed silent at 00:03 until Play. A separate six-second
launch check reached the main loop in the packaged EBOOT.

For a control, change only the callback wait back to 100 ms. In the
first cycle, subtract the release timestamp from the return timestamp.
Both clocks count microseconds from the same emulated PSP boot.

| Callback wait | Callback returned | Output released | Difference |
| --- | ---: | ---: | ---: |
| Fixed 100 ms | 1,451,399 | 1,553,197 | 101,798 µs early |
| Wait for main | 1,590,750 | 1,586,576 | 4,174 µs after release |

The control failed the ordering check. We deliberately slowed the
driver in both cases. This demonstrates the gap without establishing
that the real console rebooted for that reason.

**PSPLink.** The same muted test passed on the PSP-3000. In all four
cycles the callback returned after audio release, by 5,917, 4,742,
4,681 and 1,938 microseconds respectively. Playback resumed at the
expected second. The paused cycle required Play. These were simulated
notifications only. We kept the PSP awake because the earlier inactive
test lost its code during real sleep.

**Real sleep.** Use Game → TOOLS → YAPMP Wake Test with HOLD off. This
separate diagnostic uses the regular meter, Japanese controls and its
own settings and cache. It omits both experimental guard modules. Leave
v0.1 in place. A successful simulated notification cannot establish
whether the Memory Stick, audio driver or executable survives real sleep.

**Installation and listener check.** All 33 files in the new
`PSP/GAME/TOOLS/YAPMPWake` folder matched the staged files on readback.
The bridge was closed. **Real sleep failed.** The listener played Kaizin
for about ten seconds, flicked POWER and waited until the screen and green
light went off. On the first wake attempt the light came on briefly and
went out again. The screen stayed black. The next POWER press produced
the startup chime. No player screen returned.

This reproduces a failure outside PSPLink with both experimental HOLD
modules absent. Waiting for the audio stop attempt fixed the simulated
ordering problem but did not make physical resume reliable. A black
screen does not establish how far the firmware or player got. In
particular, main can request playback before drawing its next frame.

**Isolate automatic restart.** Pausing Kaizin with Circle before sleep
leaves the audio worker waiting with the decoder open. Sleep still asks
it to close the song file. On wake
[service_sleep](003-now-playing.md#service_sleep) skips
`folder_queue_play()` because the song was paused. Observe the screen
before pressing Play again. A failure here would show that reopening the
file automatically is unnecessary for the crash. One successful cycle
would be inconclusive because playback failures are intermittent.

### How other PSP applications handle sleep

Imagine pressing POWER ten seconds into Kaizin. There are two separate
questions. Does the PSP give the player time to put everything down?
When can the player safely pick the song up again? The muted test
measured the order of our own calls. It never asked the PSP to sleep.

- **LightMP3 v2** chooses [handlers for each decoder](https://github.com/ErikPshat/lightmp3/blob/85b722306b83df4f14f332bfde675147f58e848a/src_v2/players/player.c#L339-L349).
  Its [hardware MP3 handlers](https://github.com/ErikPshat/lightmp3/blob/85b722306b83df4f14f332bfde675147f58e848a/src_v2/players/mp3playerME.c#L697-L717)
  remember the byte position and whether the song was playing. They stop
  feeding audio and close the file. They leave the decoder in place.
  The [power callback](https://github.com/ErikPshat/lightmp3/blob/85b722306b83df4f14f332bfde675147f58e848a/src_v2/main.c#L94-L132)
  handles sleep once and waits for `RESUME_COMPLETE` to call the reopen
  routine. It uses [sceAudiocodecDecode](https://github.com/ErikPshat/lightmp3/blob/85b722306b83df4f14f332bfde675147f58e848a/src_v2/players/mp3playerME.c#L221-L239).
  Whether YAPMP's `sceMp3` stream and its buffered bytes can survive the
  same treatment is unverified.
- **ScummVM for PSP** [requests a temporary power lock](https://github.com/scummvm/scummvm/blob/1062f8478d0eabbfbaced4ecc7eb916ab471b715/backends/platform/psp/powerman.cpp#L207-L278)
  with `scePowerLock(0)`, asks the engine to pause, blocks new protected
  file operations and waits for those already in progress. After closing
  registered resources it unlocks. Its [wake callback](https://github.com/scummvm/scummvm/blob/1062f8478d0eabbfbaced4ecc7eb916ab471b715/backends/platform/psp/psp_main.cpp#L122-L130)
  acts on completion. [File streams](https://github.com/scummvm/scummvm/blob/1062f8478d0eabbfbaced4ecc7eb916ab471b715/backends/fs/psp/psp-stream.cpp#L287-L333)
  reopen by path and seek back before [waiting threads resume](https://github.com/scummvm/scummvm/blob/1062f8478d0eabbfbaced4ecc7eb916ab471b715/backends/platform/psp/powerman.cpp#L300-L337).
- **Music.prx** signals [playback reset](https://github.com/PSP-Archive/Music.prx/blob/48abbaf2706e8ac84d512b25d61eacbeb817dd9d/main.c#L735-L743).
  Its [MP3 loop](https://github.com/PSP-Archive/Music.prx/blob/48abbaf2706e8ac84d512b25d61eacbeb817dd9d/hw_mp3.c#L184-L195)
  also treats an unexpected short read as a reason to recover. It
  [checks for the card](https://github.com/PSP-Archive/Music.prx/blob/48abbaf2706e8ac84d512b25d61eacbeb817dd9d/main.c#L410-L419)
  and [seeks back after reopening](https://github.com/PSP-Archive/Music.prx/blob/48abbaf2706e8ac84d512b25d61eacbeb817dd9d/hw_mp3.c#L84-L94).
  Card presence alone cannot guarantee the next read will succeed.

### Defer a POWER press during audio cleanup

The earlier [callback](playback-review.md#power_callback)
waited for main without asking firmware to defer the switch request while
[decoder_close](playback-review.md#decoder_close) released the MP3 handle,
pool and both firmware modules. The new comparison keeps the same decoder
and wake logic. Only the first ordinary switch notification can ask for a
temporary power lock, before telling main to stop playback. A protected
HOLD flick, low or unknown battery, duplicate press, suspend already
under way or simultaneous wake all skip the request. The
[SDK](https://pspdev.github.io/pspsdk/psppower_8h.html) says a pending
switch press can take effect on unlock. That is desirable here because
the listener asked to sleep. It differs from cancelling an accidental
press after HOLD. A late notification may arrive too late to defer
sleep. No experiment has established that this explains the reboot.

```mermaid
sequenceDiagram
    participant P as Power callback
    participant M as Main loop
    participant A as Audio worker
    P->>P: Ask for a temporary lock on an eligible press
    P->>M: Request sleep preparation even if the lock failed
    M->>A: Remember time and request stop
    A-->>M: Finished or stop wait timed out
    M-->>P: Preparation attempted
    P->>P: Release acquired lock on reply or wait timeout
    M->>M: Finish wake wait and allow a new cycle
```

The callback requests at most 110 waits of 5 ms. This limits the requested
delay to 550 ms. Scheduling and the firmware determine the actual times.
[Finishing the cycle](playback-review.md#psp_sleep_finished) only allows
the next lock request. The callback itself owns the lock.

**PPSSPP.** The installed emulator reported `scePowerLock` unimplemented.
It returned an error and the callback correctly skipped unlock. The
real-lock assertion therefore failed in that run. With the two firmware
lock calls simulated, four muted MP3 cycles passed with a release after
audio cleanup on every cycle. A separate simulated test covered timeout,
duplicate and combined signals, a guarded press, low and unknown battery
and a failed lock. Three attempts included one failure and two releases.
The packaged EBOOT also reached its main loop in a timed startup check.

**PSPLink.** The same simulated branch checks passed on the console.
The muted MP3 test then used real `scePowerLock` and `scePowerUnlock`
calls with synthetic switch messages. The PSP returned zero on each
of four requests and four releases. A deliberate 150 ms delay made the
last output block take longer to release. Times below are measured from
the return of the lock request to the return of each operation.

| Wake signal delivered to the player | Output released | Lock released |
| --- | ---: | ---: |
| Early, then completion | 205,085 µs | 211,010 µs |
| Early only | 211,081 µs | 215,820 µs |
| Completion only, paused | 201,077 µs | 205,789 µs |
| Neither | 223,551 µs | 225,921 µs |

The paused song stayed silent at 00:03 until Play. In all four cycles
the song restarted at its saved second. These tests kept the console
awake, so they cannot show whether the real POWER notification arrives
soon enough to postpone sleep.

**Standalone installation.** Read back and checked the old Wake Test
before replacing only its EBOOT. The new 444,390 bytes matched the host
copy. The regular meter and Circle mapping remain. v0.1 and the settings
files were untouched. **The physical test failed.** The listener reproduced the black screen,
brief green light, power loss and fresh boot. The lock alone did not fix it.

### Wake 3 — restart from zero

When Kaizin is playing at 00:10, keep its row, title and cover. On wake
restart the song at 00:00. When paused, keep the same selection silent
at zero. The next Play starts it from the beginning. Ordinary pause and
resume without sleep still keep their place. Startup also ignores old
saved times. See the [three choices](functions/settings.md#playback-on-startup).

The [LightMP3 comparison](#how-other-psp-applications-handle-sleep)
suggested separating file closure from decoder shutdown. In Wake 3 and
v0.2 the native MP3 worker released the output channel and closed the song
file while keeping the handle, pool and firmware modules. It waited
without polling until wake or exit. Other codecs kept their usual shutdown
routines. Wake 4 replaces that MP3 experiment.

```mermaid
sequenceDiagram
    participant M as Main
    participant A as Audio worker
    M->>A: SLEEP also wakes a paused worker
    A->>A: Drain output and close the MP3 file
    A-->>M: PARKED or finished
    M->>M: Acknowledge preparation and wait for wake
    M->>A: STOP
    A->>A: Release decoder and firmware modules
    A-->>M: Worker ended
    M->>M: Restart at zero only if previously playing
```

A slow worker keeps its resources. If main already sent STOP when the
worker reaches its wait, the signal is still present. On exit during
sleep, normal shutdown sends the same signal. The earlier lock remains
in place. This trial changes both the restart point and MP3 cleanup
timing, so a successful wake would not isolate which change mattered.

**PPSSPP.** Four simulated cycles passed. Only the power lock calls
needed simulated success. The player stopped output, closed the MP3 file
and kept its decoder until the wake wait ended. Paused playback stayed
silent until Play. All five queue restoration checks and eight Settings
checks passed. A single-core rerun avoided screenshot timeouts. In the
five-minute bookmark test, playback produced the 440 Hz opening tone.
The saved position would have produced 220 Hz.

**PSPLink on the PSP-3000.** All four simulated cycles passed with real
power locks, muted hardware output and a deliberate 150 ms delay closing
the output channel. Each lock was released after the file closed. The
decoder was released afterwards. These tests sent callback notifications
without putting the hardware to sleep.

| Simulated wake notices | Observed wait | Result |
| --- | ---: | --- |
| Early notice followed by completion | 662 ms | Played from zero |
| Early notice alone | 1003 ms | Played from zero |
| Completion alone during pause | 502 ms | Silent until Play at zero |
| Neither notice | 2485 ms | Played from zero |

The old 150-second bookmark selected Teenage Blue, track 2 of 19 at
00:00. The PSP showed three startup choices. Selecting the first and
exiting normally wrote `startup=first` to the test settings. A fresh
launch showed Lazy Cat, track 1 of 19 at 00:00.

**Standalone.** The executable and both dictionaries in the separate
`YAPMPWake` folder matched the staged files byte for byte after copying.
The launcher reads **YAPMP Wake 3 - Restart**. This test keeps the volume
reader and leaves out the experimental HOLD modules. v0.1 stays intact.

**Listener result — failed.** The screen stayed black on wake. The green
light came back briefly and then went out. Restarting at zero and keeping
the MP3 decoder through the sleep wait did not prevent the failure. This
build never needs to seek to a saved time, so that operation is unnecessary
for the failure to occur.

**Listener follow-up on installed v0.2.** Sleep also failed after starting
a song and pausing it. Paused playback skips the automatic restart.
Reopening a song automatically is therefore unnecessary for this symptom.
A black screen alone cannot tell us whether main ever ran after wake.

### Wake 4 — stop audio before sleep

Pause Kaizin at 00:10. The audio worker is waiting for a signal and
still owns the decoder. The [power callback](playback-review.md#power_callback)
can now [wake that worker directly](playback-review.md#mp3_prepare_sleep).
The worker returns the speaker channel, MP3 handle, shared pool, both
firmware modules and the song file. It can do so even while the screen
waits to refresh. Main remembers whether to play again before asking
for a [full stop](playback-review.md#mp3_shutdown). A slow worker still
owns its resources if the wait expires. The power callback has its own
deadline and never forces an unload.

```mermaid
sequenceDiagram
    participant P as Power callback
    participant A as Audio worker
    participant M as Main and display
    P->>A: SLEEP wakes even a paused worker
    P->>M: Sleep requested
    par Worker can run before the next frame
        A->>A: Release output, decoder and file
    and Main records playing or paused
        M->>A: Stop any remaining worker and wait up to 500 ms
    end
    M-->>P: Preparation attempted
    P->>M: Wake
    M->>M: Keep paused selection quiet or play from zero
```

**Comparison.** The temporary test delayed the speaker release by 150 ms
and sent power notifications without putting the console to sleep.
The unmodified v0.2 correctly failed the new ordering check in PPSSPP
and PSPLink. On the PSP it released the decoder handle 676 ms after
unlock. The new check records successful returns for each MP3 cleanup
call and requires all of them before unlock. Two cases also delayed
main by 350 ms, requiring the audio worker to finish before main returned.

| Simulated case | PPSSPP | PSP-3000 with PSPLink |
| --- | --- | --- |
| Late wake completion | Played from zero | Played from zero |
| Early wake only, main delayed | Closed 141 ms before main returned | Closed 147 ms before main returned |
| Paused, completion only, main delayed | Closed 160 ms before main returned | Closed 163 ms before main returned |
| No wake notice | Played after fallback wait | Played after fallback wait |

Both paused runs stayed silent until Play, then resumed output at zero.
PPSSPP simulated successful switch locks. PSPLink used the real locks
and muted audio. The timing probes run only in the test copies. No
logging or test input is linked into the standalone player.

**Standalone check.** The separate YAPMP Wake 4 - Audio Stop package
reached the display loop in PPSSPP. Its two dictionaries and Classic
files matched the development copies. No wording or artwork changed.
All 36 installed files matched on readback, including the regular meter
and HOLD modules. The diagnostic opens Kaizin with Circle for Play and
Pause. The installed v0.2 and its saves are separate.

**Listener result — intermittent.** The standalone paused check failed
on one reported attempt. The listener later described rare failures and
a pattern of repeated success once a wake works. We have no counts or
record of which attempts followed a fresh app launch or a PSP reboot.
No trace survived from the failed power cycle.
The timings above describe simulated notifications, so we cannot claim
that the firmware delivered the same events or that the decoder actually
finished closing on the way into physical sleep.

**Compare first and later wakes separately.** Keep the build, song and
playback state the same. Record whether the PSP was freshly booted,
whether YAPMP was just launched and which wake this is since launch.
For example, five successful wakes in a single run give us one first
wake and four later wakes. Relaunching YAPMP without rebooting the PSP
helps distinguish state kept by the player from state kept by the system.

**Audio comparison.** Separate a previously played song from a still-open
audio stream. Let a diagnostic confirm the output, file, decoder and
thread have all closed while the PSP is awake, before touching POWER.
Ready alone is insufficient because Stop changes the display before the
worker finishes. A failure after confirmed cleanup would narrow the
search beyond the timing of audio shutdown. One successful wake would
still need confirmation because earlier failures were intermittent.

### Wake 5 — application-managed sleep

Pause Kaizin at 00:10 and flick POWER. We want the PSP to go to sleep
with the speakers, decoder and file already released. On a successful
wake Kaizin should be ready at 00:00 and silent. If it was playing,
it should restart at 00:00. The queue and play decision live in RAM.
This change makes no extra writes to the session INI. A cold boot
still loses changes since the last normal save.

**Two separate events matter.** The [power callback](playback-review.md#power_callback)
can tell us that the switch moved. The [kernel guard](hold-guard.md#guard_query)
can answer a later question from the PSP about whether sleep may begin.
A flick protected by HOLD still leaves audio playing. For an ordinary
press we allow one second for the following exchange.

```mermaid
sequenceDiagram
    participant PSP
    participant Guard
    participant Main
    participant Audio
    PSP->>Guard: Player reports ordinary POWER
    Guard->>Guard: Remember the press time
    PSP->>Audio: Player callback signals stop
    PSP->>Main: Player callback posts sleep
    Main->>Main: Keep queue and remember Playing or Paused
    opt PSP asks before cleanup finishes
        PSP->>Guard: May I sleep?
        Guard-->>PSP: Busy once
    end
    Audio-->>Main: Output and decoder release results
    Main->>Main: Wait for current file job
    Main->>Guard: Finish or cancel, clearing the press
    alt Deferred once and cleanup succeeded in time
        Main->>PSP: Request suspend once
    else No query yet
        PSP->>Guard: May I sleep?
        Guard-->>PSP: Proceed
    else Cleanup failed or permission expired
        Main->>Main: Recover without requesting sleep
    end
```

Try a firmware query at 40 ms. If cleanup finished at 20 ms the
original query goes through. At 80 ms the guard has already said busy
and [main can request sleep](playback-review.md#psp_sleep_prepared).
The guard forgets the press first so the replacement can pass through.
A second query, a battery warning, actual suspend or wake takes
precedence. A query arriving before the switch notification can pass
straight through. We cannot guarantee the order on real firmware.
With no guard the previous bounded power lock remains available.

[Main](003-now-playing.md#service_sleep) allows the [audio worker](playback-review.md#mp3_shutdown)
500 ms, then the [file worker](005-file-worker.md#file_worker_prepare_sleep)
250 ms. A pending file reply stays available after wake. An unfinished
directory scan can restart. A failure reported by the native MP3
release path, unavailable file worker reply or a service still loaded
blocks the replacement request. The other decoders have their own
close routines and do not all report each individual release.
The PSP itself retains control of actual sleep and wake.

**PPSSPP.** Four simulated cycles with the guard and four without it
passed. The first run uncovered a shortened timeout when no wake arrived.
The corrected build starts the full 2.5 s wait after cleanup. The
standalone package also reached display updates. Its language files,
Classic theme, volume reader and guard matched the development assets.
There are no new labels, controls or theme elements.

**PSPLink on PSP-3000.** Both sets of four muted MP3 cycles passed.
The guarded test used the guard logic in user memory with a supplied
clock and simulated sleep queries. The fallback used real power locks.
The test binaries had no import for the real suspend call. These
results measure preparation while awake. They cannot establish that
a physical suspend preserves memory.

| Simulated event | Guard result | Wait observed after the first test poll |
| --- | --- | ---: |
| Playing, early query, late wake completion | One replacement | 661 ms |
| Playing, cleanup before query, early wake only | Original query allowed | 1,001 ms |
| Paused, completion alone | One replacement, silent at zero | 500 ms |
| Playing, injected MP3 release error, no wake | No replacement | 2,483 ms |

The test added 150 ms before releasing the output to simulate a slow
driver. The first file close was observed about 208 ms after the POWER
callback returned. The delay is included in that measurement. The last wait was measured from a poll roughly 20 ms into
the timeout. Extra checks covered a second query, low battery, wake,
cancellation, expiry and the clock rolling over. A file job timing out
on the Memory Stick has yet to be reproduced.

**Standalone.** Both changed files in Game → TOOLS → YAPMP Wake 5 - Manual
matched on readback. The previous diagnostic files were backed up.
The installed v0.2 and all settings stayed in place.

**Listener result.** A quick off and on crashed Wake 5. Waiting longer
before wake worked. We have no measured interval or hardware event log
for those attempts. This makes the switch timing worth testing. It
does not establish which part of the system failed.

### Wake 6 — ignore repeated POWER reports

Imagine waking the PSP with Kaizin paused. Firmware can deliver several
[power flags](https://pspdev.github.io/pspsdk/psppower_8h.html)
together. Previously a combined POWER and wake report would ask main to
stop audio again. Now the [callback](playback-review.md#power_callback)
removes just the switch bit while keeping wake, battery warnings and
actual suspension. Repeated button reports alone leave the queue, the
play decision and the wake timer untouched.

| When an extra press arrives | What the player does |
| --- | --- |
| Before the first sleep query | Preserve the original request and its deadline |
| After the guard has deferred sleep | Allow one extra refusal while main finishes cleanup |
| During announced suspension or wake | Allow one refusal for this push for up to one second |
| Once main finishes recovery | Clear unused protection and accept normal POWER again |

The last two steps use a separate timestamp from the HOLD setting.
An actual battery warning clears it. Repeated presses cannot request
another manual sleep. The guard can answer only a firmware query
that reaches it, and has no way to identify which switch generated
that query. The first wake while the CPU is asleep belongs to the
PSP. This cannot block forced shutdown or fix a crash that happens
before application code runs again.

**Try the numbers.** With the [guard](hold-guard.md#guard_query),
a request at 8,000 microseconds becomes 8,001 when the first query
is deferred. An extra push sets the second bit, making 8,003.
The next query consumes only that bit, leaving 8,001. Main can still
finish the first request once. A second query without an extra press
keeps the earlier behavior of letting the PSP proceed.

**PPSSPP.** Four guarded cycles passed with 12 extra POWER reports.
They cover a second press during audio cleanup, a press after an actual
suspend notification was simulated, a combined wake and POWER, and
a press during the storage wait. The muted harness also checked expiry,
low battery, completion without an earlier wake, a failed decoder
release and clock wrap. Four ordinary fallback cycles passed separately.
The packaged player reached display updates. Both builds use the same
dictionaries, Classic assets, guard and volume reader.

**PSPLink.** The same four guarded and four fallback cycles passed on
PSP-3000. The 12 extra reports caused no extra manual sleep requests.
Three early queries were deferred and two replaced. A simulated MP3
release error canceled the third. Paused playback stayed silent at
zero. The tests used the real audio worker at zero volume and a local
copy of the guard with a supplied clock. Neither test executable
imports the real suspend call.

**Standalone.** Both updated files in YAPMP Wake 6 - Switch matched
on readback. The installed v0.2 remains separate.

**Listener result — improved, still open.** The listener reported no
other issues in the Wake 6 check but could still crash the player by
opening a song and immediately flicking POWER. There is no trace of
which startup step was in flight. The eight muted cycles above began
after the clock reached at least one second. They miss this case.

**Next isolated check.** Start the test at Play, before the first block.
The [worker launch](../src/audio/mp3_player.c#L369) starts the thread
before publishing its wake signal. Main still sends Stop later.
[Native MP3 setup](../src/audio/pcm_reader.c#L164) can then load both
modules, allocate the pool and reserve a handle without checking for
sleep between those calls. Inject POWER at these boundaries and check
what actually ran and what was released, including failed setup.
These are timing hypotheses. A crash during that interval could also
precede delivery of the first notification to the player.

### Wake 7 — protect decoder startup and resume at the saved time

Press Play on Kaizin and flick POWER while its decoder is opening.
The song should keep starting. Once sound is flowing, another press
should sleep normally. Wake 7 replaces the restart at zero used in
Wake 3 through Wake 6. This change applies to sleep in the same run.
Closing YAPMP still uses the existing startup preference.

**Protect initialization.** [Main starts the worker](playback-review.md#start_worker)
with a fresh event for Stop and sleep. Before the thread can run it
publishes that event and asks the [guard](hold-guard.md#psplayer_guard_switch)
to protect MP3, AAC, WMA and ATRAC3 or ATRAC3plus candidates. Filename
classification needs no card read. It also covers software codecs in a
shared container such as ALAC in M4A. WAV and FLAC skip this step.

An ordinary switch report during setup leaves the audio thread alone.
The guard can decline one corresponding sleep query within one second
of the report. The [first accepted block](playback-review.md#output_track)
ends protection for new presses. So does a failed start. If the decoder
stalls, a press three seconds after setup began can still request sleep.
The timer does not delay playback. Disabling HOLD grace has no effect
on this policy. Real suspend, wake and low battery take priority. We
cannot disable the physical switch or stop a firmware action that
precedes the notification.

**Keep the song in RAM.** For example, at 00:25 the worker has already
sent about 25 seconds of music to the PSP. Store the whole seconds and
state before shutdown changes the visible clock. The worker's filename
and the independent queue stay in memory. No new card write is required.
A real power loss still loses this position.

```mermaid
flowchart TD
    A[First sleep notice] --> B[Remember state and 25 seconds]
    B --> C[Close audio and finish the current file job]
    C --> D{State before sleep}
    D -->|Playing or Loading| E[Wake and reopen at 00:25]
    D -->|Paused| F[Wake silently with 00:25 displayed]
    F -->|Play| E
    F -->|Stop| G[Clear the position]
    D -->|Idle or error| H[Stay quiet]
```

[Main](003-now-playing.md#service_sleep) takes that snapshot once.
[Restoring playback](playback-review.md#mp3_wake) reuses the same
filename. For a live pause the worker still has the samples. For a
pause across sleep, [Play](playback-review.md#mp3_toggle_pause) needs a
fresh worker. The time is approximate because output can be queued and
a decoder can start at a nearby packet. If fast MP3 positioning fails,
[the fallback](playback-review.md#recover_position) can count decoded
samples silently. That can take longer on a long track. A reported
release failure rules out an automatic retry and an explicit sleep request.

**PPSSPP.** The timed MP3 test passed four guarded and four unguarded
cycles. Fifteen simulated switch presses covered five starts, each
before the worker ran, inside MP3 initialization and before the first
output call. The test also exercised repeated switch reports, a short
read during the second seek, a failed release and a lost wake notice.
Startup expiry, a query arriving after the first block, low battery and
actual suspend flags were tested with a supplied clock. The standalone
EBOOT reached display updates. English, Spanish, Classic, volume and
guard files matched their development copies. No interface changes.

**PSPLink on PSP-3000.** The same eight muted cycles and fifteen
startup presses passed. The caller simulated power notifications using
a local copy of the guard. The test programs had no actual suspend
import. The real MP3 worker sent output at zero volume. In each run
the probe checked 64 sample values from a resumed block against the
previous 32 blocks. All 64 matched an earlier block in each of the
eight cases. This checks a short piece of sound, without claiming
sample-accurate positioning.

| Before sleep | Guarded test after the wake wait |
| --- | --- |
| Playing at 00:03 | Sound resumed at 00:03 |
| Playing at 00:04 | Recovered at 00:04 despite an injected short header read |
| Paused at 00:05 | Silent at 00:05 until Play, then resumed there |
| Playing at 00:06 | Failed release blocked the explicit request, recovery returned to 00:06 |

**Standalone.** The EBOOT and guard in Game → TOOLS → YAPMP Wake 7 - Resume
matched on readback. The separate v0.2 installation stayed unchanged.
The listener reported good playback and resume but a crash after
launching the app and immediately flicking POWER. This build protected
only decoder startup. Physical sleep on other codecs remains untested.

### Wake 8 — half a second after each initialization

Try a short POWER flick as the first usable screen appears. The PSP
should stay awake. The same rule applies to Play, loading the artwork
reader and opening the PSP keyboard. Keep ignoring ordinary presses for
500 ms after each operation completes, including failed starts. Controls,
sound and drawing remain available. A real suspend or low battery always
takes precedence.

[Main](003-now-playing.md#main) asks for a temporary power lock while
connecting the guard and callback. A low or unknown battery skips the
lock. The [SDK warns](https://github.com/pspdev/pspsdk/blob/master/src/power/psppower.h#L216-L235)
that the switch can fire at unlock. Connect the [guard](volume-startup.md#psp_status_init)
before unlocking so a delivered switch notification can be handled.
If no guard loads, release the lock anyway. No YAPMP code can intercept
a press while the PSP is still launching the executable before main.
A firmware query preceding the switch report can still get through.

The [four clocks](hold-guard.md#psplayer_guard_switch) cover independent
operations. Every future initialization needs the same protection, as
recorded in [the project instructions](../AGENTS.md#protect-initialization-from-power).

| Owner | Start | Start of the 500 ms interval |
| --- | --- | --- |
| App | Switch guard connected | First usable picture displayed after session lookup |
| [Audio](playback-review.md#start_worker) | Before creating a worker for any format | First accepted block or failed startup |
| [Artwork](006-artwork.md#make_cover) | Before loading the converter | Module startup finishes or fails |
| [Keyboard](playlist-menu.md#open_keyboard) | Before asking the PSP to open it | First status past initialization or failed request |

An album scan, ongoing image conversion, typing and ordinary playback
do not refresh a clock. A new module load starts a new interval.
The [guard](hold-guard.md#guard_query) can decline one query up to
one second after a protected flick. An initialization stuck for 30 seconds
stops blocking new POWER presses. This escape limit is independent of
the 500 ms completion rule.

**Try it by hand.** Suppose the main screen appears at 100 ms and
the first song starts at 400 ms. The app clock ends at 600 ms. The
audio clock still protects a flick at 899 ms. At 900 ms the same
press can request sleep, assuming HOLD grace is inactive. A tick is 32
microseconds, so 15,625 ticks give half a second. Four 32-bit words
cost 16 bytes. The guard checks them on a press, without a polling thread.

```text
time (ms)     0       100                   400          600               900
app           [start..|........500 ms....................)
audio                         [open.........|...........500 ms.............)
POWER         [ignore......................................................) normal
```

**PPSSPP.** The simulated checks covered all four timers, overlap,
a 499 ms press, expiry at 500 ms, duplicate completion and low battery.
The four guarded and four fallback audio cycles passed, including
paused resume. The standalone build reached the display. PPSSPP reports
the power lock as unimplemented. The timing tests simulated that result.

**PSPLink.** The initial test timed out while playing. A rerun showed
a background artwork load with the test clock still at its completion
time. The test now advances simulated time between Play and ordinary
sleep. Both platforms passed again. On the PSP, the real startup lock
and unlock returned zero. The guarded test counted 23 protected switch
reports across launch and five decoder starts. All eight resume checks
matched the earlier audio samples. The switch notifications, clock and
sleep queries were simulated. The keyboard checks exercised the timer
without opening a live system dialog. Neither test program can request
real sleep.

**Standalone.** The player and guard in YAPMP Wake 8 - Startup matched on
readback. The volume reader, both languages and Classic files match the
development package. No new interface elements were introduced.
The installed v0.2 remained untouched.

**Listener result — investigation deferred.** On the first launch,
a quick POWER flick crashed the app. The second launch with a quick
flick worked. We do not know whether the first press reached the guard.
Keep Wake 8 and the 500 ms rule. The listener asked to pause further
testing. See the [backlog](../TODO.md#investigations) for later work.

## How both launches read volume

In the project SDK, `sceImposeGetParam` is in `libpspkernel`. The
[user interface to Impose](https://pspdev.github.io/pspsdk/pspimpose_8h.html)
does not expose that getter. Counting +/− presses would miss the starting
level and changes made outside the app. The regular player therefore omits
the bar when the reading is unavailable.

The [standalone launch](volume-startup.md) starts the same reader as
PSPLink. It has no main loop. The player calls one function with no parameters and
receives an integer. The [export list](../src/modules/system/volume_exports.exp) supplies
the module lifecycle entries and the single user-callable getter. The build
generates the matching import from this list. The module opens no files,
accepts no addresses, changes no settings and installs no persistent plugin.

## Emulator and hardware checks

Run `./pspdev.sh make all volume-preview volume-test`, then
[`bash tests/check-device-status.sh`](../tests/check-device-status.sh).
The test compares the indicator row of six screenshots. Three regular frames
show speakers without a volume value. The preview simulates muted speakers,
headphones at 18 and speakers at 30 with HOLD while paused. Both runs play the piano
recording at full channel gain. No simulated reading establishes a hardware
result.

The hardware build for listening tests uses `PSP_APP_NAME=psplayer-volume` with
`./scripts/psplink-run.sh`. With a test album in `tmp/demo/`, the app
opens silently. The [launcher](001-development-tools/session-review.md#launch)
waits for the reader and POWER guard before starting the player. Check +/−, mute,
the headphone jack and HOLD. Release HOLD before pressing SELECT. A PSPLink
reset unloads the reader. Keep the normal launcher for regular development.

The USB button test uses `psplayer-usb.prx`. It runs from host0 without
a preloaded reader, so the bar stays hidden. Use `psplayer-volume.prx` with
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

### [`psp_status_read`](../src/lib/psp_status.c#L212)

The system reads the headphone jack directly. The [input reader](functions/controls.md#controls_read)
already checked the HOLD switch for this turn. Reusing that value lets
the status display update without reading the controller twice. The
card build and PSPLink listening build both use the same getter. If no
reader started, an unknown result leaves the bar blank.

<details>
<summary>Read the full function</summary>

```c
PspStatus psp_status_read(int hold) {
    /* A failed jack query must leave the output label unknown. */
    PspStatus status;
    status.headphones = sceHprmIsHeadphoneExist();
    status.hold = hold;
    /* No address means no reliable number. Zero is a real volume step. */
    status.volume = read_volume ? read_volume() : PSP_VOLUME_UNKNOWN;
    /* No module pointer escapes into the screen or the audio worker. */
    return status;
}
```

</details>

### [`now_playing_poll`](../src/screens/now_playing.c#L68)

These values can change without any of the navigation buttons going down. We
check right away, then skip five calls and check on the sixth. At about 60
calls per second that gives about ten checks per second. If all readings are
the same we keep the old picture. A change of HOLD skips that wait.

<details>
<summary>Read the full function</summary>

```c
int now_playing_poll(int hold) {
    /* A static variable remembers its value between calls. C starts skip
     * at zero so we read the PSP immediately the first time. */
    static int skip;
    /* After five quiet turns the counter reaches zero and we check again.
     * A moving switch skips that wait so the first unlocked picture
     * cannot still say HOLD. */
    if (skip > 0 && device.hold == hold) {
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

### [`draw_device_status`](../src/screens/now_playing.c#L263)

Think of a PSP muted at volume 15. The saved number is still 15, but drawing
a half-full bar would hide the reason you hear nothing. We show Muted
instead. A level of zero and an unavailable reading have their own outcomes,
an empty meter and no meter.

The speaker and headphone symbols share a center at (216, 209). A
separate padlock lets the listener see HOLD with either output. The
60-pixel meter leaves room for both symbols and their labels. Volume
15 fills 30 pixels. The other 30 still show the empty track from
`volume_track.png`, or a gray fill when that page is unavailable.
This changes only the display.

The Spanish headphone caption Audífonos uses nine cells. The ó
was converted before this draw, so it costs just one cell and the
padlock still fits beside the caption.

<details>
<summary>Read the full function</summary>

```c
static void draw_device_status(void) {
    /* Read across the strip at y = 209. Coordinates are horizontal
     * centers for icons and left edges for text or bars.
     *
     *   216  230          312  323   364  390           450  456
     *    |    |            |    |     |    [60 pixels    )    |
     *   jack Headphones   lock HOLD  Vol   [fill  | rest )   15
     *                                    or mute + Muted
     *
     * At step 15, the fill stops just before x = 420. At step zero
     * the empty meter is still meaningful. Unknown volume hides it. */
    /* A disconnected wired jack normally means the built-in speakers.
     * Leave unknown readings blank. HOLD is visible only while engaged. */
    if (device.headphones == 1) {
        framebuffer_icon(ICON_HEADPHONES, 216, 209);
        framebuffer_text(230, 205, ui.headphones, GRAY);
    }
    /* Only a confirmed disconnected jack implies speakers. An error code
     * must leave both labels absent. */
    else if (device.headphones == 0) {
        framebuffer_icon(ICON_SPEAKER, 216, 209);
        framebuffer_text(230, 205, ui.speakers, GRAY);
    }
    /* HOLD can accompany either output device. Test it independently of
     * the jack label. */
    if (device.hold) {
        framebuffer_icon(ICON_LOCK, 312, 209);
        framebuffer_text(323, 205, ui.hold, ACCENT);
    }

    /* Mute is a system flag, distinct from a volume setting of zero.
     * Neither mute nor a missing reading should draw a misleading level. */
    if (device.volume == PSP_VOLUME_MUTED) {
        framebuffer_icon(ICON_MUTE, 410, 209);
        framebuffer_text(423, 205, ui.muted, ACCENT);
        /* Muted already describes the output. Leave before the numeric
         * meter can overwrite that message. */
        return;
    }
    /* Reject an unknown or out-of-range reading before scaling it into a
     * width. */
    if (device.volume < 0 || device.volume > PSP_VOLUME_STEPS) return;

    /* Use two pixels per volume step so the lock and output name fit
     * together. At 15, half the 60-pixel fill is visible. %2d reserves
     * two digits and the final zero needs one more byte. */
    char level[3];
    snprintf(level, sizeof(level), "%2d", device.volume);
    framebuffer_text(364, 205, ui.volume, GRAY);
    /* At level zero the entire 60 × 5 track is visible. Supply the
     * usual empty gray track if the page did not load. */
    if (!framebuffer_background(BACKGROUND_VOLUME_TRACK, 390, 206)) {
        framebuffer_fill_rect(390, 206, PSP_VOLUME_STEPS * 2, 5, 0xffe7e4e1);
    }
    /* Each hardware step exposes two columns. At volume 15 the first
     * 30 columns appear, leaving the right half of the track exposed. */
    int filled = device.volume * 2;
    /* Without a usable sheet, a solid meter still reports the true level. */
    if (!framebuffer_strip(BACKGROUND_VOLUME_FILL, 390, 206, 0, filled))
        framebuffer_fill_rect(390, 206, filled, 5, ACCENT);
    framebuffer_text(456, 205, level, INK);
}
```

</details>

### [`module_start`](../src/modules/system/volume_reader.c#L35)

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

### [`module_stop`](../src/modules/system/volume_reader.c#L53)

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

### [`psplayer_system_volume`](../src/modules/system/volume_reader.c#L70)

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
volume, in that order. Ready shows Muted. Play shows headphones and
18 of 30 steps, so 36 of the 60 pixels should fill. Pause shows the
full bar and a padlock. The simulated switch only affects the reading
used to draw the screen. Press Cross again to finish the song. Once
the queue clears, the whole frame must match the empty player.

<details>
<summary>Read the full function</summary>

```c
PspStatus __wrap_psp_status_read(int hold) {
    /* Select each example by the state observed by the main thread. */
    (void)hold;
    PlaybackState state = mp3_state();
    /* The piano frame uses a partial bar with the headphones plugged in. */
    if (state == PLAYBACK_PLAYING) return (PspStatus){1, 0, 18};
    /* Pause leaves the meter visible long enough to check the full bar and padlock. */
    if (state == PLAYBACK_PAUSED) return (PspStatus){0, 1, PSP_VOLUME_STEPS};
    /* Ready and intermediate states show a muted speaker output. */
    return (PspStatus){0, 0, PSP_VOLUME_MUTED};
}
```

</details>
