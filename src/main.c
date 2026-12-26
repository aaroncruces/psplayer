/**
 * @file
 * @brief Own the UI thread, input routing, presentation and shutdown.
 *
 * The main loop selects screens and advances the folder queue. The audio
 * worker owns decoding. The system callback only requests a clean exit.
 * See specs/003-now-playing.md for the demo startup and controls.
 */
#include <pspkernel.h>
#include <pspctrl.h>
#include <pspdisplay.h>
#include "audio/folder_queue.h"
#include "audio/mp3_player.h"

#include "lib/graphics/framebuffer.h"
#include "lib/init_subsystems/init_sampling_analog.h"
#include "lib/init_subsystems/init_store.h"
#include "lib/init_subsystems/psp_callbacks.h"
#include "screens/file_browser_screen.h"
#include "screens/home_screen.h"
#include "screens/now_playing.h"
#include "state/app_state.h"
#include "state/settings.h"
#include "state/theme.h"

/* The SDK macro embeds the module name, attributes and version 1.0 in the
 * executable. PSPLink looks up the running module by this name. */
PSP_MODULE_INFO("psplayer", 0, 1, 0);

/**
 * @brief Deliver newly pressed buttons to the current screen once.
 * @param[in,out] redraw On a press, request a refresh of both framebuffers.
 * @return Zero for START to exit, one to continue, including an empty read.
 *
 * A rising edge is a bit set in the new sample and clear in the old one.
 * Holding Cross while opening Files cannot also select the first song.
 */
static int update_current_screen(int *redraw) {
	/* A static local starts at zero and keeps the last successful button
	 * mask between calls. The pad structure holds just this sample. */
	static unsigned int previous;
	SceCtrlData pad;
	/* A failed or empty read leaves pad unusable. Keep running and preserve
	 * the previous mask until a valid sample arrives. */
	if (sceCtrlReadBufferPositive(&pad, 1) <= 0) return 1;
	/* The bitwise complement ~previous masks out buttons already held. */
	unsigned int pressed = pad.Buttons & ~previous;
	previous = pad.Buttons;
	/* A new press can change the UI even if playback time stays the same. */
	if (pressed) *redraw = 2;

	/* START wins over every screen action. Zero asks main to leave its
	 * loop. */
	if (pressed & PSP_CTRL_START) return 0;
	/* Now Playing gives Cross and Square different meanings. Returning
	 * here prevents either action leaking through to the browser. */
	if (getActiveScreen() == AUDIO_PLAYER) {
		/* The jack, HOLD and volume can change without a new game button.
		 * Refresh both buffers even when the song is paused. */
		if (now_playing_poll(pad.Buttons)) *redraw = 2;
		now_playing_update(pressed);
		return 1;
	}
	/* A shoulder button needs a selection to show. Consume the whole sample
	 * on a transition so the new screen gets no extra action. */
	if ((pressed & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) && folder_queue_count()) {
		setActiveScreen(AUDIO_PLAYER);
		return 1;
	}
	/* Square is independent. In the next chain, Stop wins over Previous,
	 * which in turn wins over Next when buttons arrive together. */
	if (pressed & PSP_CTRL_SQUARE) mp3_toggle_pause();
	if (pressed & PSP_CTRL_TRIANGLE) mp3_stop();
	else if (pressed & PSP_CTRL_LEFT) folder_queue_skip(-1);
	else if (pressed & PSP_CTRL_RIGHT) folder_queue_skip(1);
	/* Files handles its own Cross action. From Home, Cross opens the list
	 * and changes screens without selecting a row. */
	if (getActiveScreen() == FILE_BROWSER) {
		file_browser_screen_update(pressed);
	} else if (pressed & PSP_CTRL_CROSS) {
		file_browser_open();
		setActiveScreen(FILE_BROWSER);
	}
	/* A handled press and a quiet frame both allow the loop to continue. */
	return 1;
}

/**
 * @brief Draw the active screen into the back buffer without presenting it.
 *
 * Only the main loop swaps buffers. An unknown screen uses Home as fallback.
 */
static void render_current_screen(void) {
	/* Each break ends this dispatch after one renderer. Falling through
	 * would let the next screen paint over the first. */
	switch (getActiveScreen()) {
		case HOME:
			home_screen_render();
			break;
		case FILE_BROWSER:
			file_browser_screen_render();
			break;
		case AUDIO_PLAYER:
			now_playing_render();
			break;
		default:
			/* Draw HOME as a visual fallback if state somehow becomes invalid. */
			home_screen_render();
			break;
	}
}

/**
 * @brief Initialize services and run until START or the PSP exit callback.
 * @return Zero if sceKernelExitGame returns after shutdown.
 *
 * The demo prepares its display data before the first frame. Normal launches
 * open Home. Both paths remain silent until the listener requests a song.
 */
int main(void) {
	/* Only the UI changes this flag. The callback has a separate exit flag. */
	int is_running = 1;

	/* Initialize PSP/platform services before app state starts using them. */
	psp_setup_callbacks();
	init_sampling_analog();
	framebuffer_init();
	init_store();
	initSettingsState();
	initThemeState();

	/* The conditional picks Now Playing only if the demo file opened. This
	 * prepares the display without starting the decoder. */
	setActiveScreen(folder_queue_prepare_demo() ? AUDIO_PLAYER : HOME);
	/* One swap exchanges the display and draw targets. Two draws put the
	 * change in both buffers. During steady playback a new elapsed second
	 * triggers a refresh while input is still sampled every frame. */
	int redraw = 2;
	/* Cache the previous status and whole seconds for change detection. The
	 * two initial draws also cover a completely idle startup. */
	PlaybackState last_state = PLAYBACK_IDLE;
	unsigned int last_time = 0;
	/* Poll system exit at the frame boundary. START can also end this
	 * iteration immediately, before any more audio or drawing requests. */
	while (is_running && !psp_exit_requested()) {
		is_running = update_current_screen(&redraw);
		if (!is_running) break;
		/* Stop and explicit selections take priority over automatic advance. */
		if (mp3_state() == PLAYBACK_FINISHED && folder_queue_skip(1)) redraw = 2;
		/* Sample status and seconds after any skip. Either can change while
		 * no button is pressed, even during the same second. */
		PlaybackState status = mp3_state();
		unsigned int elapsed = mp3_seconds();
		if (status != last_state || elapsed != last_time) {
			redraw = 2;
			last_state = status;
			last_time = elapsed;
		}
		/* Count down once per presented buffer. The swap already waits for
		 * vertical blank, so only an idle iteration needs its own wait. */
		if (redraw) {
			render_current_screen();
			framebuffer_swap_buffers();
			--redraw;
		} else {
			/* Yield until the next display refresh instead of polling
			 * continuously. */
			sceDisplayWaitVblankStart();
		}
	}

	/* Release app-owned state before returning to the PSP shell. */
	mp3_stop();
	freeThemeState();
	sceKernelExitGame();
	/* Normal completion if the system exit call returns to us. */
	return 0;
}
