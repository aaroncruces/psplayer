/**
 * @file theme_cache.c
 * @brief Rebuild the sheet containing an edited PNG while music continues.
 *
 * At launch Classic is always checked first. A listener who chose
 * schwarzwalder gets the same rectangles from that folder. Settings
 * can replace the design. Only one occupies graphics memory.
 * The renderer asks for the last good native files in that design. The file
 * worker later checks each sheet's inputs. For example, changing Circle
 * rebuilds buttons, leaving the other two icon sheets and four backgrounds
 * alone. Force rebuild skips that comparison once for every sheet.
 *
 * Each raw file has a small .key companion. One number identifies the
 * sources. Another checks the pixels. A damaged or unfinished pair gives
 * the renderer its shipped fallback and the worker a chance to repair it.
 * A verified cache can still hide a broken fallback file. Check the
 * size of each original and pass a failing filename back for Settings.
 * Confirming a different design asks the worker to prepare all eight
 * replacements first. Main continues drawing the old set. Only a complete
 * set travels back to main, so a failed switch never mixes palettes.
 * Main also checks for missing originals before the first song. Both
 * checks use the same filenames. Only main uploads a finished page,
 * after the worker signals DONE.
 */
#include "lib/package.h"
#include "state/settings.h"
#include "theme_cache.h"
#include "framebuffer.h"
#include "files/collections.h"
#include "lib/psp_status.h"
#include "lib/store.h"
#include <pspkernel.h>
#include <ctype.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

/* Before startup checks finish, only Classic can supply pixels.
 * After startup the file worker alone changes this pointer. Every name
 * belongs to settings for the entire run and contains no slashes.
 * The number of themes on the card never changes this table's size. */
static const char *design = DEFAULT_ACTIVE_THEME;
#define CLASSIC "themes/" DEFAULT_ACTIVE_THEME "/" /* The renderer asks by layout name. */
static char unavailable[96]; /* First optional file to report in Settings. */

/* A rectangle needs no pixel storage. Expand the renderer's layout
 * into names and bounds. The last ICON argument is only a text fallback.
 * Joining tab and page maps PLAYER,1 to the separate header file. */
static const struct {
    const char *name;
    ThemeSheet sheet;
    unsigned short x, y, w, h;
} layout[] = {
#define ICON(name, page, x, y, w, h, label) {#name, page, x, y, w, h},
#include "themes/classic/icons.def"
#undef ICON
#define BROWSE0 THEME_BROWSE
#define PLAYER0 THEME_PLAYER
#define PLAYER1 THEME_HEADER
#define MENU0 THEME_MENU
#define TAB(name, prefix, a, b)
#define BACKGROUND(name, tab, page, x, y, w, h) {#name, tab##page, x, y, w, h},
#include "themes/classic/backgrounds.def"
#undef BACKGROUND
#undef TAB
};

/* Keep output widths separate from VRAM strides. A button row occupies
 * 32 colors on disk even though its VRAM neighbors are 512 colors apart.
 * The palette is stored as two 16-bit slots per 32-bit color. */
#define PAGE(file, width, height) {CLASSIC file, file, width, height}
static const struct {
    const char *layout_path; /* Fixed name used to identify the sheet. */
    const char *file; /* Append just this filename to the selected directory. */
    int stride, rows;
} pages[THEME_COUNT] = {
    PAGE("buttons.rgba4444", 32, 256), PAGE("symbols.rgba4444", 32, 256),
    PAGE("formats.rgba4444", 64, 128), PAGE("browse_a.rgb565", 512, 152),
    PAGE("now_playing_a.rgb565", 512, 256), PAGE("now_playing_b.rgb565", 512, 61),
    PAGE("menu_a.rgb565", 512, 128), PAGE("colors.rgba8888", COLOR_COUNT * 2, 1)
};
#undef PAGE

/* Two words on disk. A zero input in RAM means startup found no good
 * copy. Main fills these before the worker starts, then only the worker
 * can update them after a successful write. */
typedef struct theme_key { unsigned int source, output; } ThemeKey;
static unsigned int loaded[THEME_COUNT];

/**
 * @brief Extend a small checksum over a sequence of bytes.
 *
 * Feed the previous result back for each image. If even one color
 * changes, the whole sheet needs checking. FNV-1a uses unsigned wrap
 * so the answer always fits in a single PSP word.
 * @param hash Previous value, initially the FNV offset basis.
 * @param data Borrowed bytes from a path, a layout field or a file.
 * @param size Number of bytes that are safe to read.
 * @return Updated 32-bit checksum.
 */
static unsigned int checksum(unsigned int hash, const void *data, size_t size) {
    const unsigned char *bytes = data;
    /* Every iteration mixes one byte and advances to the next one. */
    for (size_t i = 0; i < size; ++i) hash = (hash ^ bytes[i]) * 16777619u;
    return hash; /* Zero-length input leaves the previous result unchanged. */
}

/**
 * @brief Read a sheet or its small key only if the entire file fits.
 *
 * A 16 KiB button sheet missing its last byte could leave the bottom
 * key half drawn. Reject extra bytes too so a larger future layout
 * cannot silently shift the starts of the rows.
 * @param path Application-relative cache name.
 * @param data Destination owned by the startup caller.
 * @param bytes Exact expected length.
 * @return One if the read reached the end at the correct offset.
 */
static int read_exact(const char *path, void *data, size_t bytes) {
    FILE *file = fopen(path, "rb");
    /* First launch has no cache. The caller will use the original file. */
    if (!file) return 0;
    int ok = fread(data, 1, bytes, file) == bytes && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    return ok; /* A partial read never authorizes an upload. */
}

/**
 * @brief Retrieve a complete sheet before the first frame.
 *
 * Remember the source number only after checking the actual output.
 * If the power went out between replacing a file and saving its key,
 * the worker will see a miss even if the original PNG is unchanged.
 * The renderer uses Classic's page name as the layout identifier.
 * On first launch use the chosen folder’s packed sheet immediately, before
 * the worker has a chance to convert a single PNG.
 * @param path Original Classic page name from the graphics code.
 * @param[out] data Aligned memory the renderer has just allocated.
 * @param bytes Required length from the renderer's own dimensions.
 * @return One for cached or alternate pixels, zero to load the original Classic file.
 */
int theme_cache_load(const char *path, void *data, size_t bytes) {
    /* Match one of eight known names before constructing either path. */
    for (int i = 0; i < THEME_COUNT; ++i) {
        /* Other sheets have independent keys and may have the same size. */
        if (strcmp(path, pages[i].layout_path)) continue;
        /* Seven prefix bytes, up to 31 for the name, a slash and a
         * fixed filename such as now_playing_a.rgb565 fit in 72 bytes. */
        char installed[72], file[96], key[104];
        snprintf(installed, sizeof(installed), "themes/%s/%s", design, pages[i].file);
        snprintf(file, sizeof(file), "cache/%s", installed);
        snprintf(key, sizeof(key), "%s.key", file);
        ThemeKey saved;
        /* A bad key skips the large read. A short read skips the checksum. */
        if (!read_exact(key, &saved, sizeof(saved)) || !read_exact(file, data, bytes) ||
            checksum(2166136261u, data, bytes) != saved.output) {
            /* Classic already has a disk fallback in read_atlas. Only
             * the alternate design needs a different file here. */
            return strcmp(design, DEFAULT_ACTIVE_THEME) && read_exact(installed, data, bytes);
        }
        loaded[i] = saved.source;
        return 1; /* The worker can now skip decoding on a source match. */
    }
    return 0; /* Unknown artwork belongs to its original loader. */
}

/**
 * @brief Replace a single cache file only after closing a complete temporary copy.
 *
 * FAT can require a vacant target name. Move the previous file aside
 * after writing its replacement and try to restore it on failure. The
 * checksum detects a missing partner after an interrupted installation.
 * @param path Fixed cache destination for the page or key.
 * @param data Borrowed contents for this write.
 * @param bytes Exact payload length in bytes.
 * @return One after installation, zero if the old theme should stay visible.
 */
static int install_file(const char *path, const void *data, size_t bytes) {
    /* Keep the temporary file and its backup beside the final sheet.
     * Only the one file worker writes them. A switch to a different
     * theme on restart cannot overwrite this folder's last good copy. */
    char pending[64], backup[64]; /* 31 folder bytes plus the fixed prefix and suffix. */
    snprintf(pending, sizeof(pending), "cache/themes/%s/sheet.tmp", design);
    snprintf(backup, sizeof(backup), "cache/themes/%s/sheet.bak", design);
    FILE *out = fopen(pending, "wb");
    /* A read-only card must never lose a previous complete file. */
    if (!out) return 0;
    int full = fwrite(data, 1, bytes, out) == bytes;
    /* Closing flushes buffered data. Check it even after a short write. */
    if (fclose(out) || !full) {
        sceIoRemove(pending);
        return 0;
    }
    sceIoRemove(backup);
    int saved = cache_rename(path, backup);
    /* An interrupted rename can leave the old copy under the backup name. */
    if (!cache_rename(pending, path)) {
        /* A first installation has no previous page to restore. */
        if (saved) cache_rename(backup, path);
        sceIoRemove(pending);
        return 0;
    }
    /* This backup is obsolete only once the destination exists again. */
    if (saved) sceIoRemove(backup);
    return 1;
}

/**
 * @brief Read the author's text and overlay colors in the GPU's byte order.
 *
 * The six digits 1673D8 become bytes 16,73,D8,FF in memory. Only the
 * palette depends on these values. A changed label color should never
 * cause 67 icons to be decoded. Missing keys inherit the layout defaults.
 * @param ini Open theme configuration, borrowed for these lookups.
 * @param[out] colors One word per role in the same order as the renderer.
 * @return Zero for an invalid color, one after checking every entry.
 */
static int read_colors(FILE *ini, unsigned int *colors) {
    static const struct { const char *name; unsigned int value, digits; } defaults[] = {
#define COLOR(name, value, digits) {#name, value, digits},
#include "themes/classic/colors.def"
#undef COLOR
    };
    _Static_assert(sizeof(defaults) / sizeof(*defaults) == COLOR_COUNT, "Match the renderer palette");
    /* Each field starts from its fallback and can be overridden independently. */
    for (int i = 0; i < COLOR_COUNT; ++i) {
        char name[48], text[128]; /* Include the final zero in both strings. */
        strcpy(name, defaults[i].name);
        /* The shared map uses uppercase identifiers. INI keys use lowercase. */
        for (char *p = name; *p; ++p) *p = tolower((unsigned char)*p);
        colors[i] = defaults[i].value;
        rewind(ini);
        /* No key leaves this one default in place. */
        if (!storeReadString(ini, "colors", name, text, sizeof(text))) continue;
        /* Reject signs, spaces and partial pairs before converting hex. */
        unsigned int digits = defaults[i].digits;
        /* A missing alpha byte would make a shadow read as an opaque fill. */
        if (strlen(text) != digits || strspn(text, "0123456789abcdefABCDEF") != digits) return 0;
        unsigned int rgb = strtoul(text, NULL, 16);
        unsigned int alpha = 255; /* Labels remain fully opaque. */
        /* For 020B1670, save 70 as the opacity and leave 020B16 as RGB.
         * On this little-endian CPU the GPU reads the red byte first. */
        if (digits == 8) {
            alpha = rgb & 255;
            rgb >>= 8;
        }
        colors[i] = (alpha << 24) | (rgb >> 16) | (rgb & 0xff00) | ((rgb & 255) << 16);
    }
    return !ferror(ini); /* A read error should never install a partial palette. */
}

/**
 * @brief Turn one compiled rectangle name into the corresponding card path.
 *
 * Both startup and the converter must look for the same file. For
 * example, CIRCLE belongs to the button sheet, so the result ends
 * in icons/circle.png even on a case-sensitive USB host.
 *
 * @param i Valid index into the fixed layout.
 * @param path Caller-owned buffer of 96 bytes, including the final zero.
 * @return One for a complete path or zero if a future name will not fit.
 */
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

/**
 * @brief Look for the designer's originals independently of the cache.
 *
 * A missing folder_selected.png can reuse folder.png. A missing folder.png
 * leaves no normal drawing. Ask only for file information at startup and
 * leave decoding and dimension checks to the worker.
 *
 * @param path Caller-owned 96-byte buffer, meaningful on failure only.
 * @return One for a complete set, zero at the first missing source.
 */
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

/**
 * @brief Use a custom folder only if it can draw an entire first frame.
 *
 * Before any upload, check the proposed folder as one set. Even a
 * valid cached page cannot excuse a missing source file. Startup and
 * live switching share this check. Preserve the previous folder when
 * anything fails so the next cache rebuild still uses the right art.
 * @param requested Stable, validated folder owned by settings.
 * @param[out] failed Space for a 96-byte error path or an empty string.
 * @return One if subsequent reads can use the requested folder.
 */
static int select_design(const char *requested, char failed[96]) {
    const char *previous = design; /* Reuse this pointer on any failure. */
    const char *bad = settings_check(requested);
    /* Invalid colors could hide text even with all pictures present. */
    if (bad) {
        strcpy(failed, bad);
        return 0; /* No change to the directory used for reads. */
    }
    design = requested;
    /* Missing selected artwork can still use its ordinary counterpart. */
    if (!theme_sources_present(failed)) {
        design = previous;
        return 0; /* The check already recorded the file to repair. */
    }
    failed[0] = 0; /* A successful scan leaves the last path in the buffer. */
    /* Each row describes one native file. Check all eight, including
     * the 14 × 4 = 56 byte palette used before conversion. */
    for (int i = 0; i < THEME_COUNT; ++i) {
        char path[72]; /* Same bounded folder and filenames as theme_cache_load. */
        snprintf(path, sizeof(path), "themes/%s/%s", design, pages[i].file);
        struct stat info;
        /* An interrupted install may have left just part of a sheet.
         * Check the length without reading the whole file twice. */
        if (stat(path, &info) || !S_ISREG(info.st_mode) ||
            info.st_size != pages[i].stride * pages[i].rows * 2) {
            strcpy(failed, path);
            design = previous;
            return 0; /* Retain both the old text and the old menu. */
        }
    }
    return 1; /* The caller can now read the eight files. */
}

/**
 * @brief Start with Classic unless a complete alternate theme is available.
 *
 * The repair screen already checked Classic. Remember the requested path
 * on failure so Settings can point to the damaged file. List the folders
 * only after this decision, so Current always marks the design on screen.
 */
void theme_cache_select(void) {
    const char *requested = getActiveThemeName();
    /* A normal Classic launch has no more files to check here. */
    if (strcmp(requested, DEFAULT_ACTIVE_THEME)) select_design(requested, unavailable);
    settings_list_themes(design);
}

/**
 * @brief Prepare every new color and picture without touching the live display.
 *
 * A switch needs about 645 KiB of temporary image storage in main RAM.
 * If even the last allocation fails, release the whole candidate. Main
 * still owns the original GPU pages. Keep the old cache numbers as well
 * so a later rebuild cannot mistake one design for another.
 * @param name Borrowed folder name that remains valid through shutdown.
 * @param[out] set Worker reply slots, transferred to main only on success.
 * @return One for eight aligned replacements, zero to keep the old theme.
 */
int theme_cache_stage(const char *name, unsigned char *set[THEME_COUNT]) {
    char failed[96]; /* A failed live choice leaves startup warnings alone. */
    const char *previous = design;
    /* Missing sources or short installed files refuse the entire switch. */
    if (!select_design(name, failed)) return 0;
    unsigned int saved[THEME_COUNT]; /* One source fingerprint per old page. */
    memcpy(saved, loaded, sizeof(saved));
    memset(loaded, 0, sizeof(loaded)); /* A cold page will need a later source check. */
    /* Read each page once into its own aligned allocation. The file
     * worker is the sole owner until the last writeback completes. */
    for (int i = 0; i < THEME_COUNT; ++i) {
        size_t bytes = pages[i].stride * pages[i].rows * 2;
        set[i] = memalign(64, bytes);
        /* Classic normally falls back through the startup renderer.
         * This time the worker must load its shipped file itself. */
        int ok = set[i] && theme_cache_load(pages[i].layout_path, set[i], bytes);
        /* No other design may borrow Classic pixels during a switch. */
        if (!ok && set[i] && !strcmp(name, DEFAULT_ACTIVE_THEME))
            ok = read_exact(pages[i].layout_path, set[i], bytes);
        /* Any allocation failure or interrupted read rolls back all
         * page identities before the next file job can begin. */
        if (!ok) {
            /* Include the current partial buffer. free(NULL) is safe. */
            for (int j = 0; j <= i; ++j) free(set[j]);
            design = previous;
            memcpy(loaded, saved, sizeof(saved));
            return 0; /* Main must ignore every slot on failure. */
        }
        sceKernelDcacheWritebackRange(set[i], bytes);
    }
    unavailable[0] = 0; /* A new complete folder supersedes an earlier fallback. */
    return 1; /* Main now has everything it needs for the next frame. */
}

/**
 * @brief Collect one page's rectangles and fingerprint the actual PNG bytes.
 *
 * Two files copied within the same FAT timestamp can have the same
 * length. Reading Classic's small compressed files catches that change
 * without inflating them. Missing selected artwork borrows the original.
 * @param sheet Page to check, excluding the palette.
 * @param pieces Space for up to one descriptor per compiled rectangle.
 * @param hash In/out checksum including packing rules and the chosen edge style.
 * @param[out] failed Name of the first unreadable source in pieces.
 * @return Number of usable pictures, or zero if any required picture is missing.
 */
static int describe_sheet(ThemeSheet sheet, ThemePiece *pieces, unsigned int *hash, const char **failed) {
    int count = 0;
    /* Every pass checks one rectangle. Ignore those on other pages. */
    for (size_t i = 0; i < sizeof(layout) / sizeof(*layout); ++i) {
        /* The CPU can skip even constructing names for unrelated graphics. */
        if (layout[i].sheet != sheet) continue;
        ThemePiece *piece = &pieces[count++];
        piece->x = layout[i].x;
        piece->y = layout[i].y;
        piece->width = layout[i].w;
        piece->height = layout[i].h;
        /* Check the end, not just the start, before lending a rectangle. */
        if (piece->x + piece->width > pages[sheet].stride ||
            piece->y + piece->height > pages[sheet].rows) return 0;
        /* Resolve the exact same name checked before opening the library. */
        if (!source_path(i, piece->path)) return 0;
        FILE *file = fopen(piece->path, "rb");
        char *suffix = strstr(piece->path, "_selected.png");
        /* An optional state can reuse its normal drawing. Never recolor it. */
        if (!file && suffix) {
            strcpy(suffix, ".png");
            file = fopen(piece->path, "rb");
        }
        /* An incomplete sheet must never replace a complete one. */
        if (!file) {
            *failed = piece->path;
            return 0; /* Settings can name this specific missing PNG. */
        }
        *hash = checksum(*hash, piece, sizeof(*piece));
        unsigned char block[2048]; /* At most 2 KiB of compressed input on the stack. */
        size_t bytes;
        /* Each read consumes part of this file. Stop at EOF or an error. */
        while ((bytes = fread(block, 1, sizeof(block), file))) *hash = checksum(*hash, block, bytes);
        int ok = !ferror(file);
        fclose(file);
        /* Retain the last working picture if a card read failed. */
        if (!ok) {
            *failed = piece->path;
            return 0; /* A read error is different from an empty valid drawing. */
        }
    }
    return count; /* Only initialized rectangles will reach the PNG reader. */
}

/**
 * @brief Borrow the small PNG reader for one changed page.
 *
 * The reader has a private C library and needs device-qualified paths.
 * Run its function on this file thread. Stop it before the album worker
 * can ask for the larger JPEG heap. An unsuccessful stop keeps the old
 * module ID so repeated attempts cannot accumulate abandoned readers.
 * @param job Worker-owned sheet and pieces for the duration of this call.
 * @return One for complete pixels and cleanup, zero on any failure.
 */
static int convert_sheet(ThemeJob *job) {
    static SceUID module = -1; /* A negative ID means there is no code to unload. */
    static int running;
    char base[1024], path[1088]; /* Device prefix, then room for the module filename. */
    int status = 0, complete = 0;
    /* A previous failed unload needs cleanup before any further loading. */
    if (module < 0) {
        /* Leave one extra byte for a slash and keep the terminating zero. */
        if (!getcwd(base, sizeof(base) - 1) || !base[0]) return 0;
        /* A device root such as ms0:/ already includes its separator. */
        if (base[strlen(base) - 1] != '/') strcat(base, "/");
        job->base = base;
        snprintf(path, sizeof(path), "%scodecs/theme.prx", base);
        ThemeReader reader = NULL; /* Only a successful module start supplies an address. */
        ThemeReader *slot = &reader;
        psp_status_guard(0, GUARD_ART);
        module = package_load(path, sceKernelLoadModule);
        /* A checksum failure leaves the old sheet usable. Always end the guard. */
        if (module >= 0)
            running = sceKernelStartModule(module, sizeof(slot), &slot, &status, NULL) >= 0 && !status;
        psp_status_guard(0, GUARD_ART_READY);
        /* Calling a missing entry would jump to address zero. */
        if (running && reader) complete = reader(job);
    }
    /* Loading can fail before the PSP assigns a module number. */
    if (module < 0) return 0;
    /* Only a started module owns a C library to shut down. */
    if (running) {
        /* Keep the handle if the reader is still in use. */
        if (sceKernelStopModule(module, 0, NULL, &status, NULL) < 0 || status) return 0;
        running = 0;
    }
    /* Never reuse a function address after unloading its code. */
    if (sceKernelUnloadModule(module) < 0) return 0;
    module = -1;
    return complete;
}

/**
 * @brief Check one page and prepare a replacement only on a miss or explicit rebuild.
 *
 * For Circle, the key includes the buttons layout, its PNGs and the
 * edge setting. A changed color table has a different key of its own.
 * Hold only one native sheet, at most 256 KiB, across the handoff.
 * @param sheet Current file in the eight-page walk.
 * @param force One for the complete run started from Settings.
 * @param cancelled Main requests the next turn for controls or playback.
 * @param[out] replacement New aligned bytes owned by main after DONE, or NULL.
 * @param[out] problem Caller-owned 96-byte name for an unusable input.
 * @return One for hit or successful save, zero on error, minus one to retry.
 */
int theme_cache_step(ThemeSheet sheet, int force, const atomic_uint *cancelled,
                     unsigned char **replacement, char problem[96]) {
    problem[0] = 0; /* A successful retry must not repeat an old warning. */
    const char *failed = NULL; /* Names point into pieces only until this function returns. */
    size_t bytes = pages[sheet].stride * pages[sheet].rows * 2;
    /* Build once per sheet, never once per frame. The folder comes
     * from the final choice, including Classic after a failed check. */
    char installed[72], definition[64];
    snprintf(installed, sizeof(installed), "themes/%s/%s", design, pages[sheet].file);
    snprintf(definition, sizeof(definition), "themes/%s/theme.ini", design);
    SceIoStat info = {0};
    /* Even on a cache hit the original sheet should still be available
     * after an interrupted update. A missing fallback need not prevent
     * the worker from rebuilding a usable replacement from the PNGs. */
    if (sceIoGetstat(installed, &info) < 0 || info.st_size != bytes)
        strcpy(problem, installed);
    *replacement = NULL; /* Even a skipped page must not repeat a previous reply. */
    /* A fallback lasts until another selection. Show the file that prevented
     * activation even if the worker finds a healthy Classic cache. */
    if (unavailable[0] && !problem[0]) strcpy(problem, unavailable);
    FILE *ini = fopen(definition, "r");
    /* A definition can disappear after the first verification. */
    if (!ini) {
        strcpy(problem, definition);
        return 0; /* Keep the previous sheet and report the missing file. */
    }
    ThemePiece pieces[sizeof(layout) / sizeof(*layout)] = {0}; /* Includes zeroed filename tails. */
    char edges[64] = "smooth"; /* Only icon sheets depend on this preference. */
    unsigned int colors[COLOR_COUNT]; /* Used only for the tiny palette. */
    int palette = sheet == THEME_COLORS;
    int ok = !palette || read_colors(ini, colors);
    /* The desktop packer treats an absent edge option as smooth. */
    if (sheet <= THEME_FORMATS && !storeReadString(ini, "icons", "edges", edges, sizeof(edges)))
        strcpy(edges, "smooth");
    fclose(ini);
    /* Reject unknown choices instead of silently changing outlines. */
    if (!ok || (strcmp(edges, "sharp") && strcmp(edges, "smooth") && strcmp(edges, "crisp"))) return 0;
    unsigned int hash = checksum(2166136261u, edges, strlen(edges));
    int count = 0;
    /* Colors need neither image paths nor a PNG reader. */
    if (palette) hash = checksum(hash, colors, sizeof(colors));
    else {
        /* Distinguish a missing image from a page that has not changed. */
        count = describe_sheet(sheet, pieces, &hash, &failed);
        /* Keep the current theme on an incomplete source set. */
        if (!count) {
            strcpy(problem, failed ? failed : installed);
            return 0; /* The borrowed path must be copied before pieces expires. */
        }
    }
    /* Reserve zero for a cache miss even in the rare zero-checksum case. */
    if (!hash) hash = 1;
    /* A normal warm launch stops here without writing a single byte. */
    if (!force && loaded[sheet] == hash) return 1;
    unsigned char *out = memalign(64, bytes); /* Align the first row for the graphics chip. */
    /* If memory is scarce, leave the old file available. */
    if (!out) return 0;
    memset(out, 0, bytes); /* Clear all unused rows and columns for deterministic output. */
    ThemeJob job = {NULL, pieces, count, pages[sheet].stride, edges, cancelled, (unsigned short *)out, &failed};
    /* The color file is already in native order. Other sheets need libpng. */
    if (palette) memcpy(out, colors, bytes);
    /* A cancelled conversion has no rows worth saving. */
    else ok = !atomic_load(cancelled) && convert_sheet(&job);
    /* A higher-priority request can interrupt a page but cannot publish half of it. */
    if (!ok || atomic_load(cancelled)) {
        free(out);
        /* An interruption may look like a decode error. Retry quietly. */
        if (atomic_load(cancelled)) return -1;
        /* A bad dimension or wrong image format identifies the PNG. */
        if (failed) strcpy(problem, failed);
        /* Failure before the first image points to the converter itself. */
        else if (!palette) strcpy(problem, "codecs/theme.prx");
        return 0; /* Keep the previous sheet in use. */
    }
    sceIoMkdir("cache", 0777);
    sceIoMkdir("cache/themes", 0777);
    char file[96], key[104]; /* Reuse file for the directory, then the full filename. */
    snprintf(file, sizeof(file), "cache/themes/%s", design);
    sceIoMkdir(file, 0777);
    snprintf(file, sizeof(file), "cache/%s", installed);
    snprintf(key, sizeof(key), "%s.key", file);
    ThemeKey saved = {hash, checksum(2166136261u, out, bytes)};
    /* A failed key write makes the next launch verify or repair this page.
     * Keep the old live sheet unless both files were installed. */
    if (!install_file(file, out, bytes) || !install_file(key, &saved, sizeof(saved))) {
        free(out);
        return 0;
    }
    loaded[sheet] = hash;
    sceKernelDcacheWritebackRange(out, bytes);
    *replacement = out;
    return 1; /* Only main may now upload or release this page. */
}
