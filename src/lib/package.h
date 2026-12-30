/**
 * @file package.h
 * @brief Tell the listener which installed file needs another copy.
 *
 * Suppose an interrupted transfer left half of codecs/flac.prx on the
 * card. The opening screen names it even for a listener who plays MP3s.
 * Main checks sizes before opening music. The file worker later
 * asks package_step() to inspect the installation a
 * little at a time. A request to play FLAC can arrive before it finishes.
 * Call package_begin() once before services start. Use package_load()
 * for each local module. A matching record saves another read of the
 * decoder. A successful load belongs to the caller until unload.
 *
 * The build supplies the expected contents. Editable labels, pictures
 * and preferences go through their own readers so changing an accent or
 * swapping two buttons does not invalidate the installation.
 */
#pragma once

#include "psp_service.h"
#include <stdatomic.h>

/**
 * @brief Read the previous check results on main before any player threads start.
 *
 * Call once, before the volume and power helpers. An absent or incomplete
 * cache simply means the first caller for each file must read its bytes.
 * Force rebuild cache refreshes the results later through package_step().
 */
void package_begin(void);

/**
 * @brief Give the file worker one turn to check installed files.
 *
 * Start the cursor at zero on launch and on each rebuild. Keep scheduling
 * turns until this returns one. Copy a reported name before the next turn
 * clears the output slot. A bad file costs no playback state.
 *
 * @param cursor Worker-owned next row, kept between calls.
 * @param force Nonzero on rebuild to ignore dates from the previous pass.
 * @param cancelled Borrowed interrupt flag set by main for urgent work.
 * @param problem Receives a permanent relative name or NULL on this turn.
 * @return One after the last row. Zero asks for another turn.
 */
int package_step(unsigned *cursor, int force, const atomic_uint *cancelled, const char **problem);

/**
 * @brief Check a module immediately before giving its name to the PSP.
 *
 * Call package_load(path, sceKernelLoadModule) in place of a direct load.
 * The meter and WMA owners can also supply their firmware loader. Main,
 * sound and file threads may call independently. When the expected
 * checksum, size and modification date match, reuse the previous check.
 * A change that preserves both size and date requires a forced rebuild
 * to detect. Sony's ASF reader goes directly to its firmware loader.
 *
 * @param path Borrowed path ending in codecs/name.prx, or Sony's ASF path.
 * @param load Borrowed loader valid for the duration of this call.
 * @return A module ID to start and eventually unload, or a negative error.
 */
SceUID package_load(const char *path, PspLoad load);

/**
 * @brief Find a missing local module or packed Classic sheet before opening music.
 *
 * Call once on main, even on a warm launch. If someone removed flac.prx,
 * show its relative name and exit before restoring the last album. The
 * worker still checks notices and the contents of fixed files later.
 *
 * @return Permanent filename for the repair screen, or NULL when all fit.
 */
const char *package_required(void);
