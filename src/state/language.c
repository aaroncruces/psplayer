/**
 * @file language.c
 * @brief Switch from Settings to Ajustes without interrupting a song.
 *
 * Main reads the PSP language at startup. Choosing Español in Settings
 * overrides it immediately. We fill one table with the bundled Spanish
 * words and then apply any edits from languages/es.ini beside the game.
 * If one line is too wide, its original label still fits. Only a changed
 * choice is written to store/language.ini when the listener exits.
 *
 * Both dictionaries start as UTF-8 text. The PSP font uses one byte
 * per letter, so we convert each phrase once while reading it. Main owns
 * the table for the whole run. A redraw merely follows a field address,
 * with no translation search, temporary file or new texture.
 */
#include "language.h"
#include "lib/store.h"
#include <pspiofilemgr.h>
#include <psputility_sysparam.h>
#include <stdio.h>
#include <string.h>

/* The SDK's bin2c copies the original INIs into the executable. They
 * have a byte count but no final zero. Even a game copied without its
 * languages folder can display the full menu in either language. */
#include "english.inc"
#include "spanish.inc"

#define LANGUAGE_PATH "store/language.ini"
/* Stable disk values stay readable even as the menu changes language. */
static const char *const codes[LANGUAGE_COUNT] = {"system", "en", "es"};
static Language saved_choice; /* Original row for the exit comparison. */
static int system_spanish;     /* The one PSP preference we can translate besides English. */
Language language_choice;     /* Current menu row, independent of any preview. */
UiText ui;                    /* All fields stay at the same addresses. */

/* Turn each width declaration into a lookup entry. For LABEL(pause, 6),
 * #name supplies the INI key "pause" and ui.name points at ui.pause.
 * Only the loader walks this list. Drawing goes straight to ui.pause. */
static const struct {
    const char *key;
    char *destination;
    unsigned int width;
} fields[] = {
#define LABEL(name, width) {#name, ui.name, width},
#include "languages/labels.def"
#undef LABEL
};

/**
 * @brief Convert a UTF-8 phrase to the PSP font without splitting a letter.
 *
 * In Español the two bytes C3 B1 represent one ñ. The SDK's MSX font
 * already draws it in cell A4. Seven bytes in the result therefore
 * occupy seven 7-pixel steps. Decode into temporary storage first so
 * an invalid last letter cannot spoil the built-in version of a label.
 *
 * @param destination Field in ui, with room for width letters and a zero.
 * @param width Maximum visible letters for this field.
 * @param source Borrowed text ending at the zero after the value.
 */
static void copy_phrase(char *destination, unsigned int width, const unsigned char *source) {
    /* The widest label fits inside 480 / 7 = 68 cells. */
    char converted[69];
    unsigned int used = 0;
    /* Consume one ordinary byte or one pair for each visible letter.
     * Stop at the end of the line, before touching the next field. */
    while (*source) {
        /* Keep the entire previous label if even one letter would spill. */
        if (used >= width || used == sizeof(converted) - 1) return;
        unsigned char cell = *source++;
        /* Spanish accents have a shared first byte in UTF-8. Each
         * second byte below selects an existing picture in the font. */
        if (cell == 0xc3) {
            /* Same positions in both arrays mean the same letter.
             *             á   é   í   ó   ú   ü   ñ   Ñ   É */
            static const unsigned char tails[] = {0xa1,0xa9,0xad,0xb3,0xba,0xbc,0xb1,0x91,0x89};
            static const unsigned char glyphs[] = {0xa0,0x82,0xa1,0xa2,0xa3,0x81,0xa4,0xa5,0x90};
            const unsigned char *match = memchr(tails, *source, sizeof(tails));
            /* A missing or unsupported second byte has no matching cell. */
            if (!match) return;
            cell = glyphs[match - tails];
            ++source;
        } else if (cell < 32 || cell > 126) {
            /* Controls or other encodings would show unrelated symbols. */
            return;
        }
        converted[used++] = (char)cell;
    }
    /* An accidental empty assignment should never hide a button. */
    if (!used) return;
    converted[used] = 0;
    memcpy(destination, converted, used + 1);
}

/**
 * @brief Apply one dictionary to the fixed label fields.
 *
 * A single pass over the text lets us read the Memory Stick in one
 * block. Split a local copy of each line at its first equals sign.
 * For example, pause=Pausar changes just the pause field. Only entries
 * inside [ui] count. A later valid assignment replaces an earlier one.
 *
 * @param bytes Borrowed INI bytes. No trailing zero is required.
 * @param size Number of valid bytes, excluding any spare buffer space.
 */
static void read_dictionary(const unsigned char *bytes, size_t size) {
    int active = 0; /* Ignore notes and other sections before [ui]. */
    /* A UTF-8 editor may add a three-byte marker before the first header. */
    size_t start = size >= 3 && !memcmp(bytes, "\xef\xbb\xbf", 3) ? 3 : 0;
    /* Each pass consumes one line, including a final line with no LF. */
    while (start < size) {
        size_t end = start;
        /* Advance only inside the supplied block. A newline ends this key. */
        while (end < size && bytes[end] != '\n') ++end;
        const unsigned char *row = bytes + start;
        size_t length = end - start;
        start = end + 1;
        /* The longest label has 60 letters. Even two UTF-8 bytes each
         * leave room for its key in this 192-byte temporary line. */
        char line[192];
        /* Never interpret the tail of a damaged line as a second key. */
        if (length >= sizeof(line) || memchr(row, 0, length)) continue;
        memcpy(line, row, length);
        line[length] = 0;
        /* Windows editors leave a carriage return before the newline. */
        if (length && line[length - 1] == '\r') line[length - 1] = 0;
        /* A section line changes how we interpret the following entries. */
        if (line[0] == '[') {
            active = !strcmp(line, "[ui]");
            continue;
        }
        char *equals = strchr(line, '=');
        /* Skip blank lines, comments and assignments outside [ui]. */
        if (!active || !equals || line[0] == ';' || line[0] == '#') continue;
        *equals = 0;
        /* Compare one key per step. An unfamiliar key changes nothing. */
        for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) {
            /* Only the matching field can receive this phrase. */
            if (strcmp(fields[i].key, line)) continue;
            copy_phrase(fields[i].destination, fields[i].width, (unsigned char *)(equals + 1));
            /* Each key has a unique destination. Move to the next line. */
            break;
        }
    }
}

/**
 * @brief Load the confirmed row's labels before the next draw.
 *
 * Switching from System on a Spanish PSP to Español changes which
 * preference we should save but keeps the same dictionary. Only a
 * different set of words needs a read. During startup the empty title
 * tells us that neither language is ready yet.
 *
 * @param choice Row confirmed in Settings, or the saved startup choice.
 */
void language_apply(Language choice) {
    /* A bad menu index must never become a path or an array index. */
    if ((unsigned int)choice >= LANGUAGE_COUNT) return;
    int spanish = choice == LANGUAGE_SPANISH || (choice == LANGUAGE_SYSTEM && system_spanish);
    int previous = language_choice == LANGUAGE_SPANISH ||
                   (language_choice == LANGUAGE_SYSTEM && system_spanish);
    language_choice = choice;
    /* Changing only how the same language was chosen needs no file. */
    if (ui.settings[0] && previous == spanish) return;
    /* Start with a complete set so missing edits never leak old words. */
    read_dictionary(spanish ? spanish_ini : english_ini,
                    spanish ? size_spanish_ini : size_english_ini);
    FILE *file = fopen(spanish ? "languages/es.ini" : "languages/en.ini", "rb");
    /* The built-in copy also serves incomplete installations. */
    if (!file) return;
    /* Use temporary stack only while switching. One extra byte detects
     * files larger than 8 KiB without accepting half a final phrase. */
    unsigned char buffer[8192 + 1];
    size_t count = fread(buffer, 1, sizeof(buffer), file);
    int complete = count < sizeof(buffer) && !ferror(file);
    fclose(file);
    /* Only a complete, readable file can override the bundled text. */
    if (complete) read_dictionary(buffer, count);
}

/**
 * @brief Choose the opening language before main draws its first tab.
 *
 * A Spanish console normally opens on Reproductor. A saved en chooses
 * English even there. Store the row separately from the resolved language
 * so System will follow a later change in the PSP menu.
 */
void language_init(void) {
    int system = PSP_SYSTEMPARAM_LANGUAGE_ENGLISH;
    /* Only a successful Spanish reading changes the English default. */
    system_spanish = sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &system) == 0 &&
                     system == PSP_SYSTEMPARAM_LANGUAGE_SPANISH;
    saved_choice = LANGUAGE_SYSTEM;
    FILE *file = fopen(LANGUAGE_PATH, "r");
    /* On first run there is no preference to read or create. */
    if (file) {
        char value[8]; /* "system" and its final zero fit comfortably. */
        int found = storeReadString(file, "language", "choice", value, sizeof(value));
        fclose(file);
        /* Check only complete choices. Unknown words leave System active. */
        for (int i = 0; found && i < LANGUAGE_COUNT; ++i) {
            /* A match gives the same index used by the Settings cursor. */
            if (!strcmp(value, codes[i])) saved_choice = (Language)i;
        }
    }
    language_apply(saved_choice);
}

/**
 * @brief Remember an override without rewriting the other preferences.
 *
 * Moving between rows previews a choice. Only a confirmation changes
 * language_choice. Comparing that row with the one read at startup also
 * avoids a write if the listener changes their mind before exiting.
 *
 * @return 1 when saved or unchanged, 0 when a write or close failed.
 */
int language_save(void) {
    /* Keep even the modification time intact if there was no change. */
    if (language_choice == saved_choice) return 1;
    sceIoMkdir("store", 0777);
    FILE *file = fopen(LANGUAGE_PATH, "w");
    /* A read-only card must still allow the player to close. */
    if (!file) return 0;
    int written = fprintf(file, "[language]\nchoice=%s\n", codes[language_choice]);
    /* Close first so a failed write cannot leave the file open. */
    if (fclose(file) != 0 || written < 0) return 0;
    saved_choice = language_choice;
    /* A second save of the same value can now skip the write. */
    return 1;
}
