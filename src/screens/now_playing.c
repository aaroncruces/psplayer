/**
 * @file
 * @brief Translate Now Playing button presses and draw one complete frame.
 *
 * This screen borrows the queue, track data and playback status. It owns
 * no decoder or image allocations. The main loop controls when to redraw.
 */
#include "now_playing.h"
#include "audio/folder_queue.h"
#include "audio/mp3_player.h"
#include "audio/track_info.h"
#include "lib/graphics/framebuffer.h"
#include "lib/psp_status.h"
#include "screens/file_browser_screen.h"
#include "state/app_state.h"

#include <pspctrl.h>
#include <stdio.h>
#include <string.h>

/* These are packed 0xAABBGGRR pixels. Ink and gray separate primary and
 * secondary labels. Blue highlights actions against white. */
#define INK 0xff392817
#define GRAY 0xff776757
#define BLUE 0xffce6511
#define WHITE 0xffffffff

/* The UI owns the last sample across frames. Start with no jack or
 * volume reading so a failed initial controller read shows no guess. */
static PspStatus device = {-1, 0, PSP_VOLUME_UNKNOWN};

/**
 * @brief Request a redraw only when a visible device reading changes.
 * @param buttons Current button bits, including the physical HOLD switch.
 * @return 1 for a changed sample, 0 if unchanged or between samples.
 */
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

/**
 * @brief Handle one action in priority order. Back and shoulder presses take
 *        precedence over playback commands.
 * @param pressed Bitmask of newly pressed PSP buttons for one UI update.
 * @return 1 for a new screen or track, 0 when playback status alone suffices.
 */
int now_playing_update(unsigned int pressed) {
    /* The first matching action wins if two buttons rise together.
     * The main loop returns after this call so Square cannot also pause. */
    if (pressed & (PSP_CTRL_CIRCLE | PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) {
        /* Restore the browser's previous rows or load the initial list when
         * the app started directly in the demo. */
        file_browser_resume();
        app_state.active_screen = FILE_BROWSER;
        /* The browser replaces the whole screen, even with no rows. */
        return 1;
    } else if (pressed & PSP_CTRL_SQUARE) {
        /* Stop releases playback but keeps the selection for another Cross. */
        mp3_stop();
    } else if (pressed & PSP_CTRL_CROSS) {
        /* Cross preserves position while playing or paused. During loading
         * ignore it to avoid restarting a worker that has just launched.
         * All other states start the selection from the beginning. */
        PlaybackState state = mp3_state();
        if (state == PLAYBACK_PLAYING || state == PLAYBACK_PAUSED) mp3_toggle_pause();
        else if (state != PLAYBACK_LOADING) folder_queue_play();
    } else if (pressed & PSP_CTRL_LEFT) {
        /* A signed step of -1 or +1 lets the queue enforce both boundaries. */
        return folder_queue_skip(-1);
    } else if (pressed & PSP_CTRL_RIGHT) {
        /* A rejected skip at the end leaves the display unchanged. */
        return folder_queue_skip(1);
    }
    /* Main compares playback after input. A pause, stop or replay can
     * change the status without changing the selected song. */
    return 0;
}

/* LCD coordinates shared by the cover, its frame and the fallback. */
#define COVER_X 19
#define COVER_Y 47

/**
 * @brief Draw the border, shadow and either the thumbnail or a placeholder.
 * @param track Borrowed record valid throughout this draw call.
 *
 * The thumbnail occupies the top left of its padded GPU texture.
 * Screen width, texture stride and framebuffer stride are independent.
 */
static void draw_cover(const TrackInfo *track) {
    /* Paint the larger shadow first, then a narrower border behind the
     * square image. All dimensions here are screen pixels. */
    framebuffer_fill_rect(COVER_X - 1, COVER_Y, COVER_SIZE + 4, COVER_SIZE + 4, 0xffd7d2cc);
    framebuffer_fill_rect(COVER_X - 1, COVER_Y - 1, COVER_SIZE + 2, COVER_SIZE + 2, 0xff908377);
    /* Sample only the visible square, skipping the rest of each row.
     * A missing pointer selects a text placeholder. */
    if (track->cover) {
        framebuffer_draw_region(COVER_X, COVER_Y, track->cover);
    } else {
        framebuffer_fill_rect(COVER_X, COVER_Y, COVER_SIZE, COVER_SIZE, 0xffe8e4df);
        framebuffer_text(77, 127, "PSPlayer", GRAY);
    }
}

/**
 * @brief Convert playback time to minutes, seconds and a filled bar.
 * @param duration Whole seconds from TLEN, or zero for unknown duration.
 * @param elapsed Whole seconds submitted to the PSP audio API.
 */
static void draw_progress(unsigned int duration, unsigned int elapsed) {
    /* Format one time at a time into a local string. Division gives minutes
     * and the remainder gives seconds from 00 through 59. */
    char text[24];
    snprintf(text, sizeof(text), "%02u:%02u", elapsed / 60, elapsed % 60);
    framebuffer_text(19, 231, text, INK);
    /* A zero duration means the tag supplied no usable length. The elapsed
     * clock still works and the total becomes a placeholder. */
    if (duration) snprintf(text, sizeof(text), "%02u:%02u", duration / 60, duration % 60);
    else strcpy(text, "--:--");
    framebuffer_text(423, 231, text, GRAY);
    /* The 350-pixel outline leaves 348 pixels inside. At 47 of 94
     * seconds the fill is 174 pixels. Guard zero and cap late audio at
     * the right edge because the metadata is only an estimate. */
    int width = duration ? (elapsed >= duration ? 348 : (int)(348 * elapsed / duration)) : 0;
    framebuffer_fill_rect(65, 230, 350, 10, 0xffb9aea6);
    framebuffer_fill_rect(66, 231, 348, 8, 0xffe7e4e1);
    framebuffer_fill_rect(66, 231, width, 8, BLUE);
    framebuffer_fill_rect(66, 231, width, 3, 0xffec933b);
}

/**
 * @brief Draw the cached output, HOLD and system volume below the controls.
 */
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

/**
 * @brief Combine cached track data with live audio counters. Leave
 *        presentation to the main loop.
 */
void now_playing_render(void) {
    /* Borrow the selected record and the playback sample that triggered
     * this frame. The audio thread can continue while we draw. */
    const TrackInfo *track = &app_state.track;
    PlaybackState state = app_state.playback;
    /* Indexed by PlaybackState. Keep the order in sync with mp3_player.h
     * and the browser's status strip if a new state is added. */
    const char *states[] = {"Ready", "Loading", "Playing", "Paused", "Finished", "Cannot play"};
    /* Reuse the same terminated buffer for the queue position and each text
     * field after drawing the preceding string. */
    char text[48];
    framebuffer_clear(WHITE);
    /* Paint 30 horizontal strips. The base intensity c decreases by two per
     * row and the small channel offsets give the header a cool tint. */
    for (int y = 0; y < 30; ++y) {
        unsigned int c = 251 - 2 * y;
        framebuffer_fill_rect(0, y, 480, 1, framebuffer_rgb(c, c + 1, c + 4));
    }
    framebuffer_fill_rect(0, 30, 480, 1, 0xff9c938b);
    framebuffer_text(15, 11, states[state], BLUE);
    framebuffer_text(201, 11, "Now Playing", INK);
    /* Align the end of the queue label at x = 465 by subtracting its full
     * width, seven pixels per byte. */
    snprintf(text, sizeof(text), "%d of %d", app_state.queue.position, app_state.queue.count);
    framebuffer_text(465 - 7 * (int)strlen(text), 11, text, INK);

    draw_cover(track);
    snprintf(text, sizeof(text), "%.35s", track->title);
    /* The SDK bitmap font advances seven pixels per byte. Limit each
     * line to 35 bytes and offset a second title pass by one pixel for weight. */
    framebuffer_text(208, 72, text, INK);
    framebuffer_text(209, 72, text, INK);
    /* A zero first byte marks an empty artist. Use a display-only fallback
     * without changing the stored tag. */
    snprintf(text, sizeof(text), "%.35s", track->artist[0] ? track->artist : "Unknown artist");
    framebuffer_text(208, 95, text, BLUE);
    snprintf(text, sizeof(text), "%.35s", track->album);
    framebuffer_text(208, 114, text, GRAY);
    framebuffer_fill_rect(208, 142, 250, 1, 0xffe9e5e1);
    framebuffer_text(208, 170, "< Prev", GRAY);
    framebuffer_text(416, 170, "Next >", GRAY);
    framebuffer_fill_rect(279, 159, 108, 30, BLUE);
    framebuffer_fill_rect(280, 160, 106, 1, 0xfff6bc71);
    /* Point at a literal for the current action. The default label covers
     * Ready, Loading and Error, although input ignores Cross while loading. */
    const char *action = state == PLAYBACK_PLAYING ? "X  Pause" :
                         state == PLAYBACK_PAUSED ? "X  Resume" :
                         state == PLAYBACK_FINISHED ? "X  Replay" : "X  Play";
    /* Subtract half the text width to center the action at x = 333. */
    framebuffer_text(333 - 7 * (int)strlen(action) / 2, 170, action, WHITE);
    draw_device_status();
    draw_progress(track->duration, app_state.elapsed);
    framebuffer_fill_rect(0, 250, 480, 22, 0xfff3f0ed);
    framebuffer_text(18, 257, "O  Files", GRAY);
    framebuffer_text(198, 257, "Square  Stop", GRAY);
    framebuffer_text(383, 257, "START  Exit", GRAY);
}
