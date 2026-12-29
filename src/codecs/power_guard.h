/**
 * @file power_guard.h
 * @brief Let a listener slide out of HOLD without a short POWER flick
 *        putting the PSP to sleep.
 *
 * Load power-guard.prx before linking its user call. PSPLink links it
 * into the listening player. A card launch borrows it from guard.prx
 * until shutdown. Pass every power callback, including HOLD changes.
 * For example, seeing HOLD leave the down position starts a window (one second by default)
 * in which a push into POWER can qualify. The first qualifying press
 * then gives the thumb three seconds to return to the middle. Ordinary
 * POWER without a recent unlock still puts the PSP to sleep.
 */
#pragma once

/**
 * @brief Tell the guard which switch and battery flags the PSP reported.
 *
 * A true result means the listener just left HOLD and touched POWER.
 * Leave the song playing while the guard waits for one sleep query.
 * Forward actual suspension and wake notices to the player as usual.
 *
 * @param grace_ms Window in milliseconds. Zero disables protection.
 * @param flags Complete PSP power notification, including low battery.
 * @return One for a protected press, zero for normal power handling.
 */
int psplayer_guard_switch(unsigned int flags, unsigned int grace_ms);

/**
 * @brief Read only the three sound buttons that still work during HOLD.
 *
 * Main calls with reset on entry, then polls only if the listener chose
 * Accept. Each turn collects the previous reading without waiting and
 * requests another. A fresh minus tap asks the PSP for one lower step. A failed
 * reading, an incomplete press across unlock or a chord does nothing.
 * @param reset Nonzero to forget gestures without reading the hardware.
 */
void psplayer_guard_sound(int reset);

/* The installed adapter fills this pair in main's memory at launch.
 * Both addresses expire together when the adapter stops. The kernel
 * receives only numbers, never this pair or any pointer into the app. */
typedef int (*GuardCall)(unsigned int, unsigned int);
typedef struct guard_calls {
    GuardCall power;  /**< Power callback thread reports switch and battery flags. */
    void (*sound)(int); /**< Main alone follows sound keys while HOLD is steady. */
} GuardCalls;
