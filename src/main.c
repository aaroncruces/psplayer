#include <pspkernel.h>

#include "lib/hello_world.h"

PSP_MODULE_INFO("psplayer", 0, 1, 0);

/*
 * Starts the current demo program.
 *
 * The real psplayer app shell will eventually replace hello_world_run(), but
 * main() should stay small: choose the top-level program entry point and return
 * its status to the PSP runtime.
 */
int main() { //In C++ `auto main() -> int` is also valid.
	return hello_world_run();
}
