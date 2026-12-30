/**
 * @file settings_screen.c
 * Control examples use the defaults. The renderer looks up the physical
 * key for each action at draw time, including edits made in this visit.
 * @brief Choose launch behavior, language, HOLD and the automatic return delay.
 *
 * Navigation shares Confirm with Browse. Press it on a folder to
 * enter, or on a song to play that selection. The separate pause key
 * affects the current song even with another one highlighted.
 * Open Controls then Now Playing. Assign Square to Play and Stop takes
 * the previous Play key. Compare each row with its button on entry to
 * draw both names in bold until the listener leaves the list. A real
 * change replaces the footer hint until the next navigation action.
 *
 * In Playback, confirm Open without a playlist and the current song keeps going.
 * The next launch skips the bookmark. Moving the highlight alone never
 * changes a choice, so Circle can back out of any preview.
 *
 * In Theme, the folder dark_mode reads Dark Mode in every language.
 * Moving from Classic to Dark Mode only moves the highlight.
 * Confirm asks the reader for a complete set of sheets. Current stays
 * on Classic until main applies the whole set. A failed read leaves the
 * original colors and marker together. The picker stays open for another
 * comparison, and normal exit saves the last successful choice.
 *
 * Open Language and move to Español. The blue row moves, but every
 * label stays in the original language until Cross or Right confirms.
 * Circle or Left cancels. Confirmation repaints the tabs and this menu
 * together. Main saves the preference only when the listener exits.
 *
 * Settings points to the first damaged file on the rebuild row.
 * The warning and the path live separately so the filename remains
 * readable in either language. Force rebuild opens with Cancel highlighted. The second row queues
 * one walk on the file worker. No preference is written. A later launch
 * checks for changes normally, even if the listener exited halfway.
 *
 * Main owns the menu and cursor for the session. The file and audio
 * workers never inspect them. Rendering uses the current dictionary
 * and the same background images as Browse.
 */
#include "state/language.h"
#include "settings_screen.h"
#include "files/file_worker.h"
#include "tab_bar.h"
#include "playlist_menu.h"
#include "lib/graphics/framebuffer.h"
#include "state/app_state.h"
#include "state/settings.h"
#include <stdio.h>
#include <string.h>

/* Exit follows the available categories. From Display, two
 * Down presses now reach Language. Each label stays at the same address
 * even when a language change replaces the text stored there. */
enum { DISPLAY_ROW, PLAYBACK_ROW, LANGUAGE_ROW, HOLD_ROW, CONTROLS_ROW, CACHE_ROW, THEME_ROW, EXIT_ROW, CATEGORY_COUNT };
static const char *const categories[CATEGORY_COUNT] = {
    ui.display, ui.playback, ui.language, ui.hold_title, ui.controls, ui.rebuild_cache, ui.theme, ui.exit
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
/* The first seven submenus follow the root rows in order. HOLD has
 * two more lists of its own. Each picker knows which row to return to.
 *
 * Root -> HOLD behavior -> POWER  -> Off, 0.5, 1, 2 or 3 seconds
 *                       -> Sound  -> Accept or Ignore
 */
enum { POWER_ROW, SOUND_ROW, HOLD_COUNT };
/* Keep groups in the same order as their two headings below. The first
 * group has eleven bindings and Now Playing has eight. */
enum { NAV_GROUP, PLAYER_GROUP, GROUP_COUNT };
static enum { ROOT, DELAY_MENU, PLAYBACK_MENU, LANGUAGE_MENU, HOLD_MENU,
              CONTROLS_MENU, CACHE_MENU, DESIGN_MENU, POWER_MENU, SOUND_MENU, NAV_MENU, PLAYER_MENU } menu;
static const int counts[] = {CATEGORY_COUNT, SETTINGS_DELAY_COUNT, START_MODE_COUNT,
                             LANGUAGE_COUNT, HOLD_COUNT, GROUP_COUNT, 2, 0, SETTINGS_POWER_COUNT,
                             2, PLAYER_PLAY_PAUSE, CONTROL_ROLE_COUNT - PLAYER_PLAY_PAUSE};
static const char *const titles[] = {NULL, ui.delay_title, ui.startup_title,
                                    ui.language, ui.hold_title, ui.controls, ui.cache_question, ui.theme, ui.power_title,
                                    ui.sound_title, ui.nav_group, ui.now_playing};
/* The list puts related actions together. In particular the two
 * horizontal arrows are visible without scrolling. Keep INI keys stable. */
static const ControlRole rows[CONTROL_ROLE_COUNT] = {
    NAV_CONFIRM, NAV_BACK, NAV_UP, NAV_DOWN, NAV_OPEN_FOLDER, NAV_PARENT,
    NAV_PLAY_PAUSE, NAV_STOP, NAV_TAB_LEFT, NAV_TAB_RIGHT, NAV_CONTEXT,
    PLAYER_PLAY_PAUSE, PLAYER_STOP, PLAYER_PREVIOUS, PLAYER_NEXT, PLAYER_BACK,
    PLAYER_TAB_LEFT, PLAYER_TAB_RIGHT, PLAYER_CONTEXT
};
/* Index by action, independently of the row order. Labels are live
 * dictionary addresses, so switching to Spanish updates both sections. */
static const char *const actions[CONTROL_ROLE_COUNT] = {
    [NAV_CONFIRM] = ui.bind_confirm, [NAV_BACK] = ui.back,
    /* Confirm acts on the highlighted row. These shortcuts always
     * control the song already playing, even from another folder. */
    [NAV_PLAY_PAUSE] = ui.bind_pause_current, [NAV_STOP] = ui.bind_stop_current,
    [NAV_UP] = ui.bind_up, [NAV_DOWN] = ui.bind_down,
    [NAV_PARENT] = ui.bind_leave, [NAV_OPEN_FOLDER] = ui.bind_enter,
    [NAV_TAB_LEFT] = ui.bind_left, [NAV_TAB_RIGHT] = ui.bind_right,
    [NAV_CONTEXT] = ui.bind_menu,
    [PLAYER_PLAY_PAUSE] = ui.bind_play, [PLAYER_STOP] = ui.stop,
    [PLAYER_PREVIOUS] = ui.bind_previous, [PLAYER_NEXT] = ui.bind_next,
    [PLAYER_BACK] = ui.back, [PLAYER_TAB_LEFT] = ui.bind_left,
    [PLAYER_TAB_RIGHT] = ui.bind_right, [PLAYER_CONTEXT] = ui.bind_menu,
};
static unsigned char original[CONTROL_ROLE_COUNT]; /* One byte per role on entering its list. */
static int applied; /* Row on entry to a single-choice picker. */
static int changed; /* Keep the confirmation visible until the next action. */
static const char *const sound[] = {ui.accept, ui.ignore}; /* Accept is the first row. */
static int cursor; /* Row in the current list. Always starts at zero. */

/* A theme request can outlive this tab. Only main changes these
 * flags, once on confirmation and again after the worker replies. */
static int switching, switch_failed;

/**
 * @brief Count actual choices so the highlight cannot reach an empty row.
 *
 * A Classic-only installation has no alternatives. Omit Theme
 * there and move Exit up one row to keep it last. The folder list
 * stays fixed during playback, even after a different design loads.
 * @return Number of rows for both input and drawing.
 */
static int row_count(void) {
    /* Each installed folder gets one row, even beyond the first screen. */
    if (menu == DESIGN_MENU) return settings_theme_count;
    /* Hide a picker which could only select the current design. */
    if (menu == ROOT && settings_theme_count == 1) return CATEGORY_COUNT - 1;
    return counts[menu]; /* All remaining menus have fixed lengths. */
}

/**
 * @brief Show a folder such as schwarzwalder_black as Schwarzwalder Black.
 *
 * Both the Settings summary and the picker call this while drawing a row.
 * Only the copy gets spaces. Changing the directory name in the shared
 * table would send the file reader to a folder that does not exist.
 * All accepted names are ASCII, so each input byte needs one output byte.
 * @param row Index of an installed folder in the startup list.
 * @param[out] label Caller’s 32-byte row buffer, including the final zero.
 */
static void theme_label(int row, char label[SETTINGS_ACTIVE_THEME_MAX]) {
    const char *name = settings_themes[row]; /* Borrow the original spelling. */
    int first = 1; /* The first letter and each letter after a space start words. */
    int i = 0;
    /* Walk one byte per pass until the folder's final zero. Startup
     * accepts at most 31 characters, leaving slot 31 for that zero. */
    while (name[i]) {
        char letter = name[i];
        /* Each underscore makes one space, even between two numbers. */
        if (letter == '_') letter = ' ';
        /* Capitalize only a lowercase initial. In PSP_blue this keeps
         * PSP intact and turns b into B using its distance from a. */
        if (first && letter >= 'a' && letter <= 'z') letter = 'A' + (letter - 'a');
        label[i] = letter;
        first = letter == ' '; /* The next byte begins a word after a space. */
        ++i;
    }
    label[i] = '\0'; /* Stop drawing here even if the previous row was longer. */
}

/**
 * @brief Restore the picker controls after main receives a theme reply.
 *
 * Never post Setting changed on failure or on an unrelated tab.
 * The worker already left the old design and row intact on failure.
 * @param success True if all eight replacements reached the renderer.
 */
void settings_screen_theme_done(int success) {
    switching = 0;
    /* The listener may have left the picker while the card was busy. */
    if (menu != DESIGN_MENU || app_state.active_screen != SETTINGS) return;
    switch_failed = !success;
    changed = success;
}

/**
 * @brief Start a fresh comparison on entering a list or changing tabs.
 *
 * Keep the current page and cursor. Remember the current bindings so
 * returning later shows normal text, with the new buttons still in use.
 */
void settings_screen_reset_feedback(void) {
    changed = switch_failed = 0;
    /* A binding list can remain open across a tab change. All other
     * pages have no bold assignments to reset. */
    if (menu == NAV_MENU || menu == PLAYER_MENU) {
        /* Visit each live assignment once, including the other half of a swap. */
        for (int i = 0; i < CONTROL_ROLE_COUNT; ++i) original[i] = controls_button(i);
    }
}

/**
 * @brief Move a highlight or confirm a preference.
 *
 * Suppose System is active and the highlight is on Español. Back
 * returns to Language with System unchanged. Confirm calls language_apply
 * before returning to the same row. The next render reads the new words.
 * A shoulder trip to another tab leaves the preview alone. A button
 * prompt instead consumes that shoulder and returns a capture result.
 * Save the applied row on entry so accepting it again stays quiet.
 *
 * @param action One navigation command chosen by the input reader.
 * @return 1 to draw the new cursor or menu, 0 to keep the current frame.
 */
int settings_screen_update(unsigned int action) {
    /* Rendering uses the same lengths, so Down cannot select a blank row. */
    int count = row_count();
    /* Keep a notification until the listener moves, cancels or confirms.
     * Even a boundary press should restore the ordinary help text. */
    int clear_hint = changed || switch_failed;
    changed = switch_failed = 0;
    /* Row zero has no predecessor. Never let Up produce index -1. */
    if (action == ACTION_UP && cursor > 0) {
        --cursor;
    } else if (action == ACTION_DOWN && cursor + 1 < count) {
        /* The next row exists, so advancing cannot go beyond the array. */
        ++cursor;
    } else if (menu == NAV_MENU || menu == PLAYER_MENU) {
        /* The input reader has already handled the next single press.
         * Closing with the old button redraws the list without a notice. */
        if (action == ACTION_REMAPPED || action == ACTION_KEPT) {
            changed = action == ACTION_REMAPPED;
        } else if (action == ACTION_CONFIRM) {
            /* Choose the row before the prompt opens. Key capture takes
             * priority over even a tab switch or menu command until it closes. */
            int base = menu == NAV_MENU ? NAV_CONFIRM : PLAYER_PLAY_PAUSE;
            controls_listen(rows[base + cursor]);
        } else if (action == ACTION_BACK) {
            /* Return to the exact group that opened this action list. */
            cursor = menu == NAV_MENU ? NAV_GROUP : PLAYER_GROUP;
            menu = CONTROLS_MENU;
        } else {
            /* Up at the top or Down at the bottom has no new row. */
            return clear_hint;
        }
    } else if (menu == DESIGN_MENU && action == ACTION_CONFIRM) {
        /* A second tap must not start another read. The applied row
         * already has its own pictures so selecting it is also free. */
        if (switching || cursor == settings_theme) return clear_hint;
        switching = file_worker_theme(cursor);
        switch_failed = !switching; /* Busy reader or no worker available. */
    } else if (menu == CACHE_MENU && (action == ACTION_CONFIRM || action == ACTION_BACK)) {
        /* Row zero is Cancel. Even on the second row, Back must leave
         * the old files alone. Confirming never changes a preference. */
        if (action == ACTION_CONFIRM && cursor == 1) file_worker_rebuild();
        menu = ROOT;
        cursor = CACHE_ROW;
    } else if (menu == CONTROLS_MENU && action == ACTION_CONFIRM) {
        /* Start on the first action. Compare against today's bindings,
         * including anything the listener already edited on another visit. */
        menu = cursor == NAV_GROUP ? NAV_MENU : PLAYER_MENU;
        cursor = 0;
        settings_screen_reset_feedback();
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
        /* Remember the row selected by the stored HOLD preference. */
        applied = cursor;
    } else if (menu != ROOT && (action == ACTION_BACK || action == ACTION_CONFIRM)) {
        /* Back skips the write, even when leaving the HOLD category itself. */
        if (action == ACTION_CONFIRM) {
            /* Show a confirmation only for a real change of value. */
            changed = cursor != applied;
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
        /* Leave the current progress message visible on a second press.
         * Do not open another confirmation for the same work. */
        if (cursor == CACHE_ROW && file_worker_cache_status() == CACHE_BUSY) return clear_hint;
        /* Exit follows Theme, or Cache when Classic is the only design.
         * Keep the cursor here so Back from confirmation returns to Exit. */
        if (cursor == count - 1) {
            playlist_menu_exit();
            return 1;
        }
        /* Only the root remains. Its direct choices start at menu 1. */
        menu = cursor + 1;
        /* HOLD opens on its first setting. Each direct picker instead
         * highlights the confirmed value, even after a cancelled preview. */
        if (menu == HOLD_MENU) cursor = POWER_ROW;
        /* A second quick press on the new screen must cancel safely. */
        else if (menu == CACHE_MENU) cursor = 0;
        /* Start beside Current so a quick second tap is harmless. */
        else if (menu == DESIGN_MENU) cursor = settings_theme;
        /* Navigation comes before the dedicated player controls. */
        else if (menu == CONTROLS_MENU) cursor = NAV_GROUP;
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
        /* A changed cursor alone is a preview until Confirm arrives. */
        applied = cursor;
    } else {
        /* At a boundary only clearing a previous message needs a frame. */
        return clear_hint;
    }
    /* A move or a change of menu needs one new picture. */
    return 1;
}

/**
 * @brief Ask for a physical button without giving any key a second job.
 *
 * Center a 328 by 80 panel using the same three theme strips as the
 * playlist menu. Show the old key beside the cancellation hint. This
 * lets Back, SELECT and the shoulders be assigned like any other key.
 * @param role Action highlighted in the open binding list.
 * @param ink Theme color for the name and instructions.
 * @param muted Theme color for the optional cancel hint.
 */
static void draw_button_prompt(ControlRole role, unsigned int ink, unsigned int muted) {
    /* The title begins at (76,96). Follow it with a 24-pixel detail
     * strip and a 28-pixel footer so the three backgrounds touch. */
    /* The whole tab dims first. The smaller shadow starts two pixels
     * to the right and three below the panel. Each theme supplies both
     * the color and opacity for these two layers in its palette. */
    framebuffer_fill_rect(0, 0, 480, 272, theme_colors[COLOR_MENU_DIM]);
    framebuffer_fill_rect(78, 99, 328, 80, theme_colors[COLOR_MENU_SHADOW]);
    /* A missing menu sheet still needs opaque paper behind the text. */
    if (framebuffer_background(BACKGROUND_MENU_HEADER, 76, 96)) {
        framebuffer_background(BACKGROUND_MENU_DETAIL, 76, 124);
        framebuffer_background(BACKGROUND_MENU_FOOTER, 76, 148);
    } else {
        /* Borrow the same fallback colors used for playlist prompts. */
        framebuffer_fill_rect(76, 96, 328, 80, theme_colors[COLOR_PLAYER_EMPTY]);
        framebuffer_fill_rect(76, 96, 328, 2, theme_colors[COLOR_BROWSE_ACCENT]);
    }
    framebuffer_text(90, 107, actions[role], ink);
    framebuffer_text(90, 132, ui.bind_prompt, ink);
    framebuffer_binding(role, 110, 162, muted);
    framebuffer_text(144, 158, ui.bind_keep, muted);
}

/**
 * @brief Reuse the Browse row images for a short list of preferences.
 *
 * If the value is 10 seconds and the cursor is on 15, the 10 row keeps
 * its Current label. Only the 15 row is blue. Drawing the empty rows
 * too erases any leftover choices when returning to the categories.
 * The Theme row and the open list both call theme_label. Each call
 * formats one name for this draw, leaving the stored folder intact.
 * Long button lists scroll just enough to keep the cursor on screen.
 * Each changed name gets a second stroke one pixel to the right.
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
    int count = row_count();
    /* Navigation exceeds eight rows. Slide the first row forward
     * as the cursor moves beyond slot seven, keeping it visible. */
    int binding = menu == NAV_MENU || menu == PLAYER_MENU;
    int base = menu == PLAYER_MENU ? PLAYER_PLAY_PAUSE : NAV_CONFIRM;
    int first = cursor > 7 ? cursor - 7 : 0;
    int picking = choosing && menu != HOLD_MENU && menu != CONTROLS_MENU && !binding;
    /* A count tells the listener that more assignments are below the fold. */
    if (binding) {
        char position[16]; /* At most two two-digit numbers and a slash. */
        snprintf(position, sizeof(position), "%d/%d", cursor + 1, count);
        framebuffer_text(378, 35, position, muted);
    }
    /* Advance 20 pixels per row. Paint all eight slots, even empty ones. */
    for (int slot = 0; slot < 8; ++slot) {
        int i = first + slot; /* Logical row, including any scrolled past. */
        int y = first_y + slot * 20;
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
        /* The final visible row always says Exit, even when its position
         * would normally belong to Theme. It has no setting to display. */
        if (menu == ROOT && i == count - 1) {
            framebuffer_text(16, y + 6, categories[EXIT_ROW], text);
            continue;
        }
        /* Key assignments have a picture in place of a value or arrow. */
        if (binding) {
            ControlRole role = rows[base + i];
            framebuffer_text(16, y + 6, actions[role], text);
            /* A swap changes two rows. Swapping back removes both strokes. */
            if (controls_button(role) != original[role])
                framebuffer_text(17, y + 6, actions[role], text);
            framebuffer_binding(role, 444, y + 10, text);
            continue; /* A binding has no Current marker. */
        }
        /* This is a command, so neither choice gets a Current marker. */
        if (menu == CACHE_MENU) {
            framebuffer_text(16, y + 6, i ? ui.rebuild : ui.cancel, text);
            continue; /* There is no stored value to put in the right column. */
        }
        /* Both commands and control groups lead to a deeper list. */
        if (menu == CONTROLS_MENU || (menu == ROOT && (i == CONTROLS_ROW || i == CACHE_ROW))) {
            framebuffer_text(16, y + 6, choosing ? titles[NAV_MENU + i] : categories[i], text);
            framebuffer_text(460, y + 6, ui.arrow, text);
            /* Keep the filename in the wider footer. The short warning
             * fits to the right of even the longest translated category. */
            if (menu == ROOT && i == CACHE_ROW && file_worker_problem())
                framebuffer_text(452 - 7 * (int)strlen(ui.check_file), y + 6, ui.check_file, note);
            continue; /* No single button summarizes a whole group. */
        }
        /* At the root the row number names the category. Inside a
         * submenu the row describes one possible value for that category. */
        int category = !choosing ? i : menu == DELAY_MENU ? DISPLAY_ROW :
                       menu == PLAYBACK_MENU ? PLAYBACK_ROW :
                       menu == LANGUAGE_MENU ? LANGUAGE_ROW :
                       menu == DESIGN_MENU ? THEME_ROW : HOLD_ROW;
        const char *value;
        int current;
        /* Each row draws one value before the next iteration reuses
         * this space. A 31-letter folder plus zero also fits any delay. */
        char formatted[SETTINGS_ACTIVE_THEME_MAX];
        /* The root shows the live setting. A submenu shows every choice. */
        if (category == DISPLAY_ROW) {
            unsigned int seconds = choosing ? settings_delays[i] : app_state.return_seconds;
            value = ui.off;
            /* Leave zero as Off. Translations are ordinary data for %s,
             * so punctuation in an edited INI cannot change the format. */
            if (seconds) {
                snprintf(formatted, sizeof(formatted), "%u %s", seconds, ui.seconds);
                value = formatted;
            }
            current = seconds == app_state.return_seconds;
        } else if (category == PLAYBACK_ROW) {
            /* The root summarizes the confirmed mode. Inside Playback
             * each row names a choice, even while previewing another. */
            value = startup[choosing ? i : (int)app_state.startup];
            current = i == (int)app_state.startup;
        } else if (category == THEME_ROW) {
            /* Current moves only after every new sheet is installed.
             * The root always summarizes the design the listener sees. */
            theme_label(choosing ? i : settings_theme, formatted);
            value = formatted;
            current = i == settings_theme;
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
                    snprintf(formatted, sizeof(formatted), "%u %s", ms / 1000, ui.second_unit);
                    value = formatted;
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
            int value_x = category == PLAYBACK_ROW || category == THEME_ROW ? 452 - 7 * (int)strlen(value) : 375;
            /* The two HOLD rows reuse the titles of their pickers. */
            const char *label = menu == HOLD_MENU ? titles[POWER_MENU + i] : categories[i];
            framebuffer_text(16, y + 6, label, text);
            framebuffer_text(value_x, y + 6, value, note);
            framebuffer_text(460, y + 6, ui.arrow, text);
        }
    }

    /* Keep hints clear of Art at x = 352. Use the heading's meaning
     * while choosing and the highlighted category at the root. */
    /* A manual pass takes priority while busy. Afterward keep the
     * exact source path visible until the user can repair it. */
    CacheStatus status = file_worker_cache_status();
    const char *cache_hint = status == CACHE_BUSY ? ui.cache_busy :
                             file_worker_problem() ? file_worker_problem() :
                             status == CACHE_COMPLETE ? ui.cache_done :
                             status == CACHE_INCOMPLETE ? ui.cache_failed : ui.cache_hint;
    /* Show progress only on Theme. Moving the cursor during a read
     * cannot announce success before the reply reaches main. */
    const char *hint = changed ? ui.setting_changed
        : menu == ROOT && cursor == count - 1 ? ui.exit_hint
        : menu == DESIGN_MENU && switch_failed ? ui.theme_failed
        : menu == DESIGN_MENU || (menu == ROOT && cursor == THEME_ROW)
            ? (switching ? ui.theme_loading : ui.theme_hint)
        : menu == CACHE_MENU ? ui.cache_safe
        : menu == ROOT && cursor == CACHE_ROW ? cache_hint
        : binding ? ui.swap_hint
        : menu == CONTROLS_MENU ? (cursor == NAV_GROUP ? ui.nav_hint : ui.player_hint)
        : menu == ROOT && cursor == CONTROLS_ROW ? ui.controls_hint
        : menu == DELAY_MENU ? ui.delay_info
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
    framebuffer_text(59, 251, binding ? ui.bind_action : picking ? ui.apply : ui.open, muted);
    /* Back cancels a pending change and has no job at the root. */
    if (choosing) {
        framebuffer_button(NAV_BACK, 140, 255);
        framebuffer_button(NAV_PARENT, 163, 255);
        framebuffer_text(178, 251, ui.back, muted);
    }
    framebuffer_binding(NAV_CONTEXT, 422, 255, muted);
    framebuffer_text(442, 251, ui.menu, muted);
    /* The modal owns the next button. Keep its action visible over the dimmed list. */
    if (binding && controls_listening()) draw_button_prompt(rows[base + cursor], ink, muted);
}
