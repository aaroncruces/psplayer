#pragma once

#include "state/app_state.h"

/*
 * Runs the temporary hello-world screen.
 *
 * This is not the final psplayer app shell. It exists as a small runnable
 * screen while the PSP initialization and library structure are being built.
 */
int hello_world_run(PsplayerAppState *app_state);
