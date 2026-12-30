/**
 * @file theme_cache.h
 * @brief Reuse a theme sheet at launch or prepare new pixels in the background.
 *
 * Main checks mandatory Classic first, then calls theme_cache_select()
 * before graphics initialization. All installed designs use the same
 * rectangles. The file worker can stage another design while these pixels remain live.
 *
 * Suppose you replace icons/circle.png. Main can open the last complete
 * buttons sheet before the music library is ready. The file worker later
 * checks its sources. Only that sheet needs the PNG reader. Main installs
 * the replacement between frames and owns its memory from then on.
 * A failed read leaves the previous buttons usable.
 */
#pragma once

#include <stddef.h>
#include <stdatomic.h>

/** Each number names one output file. The first three match icons.def.
 * Keep the two Now Playing sheets adjacent so subtracting THEME_PLAYER
 * selects index zero or one in the renderer. */
typedef enum theme_sheet {
    THEME_BUTTONS, THEME_SYMBOLS, THEME_FORMATS, THEME_BROWSE,
    THEME_PLAYER, THEME_HEADER, THEME_MENU, THEME_COLORS, THEME_COUNT
} ThemeSheet;

/** One PNG and its rectangle in a sheet. All coordinates count pixels.
 * The worker owns each path and keeps it alive until the reader returns.
 * @verbatim
 *   buttons, width 32     x in [0,32)     y in [20,40) for Circle
 *   browse row 151         x in [0,480)    divider in [480,512)
 * @endverbatim
 */
typedef struct theme_piece {
    char path[96]; /**< Relative PNG name built from the compiled layout. */
    unsigned short x, y, width, height; /**< Top left corner and exact dimensions. */
} ThemePiece;

/** The file worker lends the PRX one zero-filled destination. Width 512
 * indicates an opaque background. Other sheets keep transparency.
 * No pointer remains valid in the PRX after the call returns. */
typedef struct theme_job {
    const char *base; /**< Absolute application directory with a trailing slash. */
    const ThemePiece *pieces; /**< Images for this sheet in layout order. */
    int count, stride; /**< Number of images and colors between two row starts. */
    const char *edges; /**< One of smooth, sharp or crisp. */
    const atomic_uint *cancelled; /**< Yield between pictures for an urgent song. */
    unsigned short *pixels; /**< Worker allocation retained after the reader unloads. */
    const char **failed; /**< Lend the worker a failing piece's name until the job ends. */
} ThemeJob;

/** The module publishes one callable address. Return one for a complete
 * sheet or zero to discard the entire temporary image. */
typedef int (*ThemeReader)(const ThemeJob *job);

/**
 * @brief Choose the startup design after settings load and before the first draw.
 *
 * Call once on main. A complete alternate folder gets its own cache.
 * A missing required picture or a short packed page leaves Classic
 * active until a successful switch. The preference remains on disk for a later repair.
 * No worker may be running while this choice changes.
 */
void theme_cache_select(void);

/**
 * @brief Stage a full theme on the file worker between other jobs.
 *
 * For example, wait until every Dark Mode page is ready before replacing
 * the Classic text. On success pass each returned buffer exactly once
 * to framebuffer_install_theme on main. On failure ignore the slots.
 * @param name Validated name in the permanent settings list.
 * @param[out] set One owned allocation per sheet on success.
 * @return One for a complete design, zero if nothing should change.
 */
int theme_cache_stage(const char *name, unsigned char *set[THEME_COUNT]);

/**
 * @brief Try the selected cache and any alternate packed theme file.
 *
 * Call at startup or from the sole file worker during a switch. On failure
 * refill the whole buffer from the shipped file. A partial read can
 * already have overwritten its first bytes.
 * @param path Classic layout name such as themes/classic/buttons.rgba4444.
 * @param[out] data Caller-owned destination for this sheet.
 * @param bytes Required file size, including row padding.
 * @return One for a complete sheet, zero to read the original Classic file.
 */
int theme_cache_load(const char *path, void *data, size_t bytes);

/**
 * @brief Check one sheet on the file worker, between urgent song requests.
 *
 * Start at THEME_BUTTONS and advance once per completed sheet. When
 * the menu requests a rebuild, pass force for the whole set. A warm
 * launch normally returns one without allocating or loading a module.
 * @param sheet One page number below THEME_COUNT.
 * @param force Nonzero to convert even a complete match.
 * @param cancelled Read on the worker. Main may request a turn.
 * @param[out] replacement Newly allocated page for main, NULL on a hit or failure.
 * @param[out] problem Worker-owned 96 bytes for a bad input path, or an
 *         empty string when no source file was identified.
 * @return One for success, zero for failure, minus one to retry after interruption.
 */
int theme_cache_step(ThemeSheet sheet, int force, const atomic_uint *cancelled,
                     unsigned char **replacement, char problem[96]);

/**
 * @brief Find a missing required picture in the current design before opening the library.
 *
 * Run on main after checking theme.ini. This checks installed PNG names,
 * even when every texture is already cached. The background converter
 * later checks the pictures themselves. The caller owns the output.
 *
 * @param path Space for 96 bytes including the final zero.
 * @return One if every required picture exists, zero with its name in path.
 */
int theme_sources_present(char path[96]);
