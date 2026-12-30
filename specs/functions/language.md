# Changing the language

Press **L** from Now Playing, move down to **Language** and press **×**.
Highlight **Español**. Circle returns to the previous menu unchanged.
Confirm with **×** or Right instead and the highlighted row now reads
**Idioma**. The tab above reads **Ajustes**. To switch back, open
**Idioma** and choose **English**. Both names stay recognizable in either
language.

On the first launch **System** follows a Spanish PSP and uses English
for every other language or a failed query. If you select **English**
explicitly, later changes to the PSP language have no effect. Choose
**System** again to follow the console. YAPMP never changes the PSP setting.

```mermaid
flowchart TD
    A[Launch] --> B[Read PSP language and store/language.ini]
    B --> C{Explicit choice?}
    C -->|Yes| D[Use the selected language]
    C -->|No| E[Spanish on a Spanish PSP, English otherwise]
    D --> F[Load bundled labels and apply valid INI edits]
    E --> F
    F --> G[Draw from RAM]
    G -->|Move highlight or cancel| G
    G -->|Confirm a different language| F
    G -->|Exit| H{Changed preference?}
    H -->|Yes| I[Write store/language.ini once]
    H -->|No| J[Leave it alone]
```

The preference records the selected row as `system`, `en` or `es`.
For example, with the player closed you can choose Spanish with this file.

```ini
[language]
choice=es
```

## Editing a phrase

Edit [en.ini](../../src/languages/en.ini) or [es.ini](../../src/languages/es.ini)
to change the defaults for a build. The SDK embeds both dictionaries.
The [installer](asset-tools.md#build) also puts editable copies in
`language/dictionary/` next to the EBOOT and the PSPLink player. Adjust those copies
directly to test wording without recompiling. PSPLink uses `tmp/language/dictionary/`.
Reopen the app or switch away and back to read an edit.

Save as UTF-8. Keep the section and spell the keys exactly as in the
original, with no spaces around the equals sign. This example changes
only the Settings caption.

```ini
[ui]
settings=Opciones
```

Try `settings=Opciones del sistema` next. The tab has 100 pixels.
The [width list](../../src/languages/labels.def) allows 13 letters, so
the too-long caption leaves the bundled Spanish **Ajustes** in place.
A missing file also leaves the original table intact. A dictionary can
use up to 8 KiB, with each line shorter than 192 bytes before LF. Keep
one assignment per line. The last valid value wins.

The font supports printable ASCII plus **á é í ó ú ü ñ Ñ É** here.
An unsupported letter rejects that phrase. One accented vowel occupies
one font cell after conversion. The two INIs supply all interface words,
including errors, the Art notification, text badges and the labels used
when icon images are missing. Album names, song tags, filenames, numbers
and the drawings on the theme sheets keep their original forms.

## Follow a frame

[Main](../003-now-playing.md#main) initializes the words before the first
draw. The [Settings input handler](settings.md#settings_screen_update)
applies only a confirmed choice. The [menu](settings.md#settings_screen_render)
and [tab bar](../003-now-playing.md#tab_bar_render) reuse the addresses of the
same fixed arrays. Changing the bytes there changes the next picture.
The file worker sends an error code so even a failure already on screen
can be translated when [Browse](../002-folder-playback.md#file_browser_screen_render)
draws again.

The current build has 103 fields using 1,400 bytes for live text.
The two original dictionaries occupy 4,064 bytes together. Reading a
replacement temporarily uses a 4,097-byte buffer, with one extra byte to
detect an oversized file. No frame reads translation files, allocates
strings on the heap or needs a new texture in VRAM.

### [`language_init`](../../src/state/language.c#L253)

If the PSP is set to Spanish, a first launch shows Ajustes. Save English
and launch again on that same console. The reader now finds en in
the file, so it selects English. A spelling mistake such as eng leaves
System in charge.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`language_apply`](../../src/state/language.c#L231)

On a Spanish PSP, confirming Español while System is selected still
changes the preference. The words are already Spanish, so there is
no need to reopen the file. Switching to English first restores every
bundled English label. A partial external file can then change just one.

<details>
<summary>Read the full function</summary>

```c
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
                    spanish ? size_spanish_ini : size_english_ini, 1);
    installed_dictionary(spanish, 1); /* Keep usable edits even if another line failed. */
}
```

</details>

### [`read_dictionary`](../../src/state/language.c#L123)

The [background check](../integrity.md#language_check) asks for the same
width and character tests as main with no destination for the new phrase.
The seen array also catches duplicate and missing keys.

Follow the line pause=Pausar. The first equals sign becomes a zero
in a temporary copy. The loader can now compare pause with each key
and send Pausar to the matching field. Advancing past the newline
before testing the key keeps even an invalid line from repeating.

<details>
<summary>Read the full function</summary>

```c
static int read_dictionary(const unsigned char *bytes, size_t size, int apply) {
    unsigned char seen[sizeof(fields) / sizeof(*fields)] = {0}; /* One byte per key. */
    int valid = 1, header = 0; /* A repeated section is ambiguous even if empty. */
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
        if (length >= sizeof(line) || memchr(row, 0, length)) {
            valid = 0;
            continue; /* The following line starts at a known boundary. */
        }
        memcpy(line, row, length);
        line[length] = 0;
        /* Windows editors leave a carriage return before the newline. */
        if (length && line[length - 1] == '\r') line[length - 1] = 0;
        /* A section line changes how we interpret the following entries. */
        if (line[0] == '[') {
            active = !strcmp(line, "[ui]");
            /* Only the first [ui] belongs in this dictionary. */
            if (!active || header) valid = 0;
            header = 1;
            continue;
        }
        char *equals = strchr(line, '=');
        /* A comment may contain examples with equals signs. */
        if (!line[0] || line[0] == ';' || line[0] == '#') continue;
        /* A misplaced translation cannot override a field. */
        if (!active || !equals) {
            valid = 0;
            continue; /* Later well-formed lines can still help the reader. */
        }
        *equals = 0;
        int known = 0;
        /* Compare one key per step. An unfamiliar key changes nothing. */
        for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) {
            /* Only the matching field can receive this phrase. */
            if (strcmp(fields[i].key, line)) continue;
            known = 1;
            /* Check the value even on a duplicate. Main still uses the last
             * usable spelling, as it did before adding the warning. */
            if (!copy_phrase(apply ? fields[i].destination : NULL, fields[i].width,
                             (unsigned char *)(equals + 1)) || seen[i]) valid = 0;
            seen[i] = 1;
            /* Each key has a unique destination. Move to the next line. */
            break;
        }
        /* A typo such as puase must not pass just because pause also exists. */
        if (!known) valid = 0;
    }
    /* Any zero left in the table means one label has no translation. */
    return valid && !memchr(seen, 0, sizeof(seen));
}
```

</details>

### [`copy_phrase`](../../src/state/language.c#L65)

Try Español. The two bytes for ñ turn into one picture, so the whole
word occupies seven cells. The temporary array lets the reader reject
a phrase ending with an unsupported letter without leaving a half
translated button on the next frame.

<details>
<summary>Read the full function</summary>

```c
static int copy_phrase(char *destination, unsigned int width, const unsigned char *source) {
    /* The widest label fits inside 480 / 7 = 68 cells. * @return One for a complete, displayable phrase, zero to keep the fallback.
 */
    char converted[69];
    unsigned int used = 0;
    /* Consume one ordinary byte or one pair for each visible letter.
     * Stop at the end of the line, before touching the next field. * @return One for a complete, displayable phrase, zero to keep the fallback.
 */
    while (*source) {
        /* Keep the entire previous label if even one letter would spill. * @return One for a complete, displayable phrase, zero to keep the fallback.
 */
        if (used >= width || used == sizeof(converted) - 1) return 0;
        unsigned char cell = *source++;
        /* Spanish accents have a shared first byte in UTF-8. Each
         * second byte below selects an existing picture in the font. * @return One for a complete, displayable phrase, zero to keep the fallback.
 */
        if (cell == 0xc3) {
            /* Same positions in both arrays mean the same letter.
             *             á   é   í   ó   ú   ü   ñ   Ñ   É * @return One for a complete, displayable phrase, zero to keep the fallback.
 */
            static const unsigned char tails[] = {0xa1,0xa9,0xad,0xb3,0xba,0xbc,0xb1,0x91,0x89};
            static const unsigned char glyphs[] = {0xa0,0x82,0xa1,0xa2,0xa3,0x81,0xa4,0xa5,0x90};
            const unsigned char *match = memchr(tails, *source, sizeof(tails));
            /* A missing or unsupported second byte has no matching cell. * @return One for a complete, displayable phrase, zero to keep the fallback.
 */
            if (!match) return 0;
            cell = glyphs[match - tails];
            ++source;
        } else if (cell < 32 || cell > 126) {
            /* Controls or other encodings would show unrelated symbols. * @return One for a complete, displayable phrase, zero to keep the fallback.
 */
            return 0;
        }
        converted[used++] = (char)cell;
    }
    /* An accidental empty assignment should never hide a button. * @return One for a complete, displayable phrase, zero to keep the fallback.
 */
    if (!used) return 0;
    converted[used] = 0;
    /* An audit borrows only the widths. It never writes into the live UI. */
    if (destination) memcpy(destination, converted, used + 1);
    return 1; /* A valid phrase counts even when checking the unused language. */
}
```

</details>

### [`language_save`](../../src/state/language.c#L283)

If you select Spanish and go back to System before exiting, the final
row still matches the one on first launch. The card stays untouched.
Leave Spanish selected and a normal exit writes choice=es. A failed
write does not prevent the independent bookmark save.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>
