#include "psplayer_app.h"

#include <pspctrl.h>
#include <pspdebug.h>
#include <pspkernel.h>

#include "psp_callbacks.h"

static void show_hello_screen(void) {
	pspDebugScreenPrintf("\n\nnew message!");
	pspDebugScreenPrintf("\n\nPress CROSS to exit.");
}

static void wait_for_cross(void) {
	SceCtrlData pad;

	while (1) {
		sceCtrlReadBufferPositive(&pad, 1);
		if (pad.Buttons & PSP_CTRL_CROSS) {
			break;
		}
		sceKernelDelayThread(10000);
	}
}

int psplayer_app_run(void) {
	psp_setup_callbacks();
	pspDebugScreenInit();
	sceCtrlSetSamplingCycle(0);
	sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

	show_hello_screen();
	wait_for_cross();

	sceKernelExitGame();
	return 0;
}
