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
#include "files/file_worker.h"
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
 * @param preparing Nonzero while the demo probe determines the first screen.
 * @param[in,out] redraw Set to one for visible changes. Preserve earlier requests.
 * @return Zero for START to exit, one to continue, including an empty read.
 *
 * A rising edge is a bit set in the new sample and clear in the old one.
 * Holding Cross while opening Files cannot also select the first song.
 */
static int update_current_screen(int *redraw, int preparing) {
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
	/* START wins over every screen action. Zero asks main to leave its
	 * loop. */
	if (pressed & PSP_CTRL_START) return 0;
	/* Only exit is meaningful before the first screen is known. */
	if (preparing) return 1;
	/* Now Playing gives Cross and Square different meanings. Returning
	 * here prevents either action leaking through to the browser. */
	if (app_state.active_screen == AUDIO_PLAYER) {
		/* Poll devices even without a press. Combine simultaneous changes
		 * into one request without skipping the input handler. */
		if (now_playing_poll(pad.Buttons)) *redraw = 1;
		if (pressed && now_playing_update(pressed)) *redraw = 1;
		return 1;
	}
	/* Other screens have no device indicators. With no rising edge the
	 * only possible update is playback, checked separately by main. */
	if (!pressed) return 1;
	/* A shoulder button needs a selection to show. Consume the whole sample
	 * on a transition so the new screen gets no extra action. */
	if ((pressed & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) && app_state.queue.count) {
		app_state.active_screen = AUDIO_PLAYER;
		*redraw = 1;
		return 1;
	}
	/* Square is independent. In the next chain, Stop wins over Previous,
	 * which in turn wins over Next when buttons arrive together. */
	if (pressed & PSP_CTRL_SQUARE) mp3_toggle_pause();
	if (pressed & PSP_CTRL_TRIANGLE) mp3_stop();
	else if (pressed & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) {
		/* A successful skip can replace the title without changing status.
		 * At either end, the queue returns zero and we keep the old frame. */
		int direction = (pressed & PSP_CTRL_LEFT) ? -1 : 1;
		if (folder_queue_skip(direction)) *redraw = 1;
	}
	/* Files handles its own Cross action. From Home, Cross opens the list
	 * and changes screens without selecting a row. */
	if (app_state.active_screen == FILE_BROWSER) {
		if (file_browser_screen_update(pressed)) *redraw = 1;
	} else if (pressed & PSP_CTRL_CROSS) {
		file_browser_open();
		app_state.active_screen = FILE_BROWSER;
		*redraw = 1;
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
	switch (app_state.active_screen) {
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

	/* Probe the optional album on the file worker. A missing worker
	 * leaves Home available and Files can report an open failure. */
	int preparing = file_worker_start();
	if (preparing) file_worker_track("demo/track.mp3");
	/* One flag coalesces input, status and time changes. Start with a
	 * request so even a silent launch presents its first frame. */
	int redraw = 1;
	/* Poll system exit at the frame boundary. START can also end this
	 * iteration immediately, before any more audio or drawing requests. */
	while (is_running && !psp_exit_requested()) {
		/* Decide the first screen before sampling its device indicators.
		 * Missing demo files leave Home and the empty queue intact. */
		if (preparing) {
			const FileResult *demo = file_worker_poll();
			if (demo) {
				if (demo->opened) {
					folder_queue_prepare_demo(&demo->track);
					app_state.active_screen = AUDIO_PLAYER;
				}
				preparing = 0;
			}
		}
		is_running = update_current_screen(&redraw, preparing);
		if (!is_running) break;
		if (preparing) {
			/* Keep START responsive while waiting for startup file I/O. */
			sceDisplayWaitVblankStart();
			continue;
		}
		/* Apply audio events after input. An explicit Stop or Skip wins
		 * over completion of the old song in the same frame. */
		mp3_update();
		PlaybackState status = mp3_state();
		if (status == PLAYBACK_FINISHED && folder_queue_skip(1)) {
			status = mp3_state();
			redraw = 1;
		}

		/* Apply file results after selection changes. A newer request
		 * invalidates old work before it can reach the visible state. */
		const FileResult *files = file_worker_poll();
		if (files && files->folder) {
			file_browser_accept(files->folder);
			if (app_state.active_screen == FILE_BROWSER) redraw = 1;
		} else if (files) {
			/* Only Now Playing shows tags and the cover. The other screens
			 * use the filename and need no extra frame for metadata. */
			app_state.track = files->track;
			if (app_state.active_screen == AUDIO_PLAYER) redraw = 1;
		}

		/* Home never displays a timer. Files hides it while idle or in
		 * error. Now Playing also shows progress when paused or finished. */
		unsigned int elapsed = 0;
		if (app_state.active_screen == AUDIO_PLAYER ||
		    (app_state.active_screen == FILE_BROWSER &&
		     status != PLAYBACK_IDLE && status != PLAYBACK_ERROR)) {
			elapsed = mp3_seconds();
		}
		/* Render from this exact sample. A worker update during drawing
		 * will be detected on the next pass through the loop. */
		if (status != app_state.playback || elapsed != app_state.elapsed) {
			app_state.playback = status;
			app_state.elapsed = elapsed;
			redraw = 1;
		}
		/* Keep the pending redraw until all visible rows belong to the UI.
		 * The idle branch yields a frame even when scanning a slow folder. */
		if (redraw && (app_state.active_screen != FILE_BROWSER || file_browser_ready())) {
			/* Every screen paints the full visible area. The previous
			 * front buffer can keep its older image until the next change. */
			framebuffer_begin_frame();
			render_current_screen();
			framebuffer_swap_buffers();
			redraw = 0;
		} else {
			/* Yield until the next display refresh instead of polling
			 * continuously. */
			sceDisplayWaitVblankStart();
		}
	}

	/* Only final shutdown waits for workers, with a deadline for each. */
	mp3_shutdown();
	file_worker_shutdown();
	/* End GPU use before freeing the textures it sampled. */
	framebuffer_shutdown();
	freeThemeState();
	sceKernelExitGame();
	/* Normal completion if the system exit call returns to us. */
	return 0;
}
