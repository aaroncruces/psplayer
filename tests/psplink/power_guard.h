/**
 * @file power_guard.h
 * @brief Let a listener slide out of HOLD without a short POWER flick
 *        putting the PSP to sleep.
 *
 * Load the temporary guard before the guarded PSPLink player. Only that
 * player's power callback calls this function. Pass each notification,
 * including ordinary HOLD changes, so a press after a long unlocked
 * interval cannot be mistaken for an accidental flick. A reset removes
 * the module. The regular player needs no kernel extension.
 */
#pragma once

/**
 * @brief Tell the guard which switch and battery flags the PSP reported.
 *
 * A true result means the listener just left HOLD and touched POWER.
 * Leave the song playing while the guard waits for one sleep query.
 * Forward actual suspension and wake notices to the player as usual.
 *
 * @param flags Complete PSP power notification, including low battery.
 * @return One for a protected press, zero for normal power handling.
 */
int psplayer_guard_switch(unsigned int flags);
