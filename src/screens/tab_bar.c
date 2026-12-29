/**
 * @file tab_bar.c
 * Control examples use the defaults. The renderer looks up the physical
 * key for each action at draw time, using the map loaded at startup.
 * @brief Keep four destinations visible while the listener moves between them.
 *
 * Press R on Now Playing. Main selects Playlist and draws the collection list.
 * This file gives Playlist the blue underline while keeping the other three
 * captions in place. The same screen number chooses the caption, its color
 * and the position. Nothing here changes the song or owns a texture.
 *
 * Call this on the main thread at the beginning of a frame. The first GPU
 * draw selects a complete set of images and its text colors. If any page
 * is missing, replace the old picture with a clean built-in background.
 */
#include "state/language.h"
#include "tab_bar.h"
#include "lib/graphics/framebuffer.h"
#include "state/app_state.h"
#include <string.h>

/**
 * @brief Draw the four captions and the two shoulder hints.
 *
 * Leave 40 pixels at each end for the physical shoulder buttons.
 * The four captions share the middle 400 pixels equally. Playlist
 * starts at 40 + 100 = 140. Its eight letters use 56 pixels, so
 * (100 - 56) / 2 leaves 22 pixels on each side of the text.
 *
 * @verbatim
 *     x 0   40          140       240       340       440   480
 *   y 0 | L | Now Playing | Playlist | Browse | Settings | R |
 *    25 |   |             |==========|        |          |   |
 *    27 +---+-------------+----------+--------+----------+---+
 *             All right and bottom coordinates are excluded.
 * @endverbatim
 *
 * @return 1 if the body can use theme images, 0 if it needs solid fills.
 */
int tab_bar_render(void) {
    /* The field addresses stay fixed when the language changes. The enum ties each label
     * to the same position that main uses for shoulder navigation. */
    static const char *const labels[SCREEN_COUNT] = {
        [AUDIO_PLAYER] = ui.now_playing, [PLAYLIST] = ui.playlist,
        [FILE_BROWSER] = ui.browse, [SETTINGS] = ui.settings
    };
    enum { LEFT = 40, WIDTH = (480 - 2 * LEFT) / SCREEN_COUNT };
    int active = app_state.active_screen;
    int left = LEFT + active * WIDTH;
    /* All three lists share row pictures. Only the player needs its
     * own page for the large cover and playback controls. */
    int list = active != AUDIO_PLAYER;
    ThemeBackground bar = list ? BACKGROUND_BROWSE_TABS : BACKGROUND_NOW_PLAYING_HEADER;
    int themed = framebuffer_tab_header(bar, left, WIDTH);
    /* Select the colors after the upload so a damaged file also
     * falls back to legible text and a matching underline. */
    unsigned int accent = theme_colors[COLOR_BROWSE_ACCENT];
    unsigned int ink = theme_colors[COLOR_BROWSE_INK];
    /* Without the PNGs the same rectangles keep navigation usable.
     * Clear the whole screen first to erase any old rows or cover. */
    if (!themed) {
        framebuffer_clear(0xffffffff);
        framebuffer_fill_rect(0, 0, 480, 27, framebuffer_rgb(231, 234, 238));
        framebuffer_fill_rect(left, 0, WIDTH, 25, 0xffffffff);
        framebuffer_fill_rect(left, 25, WIDTH, 2, accent);
    }
    /* Advance by one tab per label. Each font cell is seven pixels
     * wide. Only the active caption uses the underline color. */
    for (int i = 0; i < SCREEN_COUNT; ++i) {
        int text_width = 7 * (int)strlen(labels[i]);
        int x = LEFT + i * WIDTH + (WIDTH - text_width) / 2;
        framebuffer_text(x, 9, labels[i], i == active ? accent : ink);
    }
    /* Each key sits halfway across its own 40-pixel margin. Their
     * centers stay 20 pixels from the corresponding edge on every tab. */
    framebuffer_button(active == AUDIO_PLAYER ? PLAYER_TAB_LEFT : NAV_TAB_LEFT, LEFT / 2, 13);
    framebuffer_button(active == AUDIO_PLAYER ? PLAYER_TAB_RIGHT : NAV_TAB_RIGHT, 480 - LEFT / 2, 13);
    /* Callers can now draw the body without clearing these labels. */
    return themed;
}
