/**
 * @file psp_status.h
 * @brief Describe the output jack, HOLD switch and system volume at one
 *        instant.
 *
 * Read each field separately. For example, a missing volume reader does not
 * stop the screen from saying Headphones. Volume 0 is a measured level,
 * muted means sound has been switched off and unknown means we have no
 * trustworthy number to show.
 *
 * Now Playing keeps a copy of these three readings. It can compare them with
 * the next reading before asking main to draw the screen again.
 * Main calls psp_status_init() once before polling and psp_status_shutdown()
 * after the last poll. Opening a new track does not change the reader.
 * The same startup connects two HOLD calls. Main alone polls sound.
 * The power callback uses the other call and can safely report events
 * after the guard connects. A missing guard leaves sleep to firmware.
 */
#pragma once

#include "modules/system/power_guard.h"

/** The PSP has 30 volume steps above silence. Negative values are states
 * outside the scale, so a failed read cannot look like zero volume. */
#define PSP_VOLUME_STEPS 30
#define PSP_VOLUME_UNKNOWN (-1)
#define PSP_VOLUME_MUTED (-2)

/** Returned by value. No pointers or hardware handles need releasing. */
typedef struct psp_status {
    int headphones; /**< 1 for a plug, 0 for no plug, negative if unknown. */
    int hold;       /**< Nonzero while the console's HOLD switch is engaged. */
    int volume;     /**< System step 0..30, PSP_VOLUME_MUTED or PSP_VOLUME_UNKNOWN. */
} PspStatus;

/**
 * @brief Gather the readings that belong on the Now Playing status line.
 *
 * Pass the current HOLD position from controls_read(). A switch can stay
 * on for many readings without any button changing. Check for
 * unknown and muted values before turning a volume number into the width of
 * a bar.
 *
 * @param hold Current switch position, 1 for on or 0 for off.
 * @return Independent readings. A missing volume reader leaves the jack
 *         and HOLD indications available.
 */
PspStatus psp_status_read(int hold);

/**
 * @brief Ask whether a switch press should leave the song playing.
 *
 * Forward each power service notification from the callback thread.
 * An unlock followed by a quick POWER push can protect one sleep query.
 * A low battery, a real suspend or a missing service always passes through.
 * The callback borrows the service only until this function returns.
 * Main marks the opening of any song. Its worker sends GUARD_READY
 * on the first block or failure, before main can unload the guard.
 * The file worker brackets converter startup. Main also brackets the
 * keyboard and app launch. Each completion leaves a 500 ms grace period.
 * Main can also finish or cancel a pending ordinary sleep. Send zero flags
 * with these commands. The module can grant at most one replacement.
 * @param operation GUARD_REPORT for notifications, otherwise a handoff command.
 * @param flags Complete power notification, including battery status.
 * @return One for a protected report, successful ARM or claimed FINISH.
 *         Missing support returns zero so firmware can handle the switch.
 */
int psp_status_guard(unsigned int flags, GuardOperation operation);

/**
 * @brief Connect the meter and switch guard before the first frame.
 *
 * Call once from main before starting workers. Send GUARD_INTERACTIVE
 * after the first usable frame to finish the launch window. A card installation
 * loads the reader beside the app. PSPLink can supply it before main.
 * If neither works, the jack and HOLD readings still remain available.
 */
void psp_status_init(void);

/**
 * @brief Return the meter and guard modules the player loaded itself.
 *
 * Call on the main thread after the last screen update. Pausing, changing
 * songs and sleeping leave the meter in place. PSPLink owns its reader
 * until reset, so exiting a test cannot unload someone else's module.
 */
void psp_status_shutdown(void);

/**
 * @brief Offer a locked input turn to the system sound keys.
 *
 * Call from main with the confirmed HOLD state before skipping a dark
 * frame. Entering starts a fresh gesture. Further calls let minus, plus
 * and mute work without waking the display or changing the song. Ignore
 * and a missing guard both leave sound alone.
 * @param entering Nonzero on the first locked turn, zero thereafter.
 * @param now Current low microseconds, allowed to wrap.
 */
void psp_status_hold_sound(int entering, unsigned int now);
