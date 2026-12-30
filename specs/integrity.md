# Check the installation before and during playback

[Cache rebuild](cache-rebuild.md) · [Settings](functions/settings.md#settings_screen_render) · [Function index](functions/README.md)

## Required at launch

Imagine copying an update and missing `codecs/flac.prx`. Even if the last
song was an MP3, **Incomplete installation** shows that exact path. Press
Cross (or your mapped Confirm key), copy the file from the same release and
reopen YAPMP. If several files are missing, the next launch names the
next problem. A failed launch leaves your saved queue untouched.

```mermaid
flowchart TD
    A[Begin launch checks] --> B{English and Classic definition valid?}
    B -->|Yes| C{Modules and packed sheets the right size?}
    C -->|Yes| D{Required Classic PNGs present?}
    D -->|Yes| H[Select the theme, start graphics and read labels]
    H --> E[Start the worker and restore the queue]
    B -->|No| F[Start the repair display and show the first path]
    C -->|No| F
    D -->|No| F
    F --> G[Exit without saving the queue]
```

Follow [installation_problem](#installation_problem) into
[package_required](#package_required). A launch checks all 17 local PRXs
and eight packed Classic sheets, even with a warm cache. Looking up a
decoder's size leaves it on disk until needed. [The loader and the background scan](#reusing-a-verified-module)
share a successful checksum until the file or build changes.
Sony's firmware supplies the ASF reader separately.

The external English dictionary is required even in Spanish. Both sets of
repair instructions also travel inside the executable, so the message
survives a missing dictionary. A missing Classic folder reports
`themes/classic/theme.ini`. [The repair screen](#require_repair) uses the
themed menu when available and can draw text and a plain panel without it.
The [picture check](#theme_sources_present) accepts a missing selected
variant when its ordinary drawing exists. It leaves decoding and size in
pixels to the worker. Older `active=default` preferences select Classic
in memory without rewriting the original file.

A failure in an optional [theme folder](theme-design.md#schwarzwalder) can still leave a complete Classic installation. In that case the
player opens normally in Classic and reports the failing file in Settings.
The required-file screen still takes priority if Classic itself is damaged.

### Launch checks

- Clean builds checked both output trees and rejected missing or empty
  defaults and a mismatched decoder. Both translations passed the packaging checks.
- [PPSSPP](#checkrequired) and a PSP-3000 via PSPLink blocked launch
  without English, the Classic folder, its Now Playing header, FLAC or
  the POWER guard. Each case showed the path, ignored navigation and
  exited without changing the saved session. The long Spanish example
  kept the filename together on the next line.
- With the required files restored, both platforms reused the ordinary
  folder pixels for an absent selected variant. The PSP accepted the old
  theme preference, played track 7 and paused at 00:04.
- The listener saw the missing FLAC warning and confirmed playback
  after restoration. They recalled exiting with a button other than
  SELECT. The exact button remains unconfirmed. Sending R, Cross and
  Circle twice each in a separate PSPLink run kept the warning open
  until SELECT. Neither run bypassed the warning.
- The standalone EBOOT ran in PPSSPP. The installed version on the
  Memory Stick was left unchanged. A standalone hardware check is pending.

## Checks after startup

Open **Settings**. If the row for **Force rebuild cache** says **Check file**,
highlight it. The footer gives the first file to repair, for example
`themes/classic/icons/circle.png`. The Spanish warning is **Revisar archivo**.
Both languages use the active theme’s highlight, text colors and arrow.
The filename stays exactly as stored on the card.

A drawing for Circle needs a 32 × 20 canvas. Imagine saving a valid 16 × 20
note over it by mistake. The PNG reader can open the file but refuses to
place it in the larger rectangle. The old buttons remain visible. Restore
the drawing and choose **Force rebuild cache → Rebuild**. A clean pass
clears the warning. If another file is damaged, the next name appears.
A restart applies edits to preferences and already loaded fonts and labels.
Checking a file never takes over a pending remap or switches language.

## When the player checks

| Moment | Work |
| --- | --- |
| Packaging | Validate theme layout and translations. Embed the expected name, byte count and checksum for every fixed file in the player. |
| Before first use | Startup loaders enforce their bounds. Unusable labels retain built-in words. A control conflict resets only its group in memory. A Japanese title verifies both tables before the first drawing. Each player-requested PRX load checks its size and date, reading the bytes if no matching record exists. |
| First launch | The [file worker](005-file-worker.md#file_thread) checks both dictionaries, controls, preferences, font, required Classic definition, requested theme definition, fixed files and active image sheets. Urgent requests can run between jobs. |
| Later launches | Repeat the small text checks. Inspect the cached theme and compare each sheet's sources. Reuse a previously checked font with matching size, modification time and trailer. Reuse a fixed file check only for the same size, date and expected checksum. |
| Force rebuild | Read the files again even when they look unchanged. Rebuild valid cache entries while preserving the user's source images and settings. A failure keeps a filename available until another pass. |

## Fixed installation files

Imagine a single byte changed in the FLAC module. Its size still matches.
An MP3 can still play. Settings can name `codecs/flac.prx`
even before you open any FLAC song. Replace it from the matching release
and confirm **Force rebuild cache** to repeat the check. For a service
already started or skipped at launch, restart the player after repair.

The [build list](../makefile#L492) covers all 22 PRXs, nine license notices
and eight packed Classic fallback sheets. The build runs POSIX `cksum` on
the PC. Inspect `tmp/lib/package.sums` to see each result, byte count and
relative filename. Both players include the corresponding C rows. A card
copy needs no external list and cannot replace the expected values during
a rebuild. The [clean build test](../tests/check-build.py) checks the
list against the files distributed in both trees. It compares the FDK and FAAD2
source archives separately on the PC. The PSP checks the notice and PRX.

```mermaid
flowchart TD
    A[Startup or rebuild] --> B{Unchanged and previously checked?}
    B -->|Normal launch only| C[Skip to next file]
    B -->|New, changed or forced| D[Compare size and checksum]
    D -->|Mismatch| E[Show first filename in Settings]
    D -->|Match| F[Remember date and expected sum]
    G[Player requests a PRX] --> H{Matching size, date and build checksum?}
    H -->|Yes| I[Pass its path to the loader]
    H -->|No| K{File matches the build on a full read?}
    K -->|Yes| I
    K -->|No| J[Return a load error to that feature]
```

## Reusing a verified module

Play FLAC, switch to Opus, then return to FLAC. The PSP still needs
to load FLAC if it was unloaded. The improvement saves the separate
read that used to check all 406,754 bytes again before loading it.

1. [Main](#package_begin) reads `cache/package.key` before the first
   service starts. 36 records of eight bytes take 288 bytes. Each
   contains a date and the expected checksum from the last scan. A saved
   date of zero means no reusable result. A different build checksum
   invalidates that entry. An incomplete table invalidates all entries.
2. [The first request](#verify_file) can come from the worker or a song.
   Both check the size and date. On a miss, a full check reads in 4 KiB
   chunks. Only a match leaves a reusable date. The shared dates use
   36 × 4 = 144 bytes of RAM. Each is atomic, so another thread reads a
   complete date even while a check finishes. Two simultaneous first
   requests can both do the work. Neither has to wait for the other.
3. [The worker](#package_step) alone writes the table after a changed or
   forced pass. A later load can update the date in RAM without writing
   to the card. If the worker has already passed that row, the next launch
   may have to check it again. A decoder already in RAM needs no new load.
4. [The loader](#package_load) uses the app directory captured on main
   in a 1,025-byte buffer. A different absolute path always gets a full
   check even if the last two components match.

**Limit.** A changed file with the same byte count and timestamp can
escape detection. The saved dates are editable too. This is a shortcut
for accidental damage on a trusted card. It cannot prove authenticity.
Use **Settings → Force rebuild cache** to disregard every date and read
all bytes. A failed check clears that date and blocks the next load of a
bad module. It does not unload a running module.

### Measuring verification on PSP

Build the [silent test](#main) with
`./pspdev.sh make -f tests/psplink/package_probe.mk tmp/reuse/probe.prx`.
Run it beside disposable copies of the matching codecs, themes and
licenses with an empty cache directory. Run it again with that cache
intact. It counts file opens and times verification using a stand-in for
the module loader, so even a deliberately damaged sample never executes.
The report gives the phase, FFmpeg opens, success and microseconds.

These timings predate the two FDK entries. The current table has 36 rows.

| PSP-3000 via PSPLink | First run | Restart with saved dates |
| --- | ---: | ---: |
| Check ffmpeg.prx for the first request | 568.525 ms | 0.574 ms |
| Second request | 0.599 ms | 0.555 ms |
| Ordinary scan of all 30 rows, FFmpeg already checked | 1,071.493 ms | 17.744 ms |
| Forced read of all 30 files | 1,621.300 ms | 1,715.325 ms |

These are single elapsed times over `host0:`. They include USB file
access. CPU utilization, battery consumption and standalone Memory Stick
timings remain unmeasured.

### Results for cached checks

- PPSSPP and the PSP-3000 both skipped the second file read and reused
  the previous launch's record. Changing the saved checksum or file date
  required exactly one new read before reuse. Changing a byte and date
  blocked both requests. Restoring the original passed.
- With the same size and timestamp, the changed byte went unnoticed
  until the forced pass on both platforms. The next request then read
  the file and rejected it. Only the stand-in loader saw this experiment.
- PPSSPP passed the regular cache, integrity and FLAC tests including
  removal of the decoder after launch. The separate format check still
  reported native 48 kHz MP3 unavailable in this emulator.
- PSPLink played the restored MP3, paused at 00:05 and reported
  **Cache rebuilt** after the Settings command. The ordinary launch
  preserved the table's modification time. The forced pass updated it.
- The listener confirmed smooth MP3 playback. They deferred the
  [FLAC and other decoder listening check](../TODO.md) on real hardware.

The player checks its own files. Sony's ASF module lives in firmware.
PSPLink can start helpers before the player exists, so compare those
copies on the PC before the listening run. The standalone player checks
the corresponding card modules itself. Personal mixes, playback history,
music and development artifacts are outside the package list.

## What a check can prove

- **Theme.** The fixed layout supplies dimensions and placement. Required
  graphics must open, decode as PNG and fit exactly. Backgrounds must be
  opaque. A missing optional selected variant can reuse its base drawing.
  [The packer](cache-rebuild.md#theme_cache_step) checks the byte length
  of each shipped native fallback. The package pass also verifies each
  fallback against the original packed pixels. Customize PNGs and INIs
  directly. Build a new package to change the fixed fallbacks. Each
  player-generated file has a separate output checksum. A damaged definition holds back conversion.
- **Dictionary.** [The reader](functions/language.md#read_dictionary)
  checks the 8 KiB limit, section, assignments, duplicates, missing keys,
  supported characters and displayed widths. English remains usable when
  Spanish is broken. These are menu letters, independent of the Japanese
  font used for music titles.
- **Font.** The 233,890-byte pack contains 6,879 names and 6,879 pictures.
  A first or forced check uses 8,192 bytes for a bit per Unicode value
  plus at most 1,920 bytes for 64 rows on the worker stack. Only actual
  music text requests lasting font storage. The 12-byte `cache/font.key`
  stores a check version, modification time and the recorded checksum.
  Damage preserving the timestamp and trailer can escape this shortcut.
  Both a forced check and the actual title loader read the entire pack.
- **Preferences.** The [saved controls](#read_controls) and settings checks
  cover controls, language, display, startup, HOLD and Classic selection.
  A missing optional setting uses defaults. A missing installed resource
  gets a warning. Playback history and mixes have their own readers and
  are outside this installation check.

This detects installation mistakes and accidental corruption. It does
not establish who made a file. A successful pass says nothing about files
changed afterward. No file checks run in a drawing call.

## Fixed file verification

- A clean build verified the same 30 files in both output trees and checked
  them against the PC checksums. Idle builds reused all objects. Confirmed
  that the added failures use the existing editable warning, footer and
  theme. Both dictionaries still pass the packaged key and width checks.
- PPSSPP passed the six cache cases, including a warm launch that left
  the date table untouched and a full rebuild while audio continued.
- PPSSPP passed the installation test. Flipping the final bit of the
  theme module preserved its size and header. The log showed no loader
  attempt for that module. The short FFmpeg module, missing libogg notice
  and wrong 40-byte palette each named the right file. Restoring all
  copies cleared the warning and allowed theme conversion again. The
  separate FLAC check passed for mono, stereo, 16 and 24 bits and recovery.
- On PSP-3000 through PSPLink, a cold launch named the damaged theme
  module. Only the palette, which needs no decoder, was generated.
  Replacing the module restored all eight sheets. The buttons matched
  the original. Forced checks reported the short FFmpeg module, missing
  notice and damaged palette separately. Restoring them cleared the
  warning. A warm launch preserved the date table's modification time.
- Two automated runs with PSPLink screenshots stalled during MP3
  playback, once on Loading and once at 00:05. The audio thread was
  waiting. No PSPLink exception appeared. The cause remains open.
  On a fresh session with no screenshots until pause, a rebuild wrote
  a new check table and track 7 reached 00:15. The physical card's
  standalone installation was left unchanged.
- The listener separately approved playback and the rebuild using the
  regular PSPLink player with physical controls and the volume reader.
  PSPLink confirmed the player and helpers had unloaded afterward.

## Earlier resource verification

- The host mapping and Japanese text checks passed. A clean package build
  verified all 253 keys in each language, Classic, both font copies and the
  modules. The PSPLink and standalone launch paths use the same assets.
- PPSSPP passed `--integrity`, all six `--cache` cases and the five
  `--controls` launches. All eight `--settings` launches passed with the
  emulator restricted to one host CPU after two debugger screenshot
  timeouts. This affected only the test process. The integrity test
  checks the footer as well as the original
  button sheet after each recovery. See [the input cases](#checkinstallation).
- On the PSP-3000 over PSPLink, the missing inactive translation, long
  active label, duplicate, control conflict, invalid delay, damaged font,
  invalid color and three bad Circle images each named the correct file.
  Both language versions fit. The warning cleared after repairs. The
  working button image matched the original and a warm launch kept the
  font stamp unchanged.
- The listener confirmed smooth playback, a completed rebuild and no
  warning with the healthy files. This was a separate PSPLink run with
  the regular volume meter, English labels and Cross to confirm. The
  standalone release on the physical card was left unchanged.

## Function walkthrough

Follow [the worker](005-file-worker.md#file_thread) through one step,
then [the handoff](005-file-worker.md#file_worker_poll) into Settings.
The worker can reuse its result buffer after main copies the path.

### [`installed_dictionary`](../src/state/language.c#L197)

The extra byte after 8 KiB detects an oversized file. During a check each phrase goes only through a temporary font conversion. On main the same reader overlays the built-in dictionary.

<details>
<summary>Read the full function</summary>

```c
static int installed_dictionary(int spanish, int apply) {
    FILE *file = fopen(spanish ? "language/dictionary/es.ini" : "language/dictionary/en.ini", "rb");
    /* Missing files leave the built-in words in place. */
    if (!file) return 0;
    unsigned char buffer[8192 + 1]; /* The extra byte detects a truncated read. */
    size_t count = fread(buffer, 1, sizeof(buffer), file);
    int complete = count < sizeof(buffer) && !ferror(file);
    fclose(file);
    /* Never parse a prefix. It could end halfway through a valid key. */
    return complete && read_dictionary(buffer, count, apply);
}
```

</details>

### [`language_check`](../src/state/language.c#L217)

Try a Spanish dictionary without settings. The worker reports the gap even on an English console and the label already on screen stays unchanged.

<details>
<summary>Read the full function</summary>

```c
int language_check(int spanish) {
    return installed_dictionary(spanish, 0); /* No live destinations. */
}
```

</details>

### [`read_controls`](../src/input/controls.c#L292)

Read back = CROSS in two stages. Isolate the role name and then the button. The two groups are checked independently after reading all assignments so a complete swap works in either order.

<details>
<summary>Read the full function</summary>

```c
static int read_controls(unsigned char *map, int seed) {
    /* A partial map inherits the unchanged assignments before validation. */
    for (int i = 0; i < CONTROL_ROLE_COUNT; ++i) map[i] = roles[i].standard;
    FILE *file = fopen(CONTROLS_PATH, "r");
    /* A cache check is read-only, even if the file disappeared. */
    if (!file) {
        /* Startup owns assigned and can save its defaults once. */
        if (seed && errno == ENOENT) write_controls(CONTROLS_PATH, "a");
        return 0; /* The caller still has working defaults in memory. */
    }
    int malformed = 0; /* Report unknown headers without disabling usable groups. */
    char line[128]; /* A normal assignment fits in 24 bytes. Allow extra spaces. */
    int section = -1; /* Ignore other sections and text before the first header. */
    int invalid[2] = {0}; /* Navigation and playback can fail independently. */
    unsigned int seen = 0; /* One bit for each of the 21 roles across both groups. */
    /* Read through the last line. Copy button numbers before reusing line. */
    while (fgets(line, sizeof(line), file)) {
        /* Discard a long line as a unit. A fragment must never become a key. */
        if (!strchr(line, '\n') && !feof(file)) {
            /* Reject only the group that contained the cut line. */
            if (section >= 0) invalid[section] = 1;
            /* Consume the rest until its newline or the end of the file. */
            while (fgets(line, sizeof(line), file) && !strchr(line, '\n')) {}
            continue;
        }
        /* A comment can follow a button. Strip it and the line ending first. */
        line[strcspn(line, ";#\r\n")] = 0;
        char *key = line + strspn(line, " \t");
        /* Empty lines and comments do not affect the current section. */
        if (!*key) continue;
        /* A header changes which set of action names we search. */
        if (*key == '[') {
            char *tail = key + strcspn(key, " \t");
            /* Preserve the original header interpretation but warn
             * about extra words after a complete section name. */
            if (tail[strspn(tail, " \t")]) malformed = 1;
            *tail = 0;
            section = !strcasecmp(key, "[navigation]") ? 0 :
                      !strcasecmp(key, "[now_playing]") ? 1 : -1;
            /* Preserve the old behavior of ignoring unfamiliar sections. */
            if (section < 0) malformed = 1;
            continue;
        }
        /* Leave an unknown future section alone until another header. */
        if (section < 0) {
            malformed = 1;
            continue; /* No group can claim this assignment. */
        }
        /* Separate the two words in place. For "back = CROSS" skip the
         * spaces after back to check for '=' before terminating the key.
         * Reject a missing separator or extra words like "CROSS CIRCLE". */
        char *end_name = key + strcspn(key, " \t=");
        char *equals = end_name + strspn(end_name, " \t");
        /* Anything but '=' here is a broken assignment. */
        if (*equals != '=') {
            invalid[section] = 1;
            continue;
        }
        *end_name = 0;
        char *value = equals + 1;
        value += strspn(value, " \t");
        char *end_value = value + strcspn(value, " \t");
        /* Trailing whitespace is harmless, another button is ambiguous. */
        if (end_value[strspn(end_value, " \t")]) {
            invalid[section] = 1;
            continue;
        }
        *end_value = 0;
        /* Older installations wrote exit=SELECT in both groups. Ignore
         * that retired row so a custom Confirm key survives the upgrade.
         * The next real edit writes only the actions that still exist. */
        if (!strcasecmp(key, "exit")) continue;
        int role = section ? PLAYER_PLAY_PAUSE : NAV_CONFIRM;
        int end = section ? CONTROL_ROLE_COUNT : PLAYER_PLAY_PAUSE;
        /* Stop at the named action or the first slot in the next group. */
        while (role < end && strcasecmp(key, roles[role].name)) ++role;
        int button = 0;
        /* A name absent from the twelve game buttons cannot claim HOLD or POWER. */
        while (button < CONTROL_BUTTON_COUNT && strcasecmp(value, buttons[button].name)) ++button;
        /* Only known, unique rows enter the live table. Short circuiting
         * keeps the shift within the 19 meaningful positions. */
        if (role == end || button == CONTROL_BUTTON_COUNT || (seen & (1u << role))) {
            invalid[section] = 1;
            continue;
        }
        seen |= 1u << role;
        map[role] = button;
    }
    /* A device error can hide an entire section, so trust neither half. */
    int failed = ferror(file);
    fclose(file);
    /* Run both checks. A broken navigation group must never skip the
     * independent conflict check for playback. */
    int navigation = validate_controls(map, NAV_CONFIRM, PLAYER_PLAY_PAUSE, failed || invalid[0]);
    int player = validate_controls(map, PLAYER_PLAY_PAUSE, CONTROL_ROLE_COUNT, failed || invalid[1]);
    return seen && !malformed && navigation && player;
}
```

</details>

### [`controls_check`](../src/input/controls.c#L397)

A private map lasts only until this call returns. Even a file claiming Circle twice cannot change the button needed to close the screen.

<details>
<summary>Read the full function</summary>

```c
int controls_check(void) {
    unsigned char trial[CONTROL_ROLE_COUNT]; /* This map expires on return. */
    return read_controls(trial, 0); /* The worker never writes a control file. */
}
```

</details>

### [`valid_preference`](../src/state/settings.c#L486)

For a saved timer of 15, compare the whole word with each permitted choice. Neither 15x nor 015 can pass by sharing digits with a valid number.
The same principle applies to opacity. A label needs six hexadecimal
digits, while a menu shadow needs exactly eight. If `menu_shadow=1234567`,
the reader names the INI instead of silently losing the last digit.

<details>
<summary>Read the full function</summary>

```c
static int valid_preference(Preference kind, const char *value) {
    /* These short lists cover every allowed word. A match ends the
     * lookup immediately. The numeric choices below share the menu arrays. */
    switch (kind) {
    case THEME_NAME:
        /* Match the loader's 31-byte limit. A safe folder may still
         * be incomplete, so the separate theme check opens its files. */
        return strlen(value) < SETTINGS_ACTIVE_THEME_MAX && isSafeThemeName(value);
    case VOLUME_KEYS:
        return !strcmp(value, "accept") || !strcmp(value, "ignore");
    case LANGUAGE:
        return !strcmp(value, "system") || !strcmp(value, "en") || !strcmp(value, "es");
    case EDGES:
        return !strcmp(value, "smooth") || !strcmp(value, "sharp") || !strcmp(value, "crisp");
    case OVERLAY:
        /* Menu shadows and HOLD include a final opacity byte. For example
         * 00000080 darkens the screen without hiding the selection. */
        return strlen(value) == 8 && strspn(value, "0123456789abcdefABCDEF") == 8;
    case INK:
        /* All six digits must be present, including leading zeros. */
        return strlen(value) == 6 && strspn(value, "0123456789abcdefABCDEF") == 6;
    case STARTUP:
        /* Try each current disk spelling before rejecting an old mode. */
        for (int i = 0; i < START_MODE_COUNT; ++i) {
            /* One exact word identifies a complete menu choice. */
            if (!strcmp(value, startup_names[i])) return 1;
        }
        return 0; /* The opening song will use the default mode. */
    case DELAY:
    case POWER_MS:
        break; /* Both timers are stored as decimal numbers. */
    }
    const unsigned int *choices = kind == DELAY ? settings_delays : settings_power_ms;
    int count = kind == DELAY ? SETTINGS_DELAY_COUNT : SETTINGS_POWER_COUNT;
    /* Format each permitted number once, stopping at a match or the end. */
    for (int i = 0; i < count; ++i) {
        char text[12]; /* Enough for an unsigned 32-bit value and its final zero. */
        snprintf(text, sizeof(text), "%u", choices[i]);
        /* Whole-string comparison keeps units such as "ms" out of the file. */
        if (!strcmp(value, text)) return 1;
    }
    return 0; /* No menu row represents this number. */
}
```

</details>

### [`check_preferences`](../src/state/settings.c#L542)

In the HOLD file the first value sets bit zero and the second sets bit one. If the same key appears a second time, its bit is already set. The reader rejects the ambiguity without changing the saved file.

<details>
<summary>Read the full function</summary>

```c
static int check_preferences(FILE *file, const PreferenceRule *rules, size_t count) {
    char section[32] = ""; /* An assignment before any header has no owner. */
    unsigned int seen = 0; /* One bit per accepted rule. */
    int legacy = 0; /* Set only for the two retired sections below. */
    /* Each turn consumes one line. EOF can follow its final value directly. */
    for (;;) {
        char line[STORE_LINE_MAX];
        size_t used = 0;
        int ch;
        /* Check every byte before making a C string. A hidden zero could
         * otherwise turn "15 followed by garbage" into a valid 15. */
        while ((ch = fgetc(file)) != EOF && ch != '\n') {
            /* Reject a broken line as a unit. The caller closes the file. */
            if (!ch || used + 1 >= sizeof(line)) return 0;
            line[used++] = (char)ch;
        }
        /* A copied file containing no assignments may be a truncated
         * transfer. A single edge preference or color still suffices
         * for Classic because all omitted colors have built-in values. */
        if (ch == EOF && !used) return !ferror(file) && seen;
        line[used] = 0;
        char *text = line + strspn(line, " \t\r");
        /* Whole-line comments and blank lines cannot supply a key. */
        if (!*text || *text == '#' || *text == ';') continue;
        size_t end = strlen(text);
        /* Remove trailing spaces including the CR of a Windows line ending. */
        while (end && strchr(" \t\r", text[end - 1])) text[--end] = 0;
        /* A section name lasts until the next bracketed line. */
        if (*text == '[') {
            /* At least one character must fit between the two brackets. */
            if (end < 3 || text[end - 1] != ']' || end - 2 >= sizeof(section)) return 0;
            text[end - 1] = 0;
            strcpy(section, text + 1);
            legacy = rules[0].kind == THEME_NAME &&
                     (!strcmp(section, "audio") || !strcmp(section, "file_browser"));
            size_t i = 0;
            /* At least one rule must recognize a current section. */
            while (i < count && strcmp(section, rules[i].section)) ++i;
            /* A misspelled header must not discard an entire group silently. */
            if (i == count && !legacy) return 0;
            continue; /* The value must be on a later line. */
        }
        char *equals = strchr(text, '=');
        /* Only key=value pairs belong inside a section. */
        if (!equals || equals == text) return 0;
        *equals = 0;
        /* Retired options remain readable to older builds and have no effect here. */
        if (legacy) continue;
        char *value = equals + 1;
        value += strspn(value, " \t");
        /* Walk back over spaces between the key and the equals sign. */
        while (equals > text && strchr(" \t", equals[-1])) *--equals = 0;
        size_t i = 0;
        /* Color constants are uppercase in C but the INI reader uses
         * lowercase letters. Accept only names the reader will find. */
        if (!strcmp(section, "colors") && strpbrk(text, "ABCDEFGHIJKLMNOPQRSTUVWXYZ")) return 0;
        /* Compare one rule at a time. Both section and spelling must match. */
        for (; i < count; ++i) {
            /* A key in a different section cannot supply this value. */
            if (strcmp(section, rules[i].section)) continue;
            /* C color names are uppercase, while the INI uses lowercase.
             * Both opaque colors and overlays follow the same spelling rule. */
            int color = rules[i].kind == INK || rules[i].kind == OVERLAY;
            int match = color ? !strcasecmp(text, rules[i].name) :
                                               !strcmp(text, rules[i].name);
            /* Keep this rule number to detect duplicates below. */
            if (match) break;
        }
        /* An absent or duplicated key has no unambiguous interpretation. */
        if (i == count || (seen & (1u << i)) || !valid_preference(rules[i].kind, value)) return 0;
        seen |= 1u << i;
    }
}
```

</details>

### [`settings_check`](../src/state/settings.c#L628)

A file of defaults can be absent. The worker still reads each file that exists and keeps the first failing path. Classic has its own check because an invalid color should leave working theme sheets alone.
The final column in colors.def chooses six or eight digits in both designs.
A missing key retains its fallback value, while a malformed explicit key
identifies the affected file.

<details>
<summary>Read the full function</summary>

```c
const char *settings_check(const char *theme) {
    /* Main checks before the worker starts. Later the worker alone
     * checks folders. Copy any failing path before asking again. */
    static char optionalDefinition[sizeof("themes//theme.ini") + SETTINGS_ACTIVE_THEME_MAX];
    /* The validated name fits in 31 bytes. No folder is needed when
     * inspecting the ordinary preferences. */
    if (theme) snprintf(optionalDefinition, sizeof(optionalDefinition), "themes/%s/theme.ini", theme);
    static const PreferenceRule rules[] = {
        {"theme", "active", THEME_NAME}, {"display", "return_seconds", DELAY},
        {"playback", "startup", STARTUP}, {"hold", "power_ms", POWER_MS},
        {"hold", "volume_keys", VOLUME_KEYS}, {"language", "choice", LANGUAGE},
        {"icons", "edges", EDGES},
#define COLOR(name, value, digits) {"colors", #name, digits == 8 ? OVERLAY : INK},
#include "themes/classic/colors.def"
#undef COLOR
    };
    /* Each file owns a contiguous slice above. The shared theme slice extends
     * through all colors, even when a future theme adds another one. */
    static const struct { const char *path; size_t first, count; } files[] = {
        {DEFAULT_SETTINGS_PATH, 0, 1}, {DISPLAY_PATH, 1, 1}, {PLAYBACK_PATH, 2, 1},
        {HOLD_PATH, 3, 2}, {"store/language.ini", 5, 1},
        {"themes/classic/theme.ini", 6, sizeof(rules) / sizeof(*rules) - 6},
        {optionalDefinition, 6, sizeof(rules) / sizeof(*rules) - 6}
    };
    _Static_assert(sizeof(rules) / sizeof(*rules) <= 32, "Check the seen mask width");
    const char *issue = NULL; /* Show the first failure, but inspect every file. */
    /* Rows [0,5) are preferences. Always inspect Classic at row 5 for
     * a theme check. Row 6 checks only the requested alternative. */
    int end = theme ? 6 + (strcmp(theme, DEFAULT_ACTIVE_THEME) != 0) : 5;
    /* Advance one file per turn. Stop before the first unrelated row. */
    for (int i = theme ? 5 : 0; i < end; ++i) {
        FILE *file = fopen(files[i].path, "rb");
        /* No setting needs to be written just to select a default. */
        if (!file && !theme && errno == ENOENT) continue;
        int valid = file && check_preferences(file, rules + files[i].first, files[i].count);
        /* A bad line may have stopped the scan before EOF. */
        if (file) fclose(file);
        /* Keep the earliest actionable filename stable until the next check. */
        if (!valid && !issue) issue = files[i].path;
    }
    return issue; /* NULL means all required data was readable. */
}
```

</details>

### [`check_tables`](../src/lib/music_text.c#L44)

For character number 9, 9 divided by 8 selects byte 1. The remainder 1 selects its second bit. A filename mapping sets that bit, then exactly one drawing must clear it. This verifies both tables without copying them during a scan.

<details>
<summary>Read the full function</summary>

```c
static int check_tables(FILE *file, unsigned short *output) {
    unsigned char letters[8192] = {0}; /* One bit per 16-bit Unicode number. */
    unsigned short block[64 * PICTURE]; /* A name row takes only two words. */
    unsigned int hash = 2166136261u; /* Same starting value as pack-japanese.py. */
    /* Pass zero checks the filename map. Pass one checks its drawings. */
    for (int pictures = 0; pictures <= 1; ++pictures) {
        int stride = pictures ? PICTURE : PAIR;
        unsigned int previous = 0; /* Both tables start with a nonzero key. */
        /* Read up to 64 more complete rows until this table is exhausted. */
        for (int first = 0; first < LETTERS; first += 64) {
            int count = LETTERS - first < 64 ? LETTERS - first : 64;
            size_t bytes = count * stride * sizeof(*block);
            /* A truncated final row would shift the checksum into the image. */
            if (fread(block, 1, bytes, file) != bytes) return 0;
            const unsigned char *data = (const unsigned char *)block;
            /* Mix in each byte once. Unsigned wrap matches the packer's mask. */
            for (size_t i = 0; i < bytes; ++i) hash = (hash ^ data[i]) * 16777619u;
            /* Check one row at a time, never reading beyond this batch. */
            for (int i = 0; i < count; ++i) {
                const unsigned short *row = block + i * stride;
                unsigned int code = row[pictures ? 0 : 1];
                /* A repeated key, zero or UTF-16 surrogate cannot name one glyph. */
                if (row[0] <= previous || !code || (code >= 0xd800 && code <= 0xdfff)) return 0;
                previous = row[0];
                unsigned char *slot = &letters[code / 8];
                unsigned int bit = 1u << (code % 8); /* Letter 9 uses byte 1, bit 1. */
                int mapped = (*slot & bit) != 0;
                /* Pass zero needs a free bit. Pass one needs the previously marked name. */
                if (mapped != pictures) return 0;
                *slot ^= bit; /* First visit marks the name. Second consumes it. */
                if (pictures) {
                    /* Fourteen visible dots leave the low two bits empty.
                     * A set padding bit means the source used another layout. */
                    for (int y = 1; y < PICTURE; ++y) {
                        /* The mask 3 selects both unused bits of this row. */
                        if (row[y] & 3) return 0;
                    }
                } else {
                    /* Check both bytes of each Shift JIS key before accepting it. */
                    int lead = row[0] >> 8, trail = row[0] & 255;
                    /* The gap at 0x7f is never a valid trailing byte. */
                    if (!((lead >= 0x81 && lead <= 0x9f) || (lead >= 0xe0 && lead <= 0xef)) ||
                        trail < 0x40 || trail > 0xfc || trail == 0x7f) return 0;
                }
            }
            /* Only a real music label needs the two tables after this call. */
            if (output) {
                memcpy(output, block, bytes);
                output += count * stride;
            }
        }
    }
    unsigned int expected; /* Four final bytes, with no extra data after them. */
    return fread(&expected, 1, sizeof(expected), file) == sizeof(expected) &&
           expected == hash && fgetc(file) == EOF && !ferror(file);
}
```

</details>

### [`music_font_check`](../src/lib/music_text.c#L113)

A warm launch can inspect the final four bytes without keeping any drawings. A forced check starts over at byte zero even if the date and final number match.

<details>
<summary>Read the full function</summary>

```c
int music_font_check(int force) {
    struct stat info;
    /* A wrong size cannot contain both tables and the four-byte trailer. */
    if (stat(FONT_PATH, &info) || info.st_size != LETTERS * (PAIR + PICTURE) * 2 + 4) return 0;
    /* Version one identifies these rules. The last two words remember
     * the modification time and the packer's checksum for this copy. */
    unsigned int key[] = {1, (unsigned int)info.st_mtime, 0};
    FILE *font = fopen(FONT_PATH, "rb");
    /* A missing pack leaves music and the ordinary text font available. */
    if (!font) return 0;
    int stamped = !fseek(font, -4, SEEK_END) && fread(&key[2], 4, 1, font) == 1;
    unsigned int saved[3]; /* A short stamp must never qualify as a hit. */
    FILE *file = !force && stamped ? fopen("cache/font.key", "rb") : NULL;
    /* If caching is unavailable, the streaming check below is sufficient. */
    if (file) {
        int hit = fread(saved, 1, sizeof(saved), file) == sizeof(saved) &&
                  !memcmp(key, saved, sizeof(key)) && fgetc(file) == EOF && !ferror(file);
        fclose(file);
        /* A matching recorded check avoids reading 228 KiB on a warm start. */
        if (hit) {
            fclose(font);
            return 1;
        }
    }
    rewind(font);
    int valid = check_tables(font, NULL);
    fclose(font);
    /* A failed check invalidates any earlier success, even with the same date. */
    if (!valid) {
        remove("cache/font.key");
        return 0;
    }
    /* The library normally creates cache first. A read-only card simply
     * repeats the inspection next time. Never write into the font itself. */
    if (stamped && (file = fopen("cache/font.key", "wb"))) {
        fwrite(key, 1, sizeof(key), file);
        fclose(file);
    }
    return 1; /* Only the source's validity matters to the listener. */
}
```

</details>

### [`file_worker_problem`](../src/files/file_worker.c#L930)

The address belongs to main. An empty first byte means the warning can disappear. The worker can meanwhile be checking the next file with its own buffer.

<details>
<summary>Read the full function</summary>

```c
const char *file_worker_problem(void) {
    return warning[0] ? warning : NULL; /* A zero first byte means no issue. */
}
```

</details>

### [`checkInstallation`](../tests/ppsspp-navigation.mjs#L2717)

Start with a missing Spanish word. Fix one input and damage the next, confirming each rebuild with Cross. Compare each screen and verify the cached button sheet after each attempt.

<details>
<summary>Read the full function</summary>

```js
async function checkInstallation() {
    const root = process.argv[2] + '/';
    const cache = root + 'cache/themes/classic/buttons.rgba4444';
    const stamp = root + 'cache/package.key';
    for (let i = 0; i < 200 && !existsSync(stamp); ++i) await delay(50);
    assert.ok(existsSync(root + 'cache/font.key'));
    assert.equal(statSync(stamp).size, 30 * 8);
    for (const key of ['ltrigger', 'down', 'down', 'down', 'down', 'down']) await press(key);
    await capture('missingES', 'd3604014fb43978a19d44f465641d49c205c6e9806c6f2a44af10d50064da968');
    copyFileSync('src/languages/es.ini', root + 'language/dictionary/es.ini');
    const original = readFileSync(theme + 'buttons.rgba4444');
    const icon = 'themes/classic/icons/circle.png';
    const font = 'language/fonts/shinonome14.bin';
    const badFont = readFileSync(root + font);
    badFont[80] ^= 1;
    // A flipped bit leaves both the length and the executable header intact.
    // A checksum failure must prevent even an attempted PSP loader call.
    const module = 'codecs/theme.prx';
    const badModule = readFileSync(root + module);
    badModule[badModule.length - 1] ^= 1;
    const tests = [
        ['wideEN', 'language/dictionary/en.ini', readFileSync(root + 'language/dictionary/en.ini', 'utf8')
            .replace('settings=Settings', 'settings=This text cannot fit the tab'), 'da6b9801efb07876fe796f8f39b358dec6253e03a8c10ef812ca11bfccf55262'],
        // Repeat a valid key. This catches malformed edits even when
        // every line has a supported character set and width.
        ['duplicateEN', 'language/dictionary/en.ini', readFileSync(root + 'language/dictionary/en.ini', 'utf8')
            + '\nsettings=Settings\n', 'da6b9801efb07876fe796f8f39b358dec6253e03a8c10ef812ca11bfccf55262'],
        ['keyConflict', 'store/controls.ini', '[navigation]\nconfirm=CIRCLE\nback=CIRCLE\n', '517fd81fe0395a5aa12cf0a833ba6113c547033a46fd729e6f029f2a951f415d'],
        ['invalidDelay', 'store/display.ini', '[display]\nreturn_seconds=5x\n', '9c1c5b63d28ff6d39919c744fe0d52086589c952adcb6a9eeee1dfbe62147146'],
        ['damagedFont', font, badFont, '6d0d14859447c9ae991b1d1c9bcc22aed0757e22efaf14252e6c5d22a11c9d4b'],
        ['invalidColors', 'themes/classic/theme.ini', '[colors]\nbrowse_ink=ZZZZZZ\n', 'c6f6908adce272dbde7b939dc30f3d045b78c863504ea8d23e28cc0394c16898'],
        ['invalidOpacity', 'themes/classic/theme.ini', '[colors]\nmenu_shadow=1234567\n', 'c6f6908adce272dbde7b939dc30f3d045b78c863504ea8d23e28cc0394c16898'],
        ['missingKey', icon, null, '0ed97d860028aae884299a2f25e53b547c4c2eac27a6c702d4a9888d66b5f052'],
        ['wrongSize', icon, readFileSync(theme + 'icons/song.png'), '0ed97d860028aae884299a2f25e53b547c4c2eac27a6c702d4a9888d66b5f052'],
        ['wrongType', icon, 'this is not a PNG', '0ed97d860028aae884299a2f25e53b547c4c2eac27a6c702d4a9888d66b5f052'],
        ['badModule', module, badModule, '780fea48425a87bc3b028ece6a73b521436a72d5f39af3d3da6baf462b4c3479'],
        ['shortModule', 'codecs/ffmpeg.prx', 'partial', '9caecffbdcfaf9f9dea11ee67b24da4ffc9c631c049f343e430e304a98947d60'],
        ['missingNotice', 'licenses/libogg.txt', null, '401e0f9a66e752dff7a5ad80f389b31f7d98870a8da9bc6a53f3bdd9b375f320'],
        ['badFallback', 'themes/classic/colors.rgba8888', Buffer.alloc(56), '46fad259030c11696999c1acbd840b70caa9ee0fbbe5bc9b6c9287afebcaadd4'],
        ['validAgain', null, null, 'f74407a4d7f1641225a1ca88045b869b560d57328af401ba97a8c3b0de0bf7a9']
    ];
    for (const [name, file, data, expected] of tests) {
        const prior = log().length;
        const previous = statSync(stamp).mtimeMs;
        const before = file && readFileSync(root + file);
        if (file && data === null) unlinkSync(root + file);
        else if (file) writeFileSync(root + file, data);
        for (const key of ['right', 'down', 'cross']) await press(key);
        // A rebuild reads every package file before the PNG converter.
        // Wait for that pass, then let the spinner settle before capture.
        for (let i = 0; i < 200 && statSync(stamp).mtimeMs === previous; ++i) await delay(50);
        assert.notEqual(statSync(stamp).mtimeMs, previous, name);
        await delay(1400);
        await capture(name, expected);
        const attempts = log().slice(prior);
        if (name === 'badModule')
            assert.doesNotMatch(attempts, /sceKernelLoadModule\(.*theme\.prx/);
        if (name === 'validAgain')
            assert.match(attempts, /sceKernelStartModule\(.*YAPMPTheme/);
        assert.deepEqual(readFileSync(cache), original);
        if (file) writeFileSync(root + file, before);
    }
    console.log('PASS installation checks and recovery without restarting');
}
```

</details>

### [`include_byte`](../src/lib/package.c#L100)

Follow a first byte of 0x01. It starts at the high end as 0x01000000. The first group is zero and the second is one. The running result becomes 0x04c11db7 before the next byte arrives.

<details>
<summary>Read the full function</summary>

```c
static unsigned include_byte(unsigned sum, unsigned char byte) {
    static const unsigned group[16] = {
        0, 0x04c11db7, 0x09823b6e, 0x0d4326d9,
        0x130476dc, 0x17c56b6b, 0x1a864db2, 0x1e475005,
        0x2608edb8, 0x22c9f00f, 0x2f8ad6d6, 0x2b4bcb61,
        0x350c9b64, 0x31cd86d3, 0x3c8ea00a, 0x384fbdbd
    };
    /* Place the byte at the high end. Shifting right by 28 selects
     * just the four leading bits, always a valid index from 0 to 15. */
    sum ^= (unsigned)byte << 24;
    sum = (sum << 4) ^ group[sum >> 28];
    /* The lower half of the incoming byte has now reached the top. */
    return (sum << 4) ^ group[sum >> 28];
}
```

</details>

### [`matches_file`](../src/lib/package.c#L128)

Try a 4,097-byte module. The reader folds in a full 4 KiB block, one more byte and then the two length bytes. A single extra byte makes the EOF test fail even if every expected byte matched.

<details>
<summary>Read the full function</summary>

```c
static int matches_file(unsigned row, const char *path, const atomic_uint *cancelled) {
    FILE *file = fopen(path, "rb");
    /* There is no handle to return if the file cannot be opened. */
    if (!file) return 0;
    /* Private stack space, released even when a load fails.
     * file [0..4095] [4096..8191] ... -> block[0..4095] -> sum */
    unsigned char block[4096];
    unsigned sum = 0, left = files[row].bytes;
    /* Consume exactly the promised bytes, stopping on the first short fill. */
    while (left) {
        /* An urgent request restarts this row later with a fresh handle. */
        if (cancelled && atomic_load(cancelled)) {
            fclose(file);
            return -1; /* Keep the cursor on the interrupted file. */
        }
        size_t count = left < sizeof(block) ? left : sizeof(block);
        /* Never checksum leftover bytes from an earlier fill. */
        if (fread(block, 1, count, file) != count) break;
        /* Visit the occupied prefix in order. The last fill can be short. */
        for (size_t i = 0; i < count; ++i) sum = include_byte(sum, block[i]);
        left -= count;
    }
    /* EOF must be real. A read error or appended data fails this check. */
    int exact = !left && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    /* cksum appends the byte count, lowest byte first. For 4097 that
     * adds 1 and then 16. Stop when no higher bytes remain. */
    for (unsigned n = files[row].bytes; n; n >>= 8) sum = include_byte(sum, n);
    /* The PC flips every bit once at the end, even for an empty file. */
    return exact && ~sum == files[row].sum;
}
```

</details>

### [`package_step`](../src/lib/package.c#L208)

Suppose a song interrupts verification of FFmpeg. The worker closes the file and leaves the row number alone. The next quiet turn retries that row from the beginning. Once all rows finish, a healthy unchanged installation needs no new write.

<details>
<summary>Read the full function</summary>

```c
int package_step(unsigned *cursor, int force, const atomic_uint *cancelled, const char **problem) {
    *problem = NULL;
    /* Explicit rebuilds always refresh the file, even if every date matches. */
    if (!*cursor && force) {
        dirty = 1;
        /* Reset one shared date at a time through the last installed file. */
        for (unsigned i = 0; i < FILE_COUNT; ++i) atomic_store(&verified[i], 0);
    }
    /* Advance over matching dates together. Yield after one full read
     * or failure, or finish when the last row has been visited. */
    while (*cursor < FILE_COUNT) {
        unsigned row = *cursor; /* Stay on this file until a check completes. */
        int ok = verify_file(row, files[row].path, force, cancelled);
        /* An urgent playback request takes priority. Retry this file later. */
        if (ok < 0) return 0;
        unsigned date = ok ? atomic_load(&verified[row]) : 0;
        /* Only the worker edits the disk copy. This includes checks a
         * decoder finished before the worker reached its row. */
        if (saved[row].date != date || saved[row].sum != files[row].sum) {
            dirty = 1;
            saved[row].date = date;
            saved[row].sum = files[row].sum;
        }
        /* Name just this failure. The next turn inspects the next file. */
        if (!ok) *problem = files[row].path;
        ++*cursor;
        /* Only a cheap date match leaves time for another row this turn. */
        if (ok != 2) break;
    }
    /* The last turn alone may replace the saved hints. A short write is
     * harmless because the next launch requires a full table. */
    if (*cursor < FILE_COUNT) return 0;
    /* A read-only card costs another pass at startup, never a failed song. */
    if (dirty) {
        FILE *output = fopen(key, "wb");
        /* Failure to store an optimization does not invalidate the sources. */
        if (output) {
            fwrite(saved, 1, sizeof(saved), output);
            fclose(output);
            dirty = 0; /* A later forced pass starts its own save. */
        }
    }
    return 1; /* The next scheduled job can start converting theme images. */
}
```

</details>

### [`package_load`](../src/lib/package.c#L265)

Follow codecs/theme.prx from the PNG converter after a forced check.
If the last byte changed, the worker erased the saved date. This load
must read the bytes again. The checksum fails and the converter keeps
the current button sheet. Before a forced check a same-size edit with
the old timestamp can still look unchanged.

<details>
<summary>Read the full function</summary>

```c
SceUID package_load(const char *path, PspLoad load) {
    /* Sony supplies the ASF reader in firmware. Its contents can vary
     * across consoles. Only this exact request bypasses the local list. */
    if (!strcmp(path, "flash0:/kd/libasfparser.prx")) return load(path, 0, NULL);
    size_t length = strlen(path);
    /* Look for a whole relative path at the end of the device path.
     * host0:/test/codecs/aac.prx -> codecs/aac.prx */
    for (unsigned row = 0; row < FILE_COUNT; ++row) {
        const char *name = files[row].path;
        size_t size = strlen(name);
        /* Exclude notices, textures and names too long to fit this path. */
        if (strncmp(name, "codecs/", 7) || length < size) continue;
        const char *tail = path + length - size;
        /* A separator prevents othercodecs/aac.prx from matching. */
        if ((tail == path || tail[-1] == '/') && !strcmp(tail, name)) {
            /* A relative path refers to the installation. A different
             * absolute prefix cannot borrow this directory's cached date.
             * Keep the original full check for such a path. */
            if (tail != path && (!base[0] || (size_t)(tail - path) != strlen(base) ||
                                 strncmp(path, base, strlen(base)))) {
                /* A different copy must match the same build byte for byte. */
                if (!matches_file(row, path, NULL)) return -1;
            } else if (verify_file(row, path, 0, NULL) <= 0) {
                /* Neither a fresh match nor a reusable date. */
                return -1;
            }
            return load(path, 0, NULL); /* Start and unload stay with the owner. */
        }
    }
    return -1; /* Unknown modules need a new entry in the build list. */
}
```

</details>

### [`package_required`](../src/lib/package.c#L308)

Imagine a listener who keeps only MP3s. Removing FLAC still stops startup. The package list records the required size, so even a partial copy with the right name fails before music discovery.

<details>
<summary>Read the full function</summary>

```c
const char *package_required(void) {
    /* Use the same list as the checksum pass. A new PRX in the build
     * automatically becomes a required file on both launch paths. */
    for (unsigned row = 0; row < FILE_COUNT; ++row) {
        const char *path = files[row].path; /* Permanent name in the player. */
        /* License notices still get their ordinary background check. */
        if (!strncmp(path, "licenses/", 9)) continue;
        struct stat info;
        /* A directory named flac.prx cannot substitute for the module.
         * Short circuiting keeps us from reading info if stat failed. */
        if (stat(path, &info) || !S_ISREG(info.st_mode) || info.st_size != files[row].bytes)
            return path; /* Main can print this name without opening the file. */
    }
    return NULL; /* All modules and packed sheets are present at the expected sizes. */
}
```

</details>

### [`source_path`](../src/lib/graphics/theme_cache.c#L266)

The compiled word CROSS becomes themes/classic/icons/cross.png. The startup check and the converter use the same spelling on a Memory Stick and on a case-sensitive USB host.

<details>
<summary>Read the full function</summary>

```c
static int source_path(size_t i, char path[96]) {
    const char *folder = layout[i].sheet <= THEME_FORMATS ? "icons" : "backgrounds";
    int n = snprintf(path, 96, "themes/%s/%s/%s.png", design, folder, layout[i].name);
    /* Never read a different file whose name happens to be the prefix. */
    if (n < 0 || n >= 96) return 0;
    /* Lowercase only the last part, for example CROSS.png. Keep
     * the folder's spelling on systems where Cake and cake differ.
     * The format above always adds a slash before the filename. */
    for (char *p = strrchr(path, '/') + 1; *p; ++p) *p = tolower((unsigned char)*p);
    return 1; /* The caller now has the complete lowercase path. */
}
```

</details>

### [`theme_sources_present`](../src/lib/graphics/theme_cache.c#L288)

Remove folder_selected.png from a disposable copy and follow the second lookup. The ordinary folder.png can supply both states. Removing folder.png itself stops the launch even when an old texture is in cache.

<details>
<summary>Read the full function</summary>

```c
int theme_sources_present(char path[96]) {
    /* Each layout entry describes one source. A selected variant may
     * borrow its base only when the base exists. */
    for (size_t i = 0; i < sizeof(layout) / sizeof(*layout); ++i) {
        struct stat info;
        /* A bad compiled name cannot identify a usable source. */
        if (!source_path(i, path)) return 0;
        char *selected = strstr(path, "_selected.png");
        /* Follow the same fallback as the converter, including menu strips. */
        if (stat(path, &info)) {
            /* An ordinary picture has no substitute. Keep its exact name. */
            if (!selected) return 0;
            strcpy(selected, ".png");
            /* The fallback is itself required when no variant exists. */
            if (stat(path, &info)) return 0;
        }
        /* Neither an empty transfer nor a directory can contain PNG pixels. */
        if (!S_ISREG(info.st_mode) || !info.st_size) return 0;
    }
    return 1; /* Each rectangle has a source for future rebuilds. */
}
```

</details>

### [`installation_problem`](../src/main.c#L421)

Even with Spanish selected, an absent English file is the first problem to repair. A missing Classic directory reports theme.ini. The picture buffer belongs to main, so the final PNG path survives until the user exits.

<details>
<summary>Read the full function</summary>

```c
static const char *installation_problem(char picture[96]) {
	/* Built-in text can explain a missing external dictionary. */
	if (!language_check(0)) return "language/dictionary/en.ini";
	const char *definition = settings_check(DEFAULT_ACTIVE_THEME);
	/* With the whole theme absent, name its definition first. */
	if (definition) return definition;
	const char *missing = package_required();
	/* A cached sheet must never hide a missing shipped copy or PRX. */
	if (missing) return missing;
	/* The original PNGs let the listener rebuild this theme later. */
	return theme_sources_present(picture) ? NULL : picture;
}
```

</details>

### [`require_repair`](../src/main.c#L444)

Press a shoulder button while this panel is visible. The controls reader sees the action, but only Exit breaks the loop. There is no normal player underneath it. Closing the panel skips the usual queue save.

<details>
<summary>Read the full function</summary>

```c
static void require_repair(const char *path) {
	int redraw = 1; /* The first frame must appear before any input. */
	/* Ignore tabs, Play and START. Only Confirm or Sony's
	 * system exit ends this loop. No music worker exists yet. */
	while (!psp_exit_requested()) {
		/* Sleep may interrupt even this screen. Wait for storage to return. */
		if (service_sleep(&redraw)) continue;
		/* One GPU submission is enough while the message stays still. */
		if (redraw) {
			/* Classic's menu is 328 pixels across, centered on the LCD.
			 * x [76,404)  y [60,88)   heading
			 *               [88,184)  two filename rows and two instructions
			 *               [184,212) Exit only */
			framebuffer_begin_frame();
			const unsigned ink = theme_colors[COLOR_BROWSE_INK];
			framebuffer_clear(ink);
			/* Reuse the context menu page when it is available. */
			if (framebuffer_background(BACKGROUND_MENU_HEADER, 76, 60)) {
				/* Each strip adds 24 rows. Stop at the top of the footer. */
				for (int y = 88; y < 184; y += 24)
					framebuffer_background(BACKGROUND_MENU_DETAIL, 76, y);
				framebuffer_background(BACKGROUND_MENU_FOOTER, 76, 184);
			} else {
				/* Without Classic, draw the panel and rule from built-in colors. */
				framebuffer_fill_rect(76, 60, 328, 152, theme_colors[COLOR_PLAYER_EMPTY]);
				framebuffer_fill_rect(76, 60, 328, 2, theme_colors[COLOR_BROWSE_ACCENT]);
			}
			framebuffer_text(86, 70, ui.install_title, ink);
			/* 44 letters x 7 pixels fit between the ten-pixel margins.
			 * A long PNG path continues on the second line in full. */
			char line[45];
			size_t split = strlen(path);
			/* Keep now_playing_header.png together below its folder.
			 * Future paths without a suitable slash split at column 44. */
			if (split > 44) {
				const char *slash = strrchr(path, '/');
				split = slash && slash - path < 44 ? (size_t)(slash - path) + 1 : 44;
			}
			memcpy(line, path, split);
			line[split] = 0;
			framebuffer_text(86, 96, line, theme_colors[COLOR_BROWSE_ACCENT]);
			/* Short paths leave the second row clear. */
			if (path[split]) framebuffer_text(86, 120, path + split, theme_colors[COLOR_BROWSE_ACCENT]);
			framebuffer_text(86, 144, ui.install_copy, ink);
			framebuffer_text(86, 168, ui.install_restart, ink);
			framebuffer_button(NAV_CONFIRM, 103, 198);
			framebuffer_text(127, 194, ui.exit, ink);
			framebuffer_swap_buffers(NULL);
			psp_status_guard(0, GUARD_INTERACTIVE);
			redraw = 0;
		}
		InputSample input; /* Navigation bindings match the visible prompt. */
		/* An unavailable sample grants no permission to exit. */
		if (controls_read(&input, 1) && (input.actions & ACTION_CONFIRM)) break;
		sceDisplayWaitVblankStart(); /* Yield instead of polling continuously. */
	}
}
```

</details>

### [`checkRequired`](../tests/ppsspp-navigation.mjs#L2788)

Each damaged copy has a saved session. Compare the screen before and after attempted navigation, require the exit call and compare the saved bytes on the PC. In the repaired copy, make sure the missing optional drawing really borrows the correct pixels.

<details>
<summary>Read the full function</summary>

```js
async function checkRequired() {
    const name = process.argv[3].slice('library-'.length);
    const expected = {
        noEnglish: '411fa0837ea3b321749d8ffb92ec5bf7d99ce1ba76cc6009fcab165b4f48a8a9',
        noClassic: '2b6286919f3fac18f024583ad758992bc14b056ce51f184f3f49d8fc726604b1',
        noHeader: '670365e4a3b3ab0ddcd858aa315cecd0a6f36ee9af8ad9c06dc9df79565f543f',
        noFlac: 'e96deb073dd7a6b4e0148c4907c2f32502af5a560b48c79ab9ba2bb083afdefd',
        noGuard: 'b91bda0f5069d4e8af08bb678f9ab852332883c6e9650ce63cb9c78d97d8b376',
    };
    if (name === 'restored') {
        // Removing only folder_selected.png makes rows 220..239 a copy
        // of 200..219. Wait for conversion, then check the actual margin.
        const cache = process.argv[2] + '/cache/themes/classic/';
        for (let i = 0; i < 200 && !existsSync(cache + 'menu_a.rgb565.key'); ++i) await delay(50);
        sheets[1].copy(sheets[1], 220 * 64, 200 * 64, 220 * 64);
        assert.deepEqual(readFileSync(cache + 'symbols.rgba4444'), sheets[1]);
        await capture(name, emptyPlayer);
        assert.match(log(), /sceKernelCreateThread\(psplayer_files,/);
        assert.equal(readFileSync(process.argv[2] + '/store/settings.ini', 'utf8'),
                     '[theme]\nactive=classic\n');
        return;
    }
    const image = await capture(name, expected[name]);
    for (const button of ['select', 'rtrigger', 'start']) await press(button);
    assert.equal(await capture(name + 'Locked', image), image);
    assert.doesNotMatch(log(), /sceKernelCreateThread\(psplayer_(files|audio),/);
    await request('input.buttons.send', { buttons: { cross: true } });
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    console.log('PASS exit-only repair', name);
}
```

</details>

### [`package_begin`](../src/lib/package.c#L63)

A previous build left a successful date for FLAC. If the expected checksum has changed, main publishes zero for FLAC. The first song will pay for a fresh check even if both releases used the same date.

<details>
<summary>Read the full function</summary>

```c
void package_begin(void) {
    /* A root such as ms0:/ already ends in a slash. An unknown base
     * disables reuse for absolute paths without preventing a full check. */
    if (getcwd(base, sizeof(base) - 1) && base[0]) {
        /* Include the separator so "game/" never matches "game2/". */
        if (base[strlen(base) - 1] != '/') strcat(base, "/");
    } else {
        /* A failed call may have left a partial path. */
        base[0] = 0;
    }
    FILE *input = fopen(key, "rb");
    /* A missing, cut-off or oversized table cannot prove which rows fit.
     * Short-circuiting skips all reads when the file did not open. */
    dirty = !input || fread(saved, 1, sizeof(saved), input) != sizeof(saved) ||
            fgetc(input) != EOF || ferror(input);
    /* Release even an unreadable table before the worker can replace it. */
    if (input) fclose(input);
    /* Start cold on a first launch or interrupted save. */
    if (dirty) memset(saved, 0, sizeof(saved));
    /* Visit each installed name once. A different build loses only the
     * affected rows, so an unchanged decoder can still start quickly. */
    for (unsigned row = 0; row < FILE_COUNT; ++row)
        atomic_store(&verified[row], saved[row].sum == files[row].sum ? saved[row].date : 0);
}
```

</details>

### [`verify_file`](../src/lib/package.c#L174)

On a second FLAC request, a matching nonzero date and exact length return two. The loader may continue. The worker can also keep scanning. A new date means reading all bytes, returning one on success. A zero result stops the load.

<details>
<summary>Read the full function</summary>

```c
static int verify_file(unsigned row, const char *path, int force, const atomic_uint *cancelled) {
    struct stat info; /* Only use the size and date after a successful lookup. */
    /* A partial copy or directory cannot reuse a previous good result. */
    if (stat(path, &info) || !S_ISREG(info.st_mode) || info.st_size != files[row].bytes) {
        atomic_store(&verified[row], 0);
        return 0; /* The caller must keep this file out of the loader. */
    }
    unsigned date = (unsigned)info.st_mtime; /* Seconds on the card, zero if unknown. */
    /* Even a saved date of zero must never make an undated file a hit. */
    if (!force && date && date == atomic_load(&verified[row])) return 2;
    /* Invalidate before reading. A failed or interrupted check cannot
     * leave an earlier date available to another caller. */
    atomic_store(&verified[row], 0);
    int result = matches_file(row, path, cancelled);
    /* Publish only complete matches. With no date this still leaves zero,
     * so the next request will check the bytes again. */
    if (result == 1) atomic_store(&verified[row], date);
    return result; /* Preserve cancellation as a retry, separate from damage. */
}
```

</details>

### [`__wrap_fopen`](../tests/psplink/package_probe.c#L46)

A lookup of the modification date skips this wrapper. Opening the file to read bytes reaches it. The counter measures checks of FFmpeg alone.

<details>
<summary>Read the full function</summary>

```c
FILE *__wrap_fopen(const char *path, const char *mode) {
    /* Ignore the report itself, the saved dates and every other module. */
    if (strstr(path, "codecs/ffmpeg.prx")) ++opens;
    return __real_fopen(path, mode); /* Preserve real I/O and errors. */
}
```

</details>

### [`accept_module`](../tests/psplink/package_probe.c#L62)

This stands in for the PSP module loader. Returning one tells the probe that verification passed without executing the file, even in the damaged-copy test.

<details>
<summary>Read the full function</summary>

```c
static SceUID accept_module(const char *path, int flags, SceKernelLMOption *options) {
    (void)path;
    (void)flags;
    (void)options;
    return 1; /* No real module needs unloading. */
}
```

</details>

### [`main`](../tests/psplink/package_probe.c#L77)

On a fresh copy expect one FFmpeg open on first use, zero on retry, zero during the ordinary scan, one during force and zero afterward. With the saved key even the first use needs zero opens.

<details>
<summary>Read the full function</summary>

```c
int main(void) {
    char path[1088]; /* The player's 1024-byte base plus slash and filename. */
    /* Without a real device path we could only test the relative scan. */
    if (!getcwd(path, 1024) || !path[0]) return 1;
    /* Use exactly one slash even at a device root. */
    if (path[strlen(path) - 1] != '/') strcat(path, "/");
    strcat(path, "codecs/ffmpeg.prx");
    FILE *report = fopen("package-test.txt", "w");
    /* Never treat a missing report as a successful run. */
    if (!report) return 1;
    package_begin();
    static const char *const phase[] = {"first", "again", "scan", "force", "after"};
    /* Each turn measures one operation. Stop after the post-rebuild load. */
    for (unsigned i = 0; i < sizeof(phase) / sizeof(*phase); ++i) {
        opens = 0;
        int ok = 1; /* A single failed row makes the whole scan fail. */
        unsigned start = sceKernelGetSystemTimeLow();
        /* Scan the installation on turns two and three, counting from zero. */
        if (i == 2 || i == 3) {
            unsigned row = 0;
            int done;
            /* Each call advances through cached rows or one full check.
             * Keep even a failure from an early turn until the last row. */
            do {
                const char *problem; /* Borrowed result for this turn only. */
                done = package_step(&row, i == 3, NULL, &problem);
                /* A damaged file must be visible in the final report. */
                if (problem) ok = 0;
                /* Stop when the worker has examined the last file. */
            } while (!done);
        } else {
            /* Positive means the checker called our stand-in loader. */
            ok = package_load(path, accept_module) > 0;
        }
        /* Unsigned subtraction tolerates a clock wrap during a short test. */
        unsigned elapsed = sceKernelGetSystemTimeLow() - start;
        fprintf(report, "%s %u %d %u\n", phase[i], opens, ok, elapsed);
    }
    fclose(report);
    sceKernelExitGame();
    return 0; /* Some test runners return after recording the exit. */
}
```

</details>
