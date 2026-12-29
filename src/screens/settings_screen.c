/**
 * @file settings_screen.c
 * Control examples use the defaults. The renderer looks up the physical
 * key for each action at draw time, using the map loaded at startup.
 * @brief Choose launch behavior, language, HOLD and the automatic return delay.
 *
 * In Playback, confirm Open without a playlist and the current song keeps going.
 * The next launch skips the bookmark. Moving the highlight alone never
 * changes a choice, so Circle can back out of any preview.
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
#include <string.h>

/* Every visible category opens a working picker. From Display, two
 * Down presses now reach Language. Each label stays at the same address
 * even when a language change replaces the text stored there. */
enum { DISPLAY_ROW, PLAYBACK_ROW, LANGUAGE_ROW, HOLD_ROW, CATEGORY_COUNT };
static const char *const categories[CATEGORY_COUNT] = {
    ui.display, ui.playback, ui.language, ui.hold_title
};
static const char *const languages[LANGUAGE_COUNT] = {ui.system, ui.english, ui.spanish};
/* Use the same plain descriptions on the category row and in the
 * picker. The footer is extra help. Each pointer borrows a fixed
 * dictionary field, so switching language updates both views. */
static const char *const startup[START_MODE_COUNT] = {
    ui.first_song, ui.from_start, ui.start_empty
};
static const char *const hints[START_MODE_COUNT] = {
    ui.first_hint, ui.from_hint, ui.empty_hint
};
/* The first four submenus follow the root rows in order. HOLD has
 * two more lists of its own. Each picker knows which row to return to.
 *
 * Root -> HOLD behavior -> POWER  -> Off, 0.5, 1, 2 or 3 seconds
 *                       -> Sound  -> Accept or Ignore
 */
enum { POWER_ROW, SOUND_ROW, HOLD_COUNT };
static enum { ROOT, DELAY_MENU, PLAYBACK_MENU, LANGUAGE_MENU, HOLD_MENU,
              POWER_MENU, SOUND_MENU } menu;
static const int counts[] = {CATEGORY_COUNT, SETTINGS_DELAY_COUNT, START_MODE_COUNT,
                             LANGUAGE_COUNT, HOLD_COUNT, SETTINGS_POWER_COUNT, 2};
static const char *const titles[] = {NULL, ui.delay_title, ui.startup_title,
                                    ui.language, ui.hold_title, ui.power_title, ui.sound_title};
static const char *const sound[] = {ui.accept, ui.ignore}; /* Accept is the first row. */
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
    /* Rendering uses the same lengths, so Down cannot select a blank row. */
    int count = counts[menu];
    /* Row zero has no predecessor. Never let Up produce index -1. */
    if (action == ACTION_UP && cursor > 0) {
        --cursor;
    } else if (action == ACTION_DOWN && cursor + 1 < count) {
        /* The next row exists, so advancing cannot go beyond the array. */
        ++cursor;
    } else if (menu == HOLD_MENU && action == ACTION_CONFIRM) {
        /* Open the relevant picker at its applied choice. The first
         * sound row means Accept, so a true preference selects zero. */
        if (cursor == SOUND_ROW) {
            menu = SOUND_MENU;
            cursor = !app_state.hold_volume;
        } else {
            /* Look up milliseconds so a file value of 500 selects row 1. */
            menu = POWER_MENU;
            unsigned int ms = atomic_load(&app_state.power_ms);
            cursor = 0;
            /* Stop on the matching delay, keeping the index in bounds. */
            while (cursor + 1 < counts[menu] && settings_power_ms[cursor] != ms)
                ++cursor;
        }
    } else if (menu != ROOT && (action == ACTION_BACK || action == ACTION_CONFIRM)) {
        /* Back skips the write, even when leaving the HOLD category itself. */
        if (action == ACTION_CONFIRM) {
            /* The picker decides what a row number means. For example
             * row 1 is Ignore in Sound and half a second in POWER. */
            if (menu == POWER_MENU) atomic_store(&app_state.power_ms, settings_power_ms[cursor]);
            /* Only row zero permits any locked sound reads. */
            else if (menu == SOUND_MENU) app_state.hold_volume = cursor == 0;
            /* Load the selected dictionary before drawing the parent. */
            else if (menu == LANGUAGE_MENU) language_apply((Language)cursor);
            /* Launch modes already have the same numbers as their rows. */
            else if (menu == PLAYBACK_MENU) app_state.startup = (PlaybackStart)cursor;
            /* Display uses seconds, so index 2 becomes 10. */
            else app_state.return_seconds = settings_delays[cursor];
        }
        /* A nested choice belongs to HOLD. All other lists belong to
         * the root, where Display (menu 1) corresponds to row zero. */
        if (menu == POWER_MENU || menu == SOUND_MENU) {
            cursor = menu == POWER_MENU ? POWER_ROW : SOUND_ROW;
            menu = HOLD_MENU;
        } else {
            /* Restore the category that opened this list. */
            cursor = menu - 1;
            menu = ROOT;
        }
    } else if (action == ACTION_CONFIRM) {
        /* Only the root remains. The four categories start at menu 1. */
        menu = cursor + 1;
        /* HOLD opens on its first setting. Each direct picker instead
         * highlights the confirmed value, even after a cancelled preview. */
        if (menu == HOLD_MENU) cursor = POWER_ROW;
        /* The startup choice is independent of the current song. */
        else if (menu == PLAYBACK_MENU) cursor = app_state.startup;
        /* System stays distinct from the language it selected. */
        else if (menu == LANGUAGE_MENU) cursor = language_choice;
        else {
            /* A stored number of seconds belongs to the matching row.
             * Advance only while another choice remains. */
            cursor = 0;
            /* Each step skips one shorter delay. Stop at the saved number. */
            while (cursor + 1 < counts[menu] && settings_delays[cursor] != app_state.return_seconds)
                ++cursor;
        }
    } else {
        /* A boundary or Back at the root leaves the frame unchanged. */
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
 * too erases any leftover choices when going back to four categories.
 *
 * @verbatim
 *    LCD rows, with the end excluded            width 480 pixels
 *      0..27     tabs
 *                Settings root            Open category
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
    if (choosing) framebuffer_text(12, 35, titles[menu], ink);
    int arrows_y = choosing ? 39 : 230;
    framebuffer_button(NAV_UP, 436, arrows_y);
    framebuffer_button(NAV_DOWN, 456, arrows_y);

    /* Only fetch labels for rows present in the visible list. */
    int count = counts[menu];
    /* HOLD itself lists two settings. Only the final choices show Current. */
    int picking = choosing && menu != HOLD_MENU;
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
        int category = !choosing ? i : menu == DELAY_MENU ? DISPLAY_ROW :
                       menu == PLAYBACK_MENU ? PLAYBACK_ROW :
                       menu == LANGUAGE_MENU ? LANGUAGE_ROW : HOLD_ROW;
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
        } else if (category == PLAYBACK_ROW) {
            /* The root summarizes the confirmed mode. Inside Playback
             * each row names a choice, even while previewing another. */
            value = startup[choosing ? i : (int)app_state.startup];
            current = i == (int)app_state.startup;
        } else if (category == HOLD_ROW) {
            /* The root has one arrow for two preferences. Inside HOLD
             * show both applied values, then alternatives inside a picker. */
            current = 0;
            /* A single value here would hide the second option. */
            if (menu == ROOT) value = "";
            /* Both the Sound picker and the second HOLD row use Accept or Ignore. */
            else if (menu == SOUND_MENU || (menu == HOLD_MENU && i == SOUND_ROW)) {
                /* Accept lives at row zero, Ignore at row one. */
                value = sound[picking ? i : !app_state.hold_volume];
                current = i == !app_state.hold_volume;
            } else {
                /* Store milliseconds but print seconds. Half a second
                 * uses the dictionary's decimal separator in each language. */
                unsigned int applied = atomic_load(&app_state.power_ms);
                unsigned int ms = picking ? settings_power_ms[i] : applied;
                value = ms ? ui.half_second : ui.off;
                /* Every remaining choice is a whole number of seconds. */
                if (ms >= 1000) {
                    snprintf(delay, sizeof(delay), "%u %s", ms / 1000, ui.second_unit);
                    value = delay;
                }
                current = ms == applied;
            }
        } else {
            /* Language always includes the native names English
             * and Español so a listener can recover from a wrong choice. */
            value = languages[choosing ? i : (int)language_choice];
            current = i == (int)language_choice;
        }
        /* Keep the Current marker on the applied row during a preview. */
        if (picking) {
            framebuffer_text(16, y + 6, value, text);
            /* A highlighted alternative must not claim to be active. */
            if (current) framebuffer_text(416, y + 6, ui.current, note);
        } else {
            /* Playback needs a whole phrase. The dictionary converts each
             * letter to one font byte, so 36 letters take 36 x 7 = 252
             * pixels. Starting at 200 leaves room for a 24-letter category
             * at x=16 and ends before the arrow at 460. Short settings
             * keep their existing column at 375. */
            int value_x = category == PLAYBACK_ROW ? 452 - 7 * (int)strlen(value) : 375;
            /* The two HOLD rows reuse the titles of their pickers. */
            const char *label = menu == HOLD_MENU ? titles[POWER_MENU + i] : categories[i];
            framebuffer_text(16, y + 6, label, text);
            framebuffer_text(value_x, y + 6, value, note);
            framebuffer_text(460, y + 6, ui.arrow, text);
        }
    }

    /* Keep hints clear of Art at x = 352. Use the heading's meaning
     * while choosing and the highlighted category at the root. */
    const char *hint = menu == DELAY_MENU ? ui.delay_info
        : menu == PLAYBACK_MENU ? hints[cursor]
        : menu == LANGUAGE_MENU ? ui.system_hint
        : menu == SOUND_MENU || (menu == HOLD_MENU && cursor == SOUND_ROW) ? ui.sound_hint
        : menu == POWER_MENU || menu == HOLD_MENU ? ui.power_hint
        : cursor == HOLD_ROW ? ui.hold_hint
        : cursor == PLAYBACK_ROW ? ui.startup_title
        : cursor == DISPLAY_ROW ? ui.delay_hint
        : ui.language_hint;
    framebuffer_text(12, 226, hint, ink);
    /* Every row now accepts either key. On the root they open a picker.
     * Inside the picker they apply the highlighted value. */
    framebuffer_button(NAV_CONFIRM, 21, 255);
    framebuffer_button(NAV_OPEN_FOLDER, 44, 255);
    framebuffer_text(59, 251, picking ? ui.apply : ui.open, muted);
    /* Back cancels a pending change and has no job at the root. */
    if (choosing) {
        framebuffer_button(NAV_BACK, 140, 255);
        framebuffer_button(NAV_PARENT, 163, 255);
        framebuffer_text(178, 251, ui.back, muted);
    }
    framebuffer_button(NAV_EXIT, 422, 255);
    framebuffer_text(442, 251, ui.exit, muted);
}
