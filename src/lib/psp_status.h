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
 */
#pragma once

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
 * @brief Connect the volume meter before the first screen is drawn.
 *
 * Call once from main before starting workers. A card installation
 * loads the reader beside the app. PSPLink can supply it before main.
 * If neither works, the jack and HOLD readings still remain available.
 */
void psp_status_init(void);

/**
 * @brief Give back only the meter modules the player loaded itself.
 *
 * Call on the main thread after the last screen update. Pausing, changing
 * songs and sleeping leave the meter in place. PSPLink owns its reader
 * until reset, so exiting a test cannot unload someone else's module.
 */
void psp_status_shutdown(void);
