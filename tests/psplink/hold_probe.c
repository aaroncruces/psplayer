/**
 * @file hold_probe.c
 * @brief Try touching HOLD while the display is bright, dim and black.
 *
 * Run psplayer-hold.prx from a private test folder with default controls.
 * The linker sends the player's controller calls here. Each successful
 * read keeps the PSP's timing but replaces the buttons with a script.
 * Main draws normally. On our next call we can see which picture main
 * chose and whether a simulated shoulder press moved to another tab.
 *
 * Only this test keeps counters across frames. After the final release
 * it writes hold-test.txt once beside the test program and requests a normal shutdown.
 * A missing report means the run cannot be verified. A private folder
 * also keeps the normal exit save away from the listener's bookmark.
 */
#include "state/app_state.h"
#include "lib/init_subsystems/psp_callbacks.h"
#include <pspctrl.h>
#include <pspthreadman.h>
#include <stdio.h>

/**
 * @brief Wait for a genuine sample before changing its buttons.
 *
 * The linker's __real_ name calls the SDK directly. Calling the ordinary
 * name here would send the request right back to this test forever.
 * @param pad Player storage for the next controller reading.
 * @param count Number of samples requested, always one here.
 * @return The SDK sample count, zero for no sample or a negative error.
 */
extern int __real_sceCtrlReadBufferPositive(SceCtrlData *pad, int count);

/**
 * @brief Replay brief switch glitches and measure the player's response.
 *
 * A false lock lasts one reading. During a real lock every twentieth
 * reading briefly reports open with R pressed. If a glitch resets the
 * ten-second timer, the screen never goes black. Even one unwanted tab
 * change counts as a failure. After twelve seconds we genuinely unlock
 * and try R on the first turn when the picture has returned.
 *
 * @param pad Borrowed sample. Only its button bits change on success.
 * @param count Number of samples requested by controls_read().
 * @return Unchanged SDK result so failed reads still reach the player.
 */
int __wrap_sceCtrlReadBufferPositive(SceCtrlData *pad, int count) {
    /* Zeroed once at launch. Times are microseconds from the first good
     * read. Zero for a transition means we have yet to see it. */
    static unsigned int turn, start, dim, dark, release, wake;
    /* Count actual test pulses and unexpected frames before reporting. */
    static unsigned int glitches, dark_glitches, errors;
    int readings = __real_sceCtrlReadBufferPositive(pad, count);
    /* No valid destination means no step or change to the script. */
    if (readings != 1) return readings;
    unsigned int now = sceKernelGetSystemTimeLow();
    /* Take the origin once. Unsigned subtraction tolerates clock wrap. */
    if (!turn) start = now;
    unsigned int elapsed = now - start;
    turn++;
    pad->Buttons = 0;

    /* Give startup a second. One lock pulse must leave the screen lit. */
    if (elapsed < 1000000u) {
        /* Even a single wrong frame would look like a flash. */
        if (app_state.hold != HOLD_OPEN) errors++;
        /* The following turn supplies a release without a real lock. */
        if (turn == 5) pad->Buttons = PSP_CTRL_HOLD;
    } else if (elapsed < 12000000u) {
        /* Observe each transition only once, even if it later reverses. */
        if (!dim && app_state.hold == HOLD_DIM) dim = elapsed;
        /* A steady lock should reach black about ten seconds after dim. */
        if (!dark && app_state.hold == HOLD_DARK) dark = elapsed;
        /* After dim, any bright frame is wrong. Once black, dim is too. */
        if ((dim && app_state.hold == HOLD_OPEN) ||
            (dark && app_state.hold != HOLD_DARK)) errors++;
        /* Interrupt a settled lock for one sample at a time. */
        if (dim && elapsed < 11800000u && turn % 20 == 0) {
            pad->Buttons = PSP_CTRL_RTRIGGER;
            glitches++;
            /* At least one pulse must test a genuinely black screen. */
            if (dark) dark_glitches++;
        } else {
            /* Between glitches the switch stays down. */
            pad->Buttons = PSP_CTRL_HOLD;
        }
    } else if (!wake && elapsed < 13000000u) {
        /* Leave HOLD clear and allow up to a second for the picture. */
        if (!release) release = elapsed;
        /* A fresh R as soon as main wakes must switch to Playlist. */
        if (app_state.hold == HOLD_OPEN) {
            wake = elapsed;
            pad->Buttons = PSP_CTRL_RTRIGGER;
        }
    } else {
        /* The next turn shows whether R worked. Record raw times so
         * the reader can see the cost of waiting for the next frame. */
        FILE *report = fopen("hold-test.txt", "w");
        /* Even an unwritable test folder must allow a normal exit. */
        if (report) {
            fprintf(report, "dim=%u dark=%u release=%u wake=%u pulses=%u black_pulses=%u errors=%u playlist=%d\n",
                    dim, dark, release, wake, glitches, dark_glitches, errors,
                    app_state.active_screen == PLAYLIST);
            fclose(report);
        }
        psp_request_exit();
    }
    /* Only the final deliberate press may leave Now Playing. */
    if (!wake && app_state.active_screen != AUDIO_PLAYER) errors++;
    /* Main receives the edited buttons through its usual one-sample call. */
    return readings;
}
