/**
 * @file tab_bar.c
 * @brief Show which screen is open and how to reach its neighbor.
 *
 * Browse and Now Playing call this at the start of each redraw. Imagine
 * pressing R while a song plays. Main changes active_screen. That one
 * value chooses the PNG with the right underline and the label to
 * emphasize. The renderer can switch background pages before any text
 * needs its colors. The GPU draws into the hidden framebuffer, leaving
 * the displayed one alone until main swaps them. This module owns no
 * textures, file handles or persistent state.
 */
#include "tab_bar.h"
#include "lib/graphics/framebuffer.h"
#include "state/app_state.h"

/**
 * @brief Paint the common navigation bar before either screen adds its content.
 *
 * The label and key coordinates stay fixed even when the selection is
 * empty. Only the active half and the text emphasis change. The player
 * artwork includes four extra rows below the bar to meet the existing
 * body at y = 31. A damaged page uses the same geometry in solid colors.
 *
 * @verbatim
 *     x = 0                240                    480 (excluded)
 *   y 0   ┌─────────────────┬──────────────────────┐
 *         │     Browse      │  Now Playing    L R  │
 *    25   ├─────────────────┼══════════════════════┤
 *    27   └─────────────────┴──────────────────────┘
 *         Browse folder name or four rows of player padding
 * @endverbatim
 *
 * @return 1 if the whole tab has artwork, 0 when its body needs fallback fills.
 */
int tab_bar_render(void) {
    /* Both headers occupy the top left. The first background call
     * selects the tab's sources and its installed or default palette. */
    int player = app_state.active_screen == AUDIO_PLAYER;
    ThemeBackground bar = player ? BACKGROUND_NOW_PLAYING_HEADER : BACKGROUND_BROWSE_TABS;
    int themed = framebuffer_background(bar, 0, 0);
    /* Share the same two label colors on both screens so the active
     * blue always matches the underline in Classic. */
    unsigned int accent = theme_colors[COLOR_BROWSE_ACCENT];
    unsigned int ink = theme_colors[COLOR_BROWSE_INK];
    /* Without a complete page, erase the previous frame before drawing
     * the inactive gray strip and the white, underlined active half. */
    if (!themed) {
        /* The active half starts at zero for Browse or halfway across
         * the 480-pixel LCD for Now Playing. */
        int left = player ? 240 : 0;
        framebuffer_clear(0xffffffff);
        framebuffer_fill_rect(0, 0, 480, 27, framebuffer_rgb(231, 234, 238));
        framebuffer_fill_rect(left, 0, 240, 25, 0xffffffff);
        framebuffer_fill_rect(left, 25, 240, 2, accent);
    }
    /* The two labels start nine rows down. Centering the shoulder
     * cells at y = 13 keeps all twenty icon rows inside the bar. */
    framebuffer_text(99, 9, "Browse", player ? ink : accent);
    framebuffer_text(321, 9, "Now Playing", player ? accent : ink);
    framebuffer_icon(ICON_L, 431, 13);
    framebuffer_icon(ICON_R, 460, 13);
    /* Callers can now draw the body without clearing these labels. */
    return themed;
}
