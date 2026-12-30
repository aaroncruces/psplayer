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
 * POWER without a recent unlock still puts the PSP to sleep. For
 * that press the player can ask to finish closing audio first. Use
 * GUARD_ARM once, then GUARD_FINISH after cleanup or GUARD_CANCEL
 * if the player cannot finish. Only a successful FINISH means the
 * application owes the system a replacement sleep request.
 * During that wait report an extra push with GUARD_REPEATED. Once
 * firmware announces suspend or wake use GUARD_RECOVERING instead.
 * End the protection with GUARD_END when the player is ready again.
 *
 * Protect each initialization separately. For a decoder send GUARD_OPEN
 * before creating the worker and GUARD_READY on first output or failure.
 * Use the other pairs below for the app, artwork reader and keyboard.
 * Each pair keeps POWER quiet for another half second. For example,
 * finishing a cover must leave a slower song startup protected.
 * Actual suspend and low battery still reach the player.
 */
#pragma once

/* Keep the same two-number call across the two loadable modules. A
 * normal report uses a delay from 0 to 3000 ms. These commands use
 * values outside that range with flags zero. Older guards reject them
 * and return zero, leaving ordinary firmware sleep available. */
typedef enum guard_operation {
    GUARD_REPORT = 0, /**< Player adapter substitutes the configured delay. */
    GUARD_ARM = 0x10000, /**< Offer to defer one query while closing the song. */
    GUARD_FINISH, /**< Stop deferring and claim an intercepted request once. */
    GUARD_CANCEL, /**< Stop deferring without requesting sleep. */
    GUARD_REPEATED, /**< Another push while closing the song. */
    GUARD_RECOVERING, /**< A push after actual suspend or wake began. */
    GUARD_END, /**< Remove any leftover protection when controls return. */
    /* Keep each start immediately followed by its finish. Each pair
     * owns one clock in the kernel, indexed by its distance from OPEN. */
    GUARD_OPEN, /**< Starting any audio decoder and its output channel. */
    GUARD_READY, /**< First output accepted or startup failed. */
    GUARD_LAUNCH, /**< The switch service is available during app launch. */
    GUARD_INTERACTIVE, /**< Startup work and the first frame are complete. */
    GUARD_ART, /**< Loading the image converter on the file thread. */
    GUARD_ART_READY, /**< The converter started or failed to load. */
    GUARD_KEYBOARD, /**< The PSP is preparing a text entry dialog. */
    GUARD_KEYBOARD_READY, /**< The dialog is available or failed. */
    GUARD_CLEAR /**< Forget initialization times at application exit. */
} GuardOperation;

/**
 * @brief Tell the guard which switch and battery flags the PSP reported.
 *
 * For a switch report, one protects a flick after HOLD or during initialization.
 * Leave the song playing while the guard waits for one sleep query.
 * Forward actual suspension and wake notices to the player as usual.
 *
 * @param option Delay in milliseconds for reports, otherwise a GuardOperation command.
 * @param flags Complete PSP power notification, including low battery.
 * @return One for a protected press, successful arm or claimed request.
 *         Zero for ordinary sleep, cancellation or no deferred query.
 */
int psplayer_guard_switch(unsigned int flags, unsigned int option);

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
