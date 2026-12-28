/**
 * @file settings_screen.c
 * @brief Let a listener change the language or automatic return delay.
 *
 * Open Language and move to Español. The blue row moves, but every
 * label stays in the original language until Cross or Right confirms.
 * Circle or Left cancels. Confirmation repaints the tabs and this menu
 * together. Main saves the preference only when the listener exits.
 *
 * Main owns the menu and cursor for the session. The file and audio
 * workers never inspect them. Rendering uses the current dictionary
 * and the same background images as Browse.
 */
#include "state/language.h"
#include "settings_screen.h"
#include "tab_bar.h"
#include "lib/graphics/framebuffer.h"
#include "state/app_state.h"
#include "state/settings.h"
#include <stdio.h>

/* Display remains first. Adding Language below Library preserves the
 * previous cursor positions. Each field keeps its address for the run. */
enum { DISPLAY_ROW, PLAYBACK_ROW, CONTROLS_ROW, LIBRARY_ROW, LANGUAGE_ROW, CATEGORY_COUNT };
static const char *const categories[CATEGORY_COUNT] = {
    ui.display, ui.playback, ui.controls, ui.library, ui.language
};
static const char *const languages[LANGUAGE_COUNT] = {ui.system, ui.english, ui.spanish};
static enum { ROOT, DELAY_MENU, LANGUAGE_MENU } menu; /* Zero opens the root. */
static int cursor; /* Row in the current list. Always starts at zero. */

/**
 * @brief Move a highlight or confirm a preference.
 *
 * Suppose System is active and the highlight is on Español. Back
 * returns to Language with System unchanged. Confirm calls language_apply
 * before returning to the same row. The next render reads the new words.
 * A shoulder trip to another tab leaves the preview alone.
 *
 * @param action One navigation command chosen by the input reader.
 * @return 1 to draw the new cursor or menu, 0 to keep the current frame.
 */
int settings_screen_update(unsigned int action) {
    /* Up and Down stop at the ends. The three language rows, six delays
     * and five categories each have a different last row. */
    int count = menu == DELAY_MENU ? SETTINGS_DELAY_COUNT
              : menu == LANGUAGE_MENU ? LANGUAGE_COUNT : CATEGORY_COUNT;
    /* Row zero has no predecessor. Never let Up produce index -1. */
    if (action == ACTION_UP && cursor > 0) {
        --cursor;
    } else if (action == ACTION_DOWN && cursor + 1 < count) {
        /* The next row exists, so advancing cannot go beyond the array. */
        ++cursor;
    } else if (menu != ROOT && (action == ACTION_BACK || action == ACTION_CONFIRM)) {
        /* Only confirmation changes a preference. Back skips both assignments. */
        if (action == ACTION_CONFIRM) {
            /* The language rows use the same order as the saved choices. */
            if (menu == LANGUAGE_MENU) language_apply((Language)cursor);
            /* A delay row holds an index. Row two means ten seconds. */
            else app_state.return_seconds = settings_delays[cursor];
        }
        /* Return to the category that opened this list, even on cancel. */
        cursor = menu == LANGUAGE_MENU ? LANGUAGE_ROW : DISPLAY_ROW;
        menu = ROOT;
    } else if (cursor == LANGUAGE_ROW && action == ACTION_CONFIRM) {
        /* Show the applied row. System remains distinct from an explicit
         * English or Spanish choice on a console using that language. */
        menu = LANGUAGE_MENU;
        cursor = language_choice;
    } else if (cursor == DISPLAY_ROW && action == ACTION_CONFIRM) {
        /* Only a confirmation at the root reaches this branch. Opening
         * Display starts at Off unless a delay below matches. */
        menu = DELAY_MENU;
        /* Each step compares one delay, ending after the 60-second row. */
        for (int i = 0; i < SETTINGS_DELAY_COUNT; ++i) {
            /* Return immediately once the visible cursor is ready. */
            if (settings_delays[i] == app_state.return_seconds) {
                cursor = i;
                return 1;
            }
        }
    } else {
        /* A boundary, a reserved category or Back at the root does
         * nothing. Leave the previous frame and the playing song alone. */
        return 0;
    }
    /* A move or a change of menu needs one new picture. */
    return 1;
}

/**
 * @brief Reuse the Browse row images for a short list of preferences.
 *
 * If the value is 10 seconds and the cursor is on 15, the 10 row keeps
 * its Current label. Only the 15 row is blue. Drawing the empty rows
 * too erases any leftover choices when going back to five categories.
 *
 * @verbatim
 *    LCD rows, with the end excluded            width 480 pixels
 *      0..27     tabs
 *                Settings root            Display or Language
 *     27..187    eight rows               27..51    setting name
 *    187..211    blank strip              51..211   eight choices or blanks
 *    211..272    explanation, buttons, free space for Art
 * @endverbatim
 */
void settings_screen_render(void) {
    /* The shared bar selects the Browse page for Settings. If loading
     * fails it clears the screen, leaving plain white for normal rows. */
    int themed = tab_bar_render();
    unsigned int ink = theme_colors[COLOR_BROWSE_INK];
    unsigned int muted = theme_colors[COLOR_BROWSE_MUTED];
    /* Only a submenu needs a heading. At the root put its 24-pixel
     * background below the eight rows to keep Display next to the tabs. */
    int choosing = menu != ROOT;
    int first_y = choosing ? 51 : 27;
    /* The footer starts at 211 in either layout. */
    if (themed) {
        framebuffer_background(BACKGROUND_BROWSE_FOLDER, 0, choosing ? 27 : 187);
        framebuffer_background(BACKGROUND_BROWSE_FOOTER, 0, 211);
    } else {
        /* Keep the controls visually separate even without a theme. */
        framebuffer_fill_rect(0, 213, 480, 59, 0xfff4f2ef);
    }
    /* The heading identifies the current set of choices. Keep
     * the arrows beside this title or the root's footer hint, so they
     * never overlap a category name or its current value. */
    if (choosing) framebuffer_text(12, 35, menu == DELAY_MENU ? ui.delay_title : ui.language, ink);
    int arrows_y = choosing ? 39 : 230;
    framebuffer_icon(ICON_UP, 436, arrows_y);
    framebuffer_icon(ICON_DOWN, 456, arrows_y);

    /* Only fetch labels for rows present in the visible list. */
    int count = menu == DELAY_MENU ? SETTINGS_DELAY_COUNT
              : menu == LANGUAGE_MENU ? LANGUAGE_COUNT : CATEGORY_COUNT;
    /* Advance 20 pixels per row. Paint all eight slots, even empty ones. */
    for (int i = 0; i < 8; ++i) {
        int y = first_y + i * 20;
        int selected = cursor == i;
        /* Each row uses its own theme image. A solid blue rectangle
         * keeps the selected text readable if the image is missing. */
        if (themed) {
            framebuffer_background(selected ? BACKGROUND_BROWSE_SELECTION : BACKGROUND_BROWSE_NORMAL, 0, y);
        } else if (selected) {
            /* Only the highlight needs a fill over the white fallback. */
            framebuffer_fill_rect(0, y, 480, 20, theme_colors[COLOR_BROWSE_ACCENT]);
        }
        /* Blank rows have no label or corresponding value to read. */
        if (i >= count) continue;
        unsigned int text = selected ? theme_colors[COLOR_BROWSE_SELECTED] : ink;
        unsigned int note = selected ? text : muted;
        /* At the root the row number names the category. Inside a
         * submenu the row describes one possible value for that category. */
        int category = !choosing ? i : menu == DELAY_MENU ? DISPLAY_ROW : LANGUAGE_ROW;
        const char *value;
        int current;
        /* Even a ten-digit number, space, eight letters and zero fit. */
        char delay[20];
        /* The root shows the live setting. A submenu shows every choice. */
        if (category == DISPLAY_ROW) {
            unsigned int seconds = choosing ? settings_delays[i] : app_state.return_seconds;
            value = ui.off;
            /* Leave zero as Off. Translations are ordinary data for %s,
             * so punctuation in an edited INI cannot change the format. */
            if (seconds) {
                snprintf(delay, sizeof(delay), "%u %s", seconds, ui.seconds);
                value = delay;
            }
            current = seconds == app_state.return_seconds;
        } else if (category == LANGUAGE_ROW) {
            /* The language list always includes the native names English
             * and Español so a listener can recover from a wrong choice. */
            value = languages[choosing ? i : (int)language_choice];
            current = i == (int)language_choice;
        } else {
            /* Reserved categories appear only at the root. They have
             * no opening arrow or Current marker. Finish this row now. */
            framebuffer_text(16, y + 6, categories[i], text);
            framebuffer_text(388, y + 6, ui.coming_soon, note);
            continue;
        }
        /* Keep the Current marker on the applied row during a preview. */
        if (choosing) {
            framebuffer_text(16, y + 6, value, text);
            /* A highlighted alternative must not claim to be active. */
            if (current) framebuffer_text(416, y + 6, ui.current, note);
        } else {
            /* Up to eleven cells from x=375 end at 452 before the arrow. */
            framebuffer_text(16, y + 6, categories[i], text);
            framebuffer_text(375, y + 6, value, note);
            framebuffer_text(460, y + 6, ui.arrow, text);
        }
    }

    /* Keep hints clear of Art at x = 352. Use the heading's meaning
     * while choosing and the highlighted category at the root. */
    const char *hint = menu == DELAY_MENU ? ui.delay_info
        : menu == LANGUAGE_MENU ? ui.system_hint
        : cursor == DISPLAY_ROW ? ui.delay_hint
        : cursor == LANGUAGE_ROW ? ui.language_hint : ui.reserved;
    framebuffer_text(12, 226, hint, ink);
    /* Only show actions that work on this row. */
    if (choosing || cursor == DISPLAY_ROW || cursor == LANGUAGE_ROW) {
        framebuffer_icon(ICON_CROSS, 21, 255);
        framebuffer_icon(ICON_RIGHT, 44, 255);
        framebuffer_text(59, 251, choosing ? ui.apply : ui.open, muted);
    }
    /* Back cancels a pending change and has no job at the root. */
    if (choosing) {
        framebuffer_icon(ICON_CIRCLE, 140, 255);
        framebuffer_icon(ICON_LEFT, 163, 255);
        framebuffer_text(178, 251, ui.back, muted);
    }
    framebuffer_icon(ICON_SELECT, 422, 255);
    framebuffer_text(442, 251, ui.exit, muted);
}
