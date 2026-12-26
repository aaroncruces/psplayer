/**
 * @file
 * @brief A snapshot of the PSP controls and audio output for Now Playing.
 *
 * Only the UI reads this data. No field changes the system or player gain.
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
 * @brief Sample the PSP on the UI thread before drawing.
 * @param buttons Current controller bits, including held switches.
 * @return Independent readings. A missing volume reader leaves the jack
 *         and HOLD indications available.
 */
PspStatus psp_status_read(unsigned int buttons);
