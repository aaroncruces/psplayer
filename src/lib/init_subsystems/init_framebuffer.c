#include "init_framebuffer.h"

#include "lib/graphics/framebuffer.h"

/*
 * Sets up the app-owned 32-bit framebuffer for graphical screens.
 *
 * This wrapper keeps the PSP display setup available as a pick-and-choose init
 * subsystem, matching the other init_subsystems modules.
 */
void init_framebuffer(void) {
	framebuffer_init();
}
