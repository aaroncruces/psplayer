/**
 * @file now_playing.c
 * @brief Show the selected song and handle the controls on Now Playing.
 *
 * Think of the screen as three sources of information. The file reader
 * supplies a title, artist, album and picture. The audio thread reports
 * progress. The PSP itself tells us about HOLD, headphones and, in the build
 * with a volume reader, the system volume.
 *
 * Main checks hardware changes through now_playing_poll() and sends new
 * actions to now_playing_update(). When something visible changes,
 * now_playing_render() draws a complete picture from the answers already
 * received. The song can keep playing while this screen is hidden.
 * The Classic icons are already in video memory. Each physical key
 * identifies a control, while the blue symbols show playback actions.
 * Both tabs start with the same navigation bar. Before a song is chosen,
 * draw only the empty message below it. Stop preserves the selected track.
 * The header, body, footer and controls share two pages with Browse.
 * The first header draw requests both player pages from RAM. The
 * clock can then change without reopening files or decoding an image.
 */
#include "now_playing.h"
#include "tab_bar.h"
#include "audio/folder_queue.h"
#include "audio/mp3_player.h"
#include "audio/track_info.h"
#include "song_badges.h"
#include "lib/graphics/framebuffer.h"
#include "lib/psp_status.h"
#include "screens/file_browser_screen.h"
#include "state/app_state.h"

#include <stdio.h>
#include <string.h>

/* The title and secondary labels have separate colors. The accent
 * also fills the live meters. Only the center caption uses the button
 * color. The physical Cross image always keeps its own artwork. */
#define INK theme_colors[COLOR_PLAYER_INK]
#define GRAY theme_colors[COLOR_PLAYER_MUTED]
#define ACCENT theme_colors[COLOR_PLAYER_ACCENT]
#define BUTTON_TEXT theme_colors[COLOR_PLAYER_BUTTON]

/* Keep the last device readings between calls. They are only for this
 * screen. The music can play independently of when we last drew the
 * volume bar. */
static PspStatus device = {-1, 0, PSP_VOLUME_UNKNOWN};

/**
 * @brief Check whether the headphones, HOLD switch or volume display
 *        changed.
 *
 * These values can change without any of the navigation buttons going down.
 * We check right away, then skip five calls and check on the sixth. At about
 * 60 calls per second that gives about ten checks per second. A switch
 * change triggers an immediate check, including the first turn after wake.
 *
 * @param hold 1 while HOLD is on, 0 after release, even on a quiet turn.
 * @return 1 for a changed sample, 0 if unchanged or between samples.
 */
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

/**
 * @brief Apply one playback or navigation action on Now Playing.
 *
 * Cross means Pause while playing, Resume while paused and Play or Replay
 * when stopped or finished. A second Cross while the file is still opening
 * should not start the whole job again. Square stops. Left and Right choose
 * neighbors. Circle or a shoulder button takes you to Files.
 *
 * controls_read() resolves simultaneous presses before this call. For
 * example, Square and Cross together give us just the Stop action.
 *
 * @param action The single request chosen for Now Playing on this turn.
 * @return 1 for a new screen or track, 0 when playback status alone suffices.
 */
int now_playing_update(InputAction action) {
    /* Back returns to browsing without stopping the song. Other actions
     * stay on this screen and operate on the current selection. */
    if (action == ACTION_BACK) {
        /* Restore the browser's previous rows or load the initial list when
         * the app started directly in the demo. */
        file_browser_resume();
        app_state.active_screen = FILE_BROWSER;
        /* The browser replaces the whole screen, even with no rows. */
        return 1;
    } else if (!app_state.queue.count) {
        /* No path exists for Play or Skip. Back has already been handled
         * so an empty player cannot trap the listener or start a worker. */
        return 0;
    } else if (action == ACTION_STOP) {
        /* Square stops the current attempt but leaves the folder selection
         * available for replay. */
        /* A stopped song always replays from the beginning. */
        app_state.resume_seconds = 0;
        mp3_stop();
    } else if (action == ACTION_PLAY_PAUSE) {
        /* Cross has different meanings depending on whether a worker already
         * owns the selected song. */
        PlaybackState state = mp3_state();
        /* Playing and Paused share one toggle that preserves position. */
        if (state == PLAYBACK_PLAYING || state == PLAYBACK_PAUSED) mp3_toggle_pause();
        /* Loading already has a pending request. Ignore Cross until it
         * completes. All remaining states can replay the saved selection. */
        else if (state != PLAYBACK_LOADING) folder_queue_play();
    } else if (action == ACTION_PREVIOUS) {
        /* Left asks for the preceding track. The queue returns zero at the
         * beginning so the screen stays put.
         * A signed step of -1 or +1 lets the queue enforce both boundaries. */
        return folder_queue_skip(-1);
    } else if (action == ACTION_NEXT) {
        /* Right uses the same boundary rule at the far end of the folder.
         * A rejected skip at the end leaves the display unchanged. */
        return folder_queue_skip(1);
    }
    /* A command like Pause does not need to repaint here. Main compares
     * the old and new playback states after handling input, so the same
     * change will still get a frame. */
    return 0;
}

/* LCD coordinates shared by the cover, its frame and the fallback. */
#define COVER_X 19
#define COVER_Y 47

/**
 * @brief Draw the picture frame and fill it with artwork or the placeholder.
 *
 * The photo starts at LCD position (19, 47). The shadow and border extend
 * past that square. Drawing them first lets us put the photograph on top.
 * While a cover is loading or if the folder has none, fill exactly the same
 * space so the rest of the layout stays still.
 *
 * @param track The current song. The picture must stay available while the
 *        chip draws it.
 * @param themed True when the body PNG already supplied the frame and shadow.
 */
static void draw_cover(const TrackInfo *track, int themed) {
    /* The three layers share a corner area. Draw the largest first.
     * Each end below is just outside the rectangle.
     *
     *   layer         start       size        end
     *   shadow       (18,47)    172 × 172   (190,219)
     *     border     (18,46)    170 × 170   (188,216)
     *       picture  (19,47)    168 × 168   (187,215)
     *
     * At x = 187 you see the right border. At x = 188 and 189 the
     * shadow is still visible. The placeholder fits the picture area. */
    /* The body PNG already includes this complete stack. Recreate it
     * only for a missing page, keeping the picture at exactly (19, 47). */
    if (!themed) {
        framebuffer_fill_rect(COVER_X - 1, COVER_Y, COVER_SIZE + 4, COVER_SIZE + 4, 0xffd7d2cc);
        framebuffer_fill_rect(COVER_X - 1, COVER_Y - 1, COVER_SIZE + 2, COVER_SIZE + 2, 0xff908377);
        framebuffer_fill_rect(COVER_X, COVER_Y, COVER_SIZE, COVER_SIZE, 0xffe8e4df);
    }
    /* Sample only the visible square, skipping the rest of each row.
     * A missing pointer selects a text placeholder. */
    if (track->cover) {
        framebuffer_draw_region(COVER_X, COVER_Y, track->cover);
    } else {
        /* Pending, missing and unusable artwork all use this same fallback. No
         * file lookup runs during rendering. */
        framebuffer_text(77, 127, "PSPlayer", GRAY);
    }
}

/**
 * @brief Show the time played and how much of the song is left.
 *
 * The audio thread knows how many seconds it has sent to the PSP. The total
 * length is a separate piece of text inside some MP3s. We can always show
 * elapsed time. We can only calculate a fraction when the total is known.
 * That is why you can see a moving clock beside an empty bar.
 *
 * @param duration Whole seconds from TLEN, or zero for unknown duration.
 * @param elapsed Whole seconds from the saved position or live playback clock.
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
    /* A missing duration means unknown length. Show dashes so the user can
     * distinguish it from a zero-second recording. */
    else strcpy(text, "--:--");
    framebuffer_text(423, 231, text, GRAY);
    /* The one-pixel border at each end leaves 348 pixels to fill. At 47
     * of 94 seconds we fill 174. Read the outer question mark first.
     * Unknown length gives zero. Otherwise the inner question mark caps
     * the bar at 348 if the song outlasts its tag. Multiply before
     * dividing so integer division does not turn 47/94 into zero. */
    int width = duration ? (elapsed >= duration ? 348 : (int)(348 * elapsed / duration)) : 0;
    /* Inside the border we paint the entire track gray, then cover
     * the played part with blue. The last fill lightens its top 3 rows.
     *
     *    00:47    66                240                414    01:34
     *             ┌──────────────────┬──────────────────┐
     *             │ 174 blue pixels  │ 174 gray pixels  │
     *             └──────────────────┴──────────────────┘
     *
     * For an unknown duration, both blue fills have zero width.
     * The renderer skips them and leaves the whole bar gray. */
    /* Restore the gray track and its one-pixel border if the PNG
     * is absent. The moving fill has the same origin in either case. */
    if (!framebuffer_background(BACKGROUND_PROGRESS_TRACK, 65, 230)) {
        framebuffer_fill_rect(65, 230, 350, 10, 0xffb9aea6);
        framebuffer_fill_rect(66, 231, 348, 8, 0xffe7e4e1);
    }
    framebuffer_fill_rect(66, 231, width, 8, ACCENT);
    framebuffer_fill_rect(66, 231, width, 3, theme_colors[COLOR_PROGRESS_LIGHT]);
}

/**
 * @brief Show the sound output, HOLD and a trustworthy volume reading.
 *
 * Think of a PSP muted at volume 15. The saved number is still 15, but
 * drawing a half-full bar would hide the reason you hear nothing. We show
 * Muted instead. A level of zero and an unavailable reading have their own
 * outcomes, an empty meter and no meter.
 */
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
        framebuffer_text(323, 205, "HOLD", ACCENT);
    }

    /* Mute is a system flag, distinct from a volume setting of zero.
     * Neither mute nor a missing reading should draw a misleading level. */
    if (device.volume == PSP_VOLUME_MUTED) {
        framebuffer_icon(ICON_MUTE, 410, 209);
        framebuffer_text(423, 205, "Muted", ACCENT);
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
    /* At level zero the entire 60 × 5 track is visible. Supply the
     * usual empty gray track if the page did not load. */
    if (!framebuffer_background(BACKGROUND_VOLUME_TRACK, 390, 206)) {
        framebuffer_fill_rect(390, 206, PSP_VOLUME_STEPS * 2, 5, 0xffe7e4e1);
    }
    framebuffer_fill_rect(390, 206, device.volume * 2, 5, ACCENT);
    framebuffer_text(456, 205, level, INK);
}

/**
 * @brief Draw the title bar, song information, controls and clock for one
 *        frame.
 *
 * Follow the calls from top to bottom as if looking at the screen. The
 * line above the title reports the current state. The blue button names the next
 * available action. During a skip this line can say Loading, but the
 * next action is still Pause once the new song starts. Cross remains
 * inactive while the audio thread is opening the song.
 *
 * The main loop has already gathered the information for this frame. All the
 * drawing calls use those same values so a song change cannot put the new
 * title next to the old artist.
 */
void now_playing_render(void) {
    /* Both screens use the same tab positions and L/R hints. The bar
     * also selects this tab's palette before we read any colors. */
    int themed = tab_bar_render();
    /* Only an empty queue means no song. A stopped song still has its
     * title, artwork and Play action. Avoid drawing an invented 0 of 0,
     * timers, controls or a cover when there has been no selection. */
    if (!app_state.queue.count) {
        /* The player header ends before y = 31. Fill all 241 remaining
         * rows to hide old list entries. Sixteen letters at a seven-pixel
         * advance span 112 pixels, leaving (480 - 112) / 2 = 184 at left. */
        framebuffer_fill_rect(0, 31, 480, 241, theme_colors[COLOR_PLAYER_EMPTY]);
        framebuffer_text(184, 147, "No song selected", INK);
        return;
    }
    /* Map the drawing calls below to a single 480 × 272 frame.
     * Numbers down the left are y coordinates. The gaps are intentional.
     *
     *     0 ┌───────────────────────────────────────────────────┐
     *       │       Browse         │     Now Playing       L R  │
     *    30 ├───────────────────────────────────────────────────┤
     *    47 │  ┌──────────────────┐    Playing         2 of 8   │
     *    72 │  │                  │    Title                    │
     *    95 │  │   168 × 168      │    Artist                   │
     *   114 │  │   at (19,47)     │    Album                    │
     *   132 │  │                  │    ! 48k FLAC                │
     *   159 │  │                  │    Prev   [ X Pause ]  Next │
     *   209 │  │                  │    Output    HOLD    Volume │
     *   215 │  └──────────────────┘                             │
     *   230 │  00:47   [==============              ]    01:34  │
     *   250 ├───────────────────────────────────────────────────┤
     *   261 │  Browse               Stop                   Exit │
     *   271 └───────────────────────────────────────────────────┘
     *
     * Paint the three opaque bands first. Later draws overlap them. The
     * Cross key and its label cover part of the blue rectangle. */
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
    /* The three opaque bands replace every pixel of the previous
     * screen, including an old cover. Each end below is excluded.
     *
     *   texture rows       LCD rows      contents
     *   B   0..30           [0,31)       tabs and four rows of padding
     *   A   0..218         [31,250)      frame, empty cover and body
     *   A 219..240        [250,272)      control hints background
     */
    /* The header requests both pages together. Only use the body
     * and footer when the whole set is available. Otherwise recreate
     * all bands so stale Browse rows can never show through. */
    if (themed) {
        framebuffer_background(BACKGROUND_NOW_PLAYING_BODY, 0, 31);
        framebuffer_background(BACKGROUND_NOW_PLAYING_FOOTER, 0, 250);
    } else {
        /* The shared bar already supplied a clean white screen.
         * Add the rule between the metadata and controls, then the footer. */
        framebuffer_fill_rect(208, 142, 250, 1, 0xffe9e5e1);
        framebuffer_fill_rect(0, 250, 480, 22, 0xfff3f0ed);
    }
    /* Keep playback state above the song title, leaving the top bar
     * identical on both tabs. State also indexes the labels above. */
    static const ThemeIcon symbols[] = {
        ICON_STOP, ICON_PLAY, ICON_PLAY, ICON_PAUSE, ICON_REPLAY, ICON_STOP
    };
    framebuffer_icon(symbols[state], 218, 50);
    framebuffer_text(234, 46, states[state], ACCENT);
    /* Keep the right edge fixed as the song count grows. Each letter
     * advances seven pixels, so a six-character label starts 42 pixels to
     * the left of 458. */
    snprintf(text, sizeof(text), "%d of %d", app_state.queue.position, app_state.queue.count);
    framebuffer_text(458 - 7 * (int)strlen(text), 46, text, INK);

    draw_cover(track, themed);
    snprintf(text, sizeof(text), "%.35s", track->title);
    /* The PSP font advances seven pixels per byte. Limit each
     * line to 35 bytes and offset a second title pass by one pixel for weight. */
    framebuffer_text(208, 72, text, INK);
    framebuffer_text(209, 72, text, INK);
    /* A zero in the first byte means an empty artist. Use a display-only fallback
     * without changing the stored tag. */
    snprintf(text, sizeof(text), "%.35s", track->artist[0] ? track->artist : "Unknown artist");
    framebuffer_text(208, 95, text, ACCENT);
    snprintf(text, sizeof(text), "%.35s", track->album);
    framebuffer_text(208, 114, text, GRAY);
    /* A 10-pixel strip occupies [127,137) above the rule on line 142.
     * Start at 208 with the CPU alert for FLAC or ATRAC1. For WAV and
     * native codecs move the two labels left by the unused chip and its gap. */
    int badges_x = (track->format == AUDIO_FLAC || track->format == AUDIO_AT1) ? 208 : 194;
    song_badges(track->format, track->rate, 0, badges_x, 132);
    /* Pair each physical direction with its playback action. The center
     * button stays blue, with the same Cross key used to open a song. */
    framebuffer_icon(ICON_LEFT, 218, 174);
    framebuffer_icon(ICON_RIGHT, 448, 174);
    framebuffer_icon(ICON_PREVIOUS, 245, 174);
    framebuffer_icon(ICON_NEXT, 421, 174);
    /* The 108 × 30 button stays fixed even as its caption changes.
     * Without its picture, draw the blue face and top highlight. */
    if (!framebuffer_background(BACKGROUND_PLAYBACK_BUTTON, 279, 159)) {
        framebuffer_fill_rect(279, 159, 108, 30, ACCENT);
        framebuffer_fill_rect(280, 160, 106, 1, 0xfff6bc71);
    }
    /* A skip goes through Playing → Loading → Playing. Using Play in
     * the middle would move Cross three pixels right for a frame and
     * then back again. Keep Pause in both states, including repeated
     * skips. The status above the title still reports Loading until sound starts.
     *
     * Each line below pairs a state with the next available action.
     * Stop returns to Idle. A failed open allows a retry with Play. */
    static const char *const actions[] = {
        [PLAYBACK_IDLE]     = "Play",
        [PLAYBACK_LOADING]  = "Pause",
        [PLAYBACK_PLAYING]  = "Pause",
        [PLAYBACK_PAUSED]   = "Resume",
        [PLAYBACK_FINISHED] = "Replay",
        [PLAYBACK_ERROR]    = "Play"
    };
    /* A restored song is silent like Ready, but Cross continues from
     * the displayed time. Square clears that time and brings back Play. */
    const char *action = (state == PLAYBACK_IDLE || state == PLAYBACK_ERROR) && app_state.resume_seconds
        ? "Resume" : actions[state];
    /* Center the pair at x = 333, allowing 26 pixels for the key and gap. */
    int left = 333 - (26 + 7 * (int)strlen(action)) / 2;
    /* For Pause, 26 + 5 × 7 = 61 pixels. Integer division gives a
     * left edge of 333 - 30 = 303. The label starts at 329.
     *
     *   279             313       329                 387
     *    ┌───────────────┬─────────┬───────────────────┐
     *    │               X         Pause               │
     *    └─────────────────────────────────────────────┘
     *                    ↑         ↑
     *               icon center   first letter
     *
     * Resume has an extra letter. Recompute both positions together. */
    framebuffer_icon(ICON_CROSS, left + 10, 174);
    framebuffer_text(left + 26, 170, action, BUTTON_TEXT);
    draw_device_status();
    draw_progress(track->duration, app_state.elapsed);
    /* A 20-pixel cell centered at 261 stays inside the 22-pixel footer. */
    framebuffer_icon(ICON_CIRCLE, 23, 261);
    framebuffer_icon(ICON_SQUARE, 218, 261);
    framebuffer_icon(ICON_SELECT, 417, 261);
    framebuffer_text(38, 257, "Browse", GRAY);
    framebuffer_text(233, 257, "Stop", GRAY);
    framebuffer_text(439, 257, "Exit", GRAY);
}
