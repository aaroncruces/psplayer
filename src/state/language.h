/**
 * @file language.h
 * @brief Choose the words shown in all four tabs.
 *
 * Call language_init() before the first picture. On a Spanish PSP with
 * no saved choice, ui.settings reads "Ajustes". A screen can pass that
 * field straight to framebuffer_text(). Its address lasts for the run.
 * Its letters change when the listener confirms another language.
 *
 * Background checks read the same files without updating ui. A missing
 * label still has its built-in wording and Settings names the affected file.
 * Only main reads or changes the labels. Keep filenames and song tags
 * separate. A change of language never renames a song or restarts it.
 * Call language_save() at normal exit to remember a changed choice.
 */
#pragma once

/**
 * @brief Check the on-card dictionary on the file worker.
 *
 * Check each language on its own turn. For example, a missing Spanish
 * key should warn an English listener before they switch languages.
 * The check never changes ui or the preference.
 * @param spanish One for Spanish, zero for English.
 * @return One if the file exactly covers the known, displayable labels.
 */
int language_check(int spanish);

/** These three values are also the row numbers in the Language menu.
 * System follows the console again at the next launch. */
typedef enum {
    LANGUAGE_SYSTEM, LANGUAGE_ENGLISH, LANGUAGE_SPANISH, LANGUAGE_COUNT
} Language;

/**
 * Each key becomes a fixed array of font cells. For example,
 * LABEL(pause, 6) makes room for six letters in Pausar plus the zero
 * that tells the renderer where to stop. Reusing the width list in
 * the reader keeps all writes inside the matching field.
 */
typedef struct {
#define LABEL(name, width) char name[(width) + 1];
#include "languages/labels.def"
#undef LABEL
} UiText;

/** Main owns this table. Screens borrow its contents for drawing only. */
extern UiText ui;
/** Applied row, even when System currently gives the same words as English. */
extern Language language_choice;

/**
 * @brief Read the saved preference and prepare the first set of labels.
 *
 * Run once on main before starting the UI. Missing or unknown preferences
 * use the PSP setting. A failed system query or unsupported language falls
 * back to English. A missing dictionary still leaves the screen readable.
 */
void language_init(void);

/**
 * @brief Apply a confirmed choice for the next frame.
 *
 * Call on main with a row from the language list. Reading an optional
 * replacement dictionary happens here, never inside a draw call.
 * Moving the cursor alone should leave the previous language in effect.
 *
 * @param choice System, English or Spanish. Ignore out-of-range values.
 */
void language_apply(Language choice);

/**
 * @brief Save a changed choice once during orderly shutdown.
 *
 * Selecting Spanish then returning to the starting choice needs no
 * write. The timer and song bookmark live in separate files and survive
 * even if the card cannot save this preference.
 *
 * @return 1 for unchanged or saved, 0 on a storage error.
 */
int language_save(void);
