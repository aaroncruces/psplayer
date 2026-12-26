/**
 * @file main.c
 * @brief Decide what the player should do next and what the listener should
 *        see.
 *
 * Start at main() near the bottom of this file. Imagine pressing Cross on a
 * song. The main loop reads that press, asks the audio code to start the
 * song and updates the bottom of Files. You can keep browsing or press a
 * shoulder button to see Now Playing.
 *
 * How can both happen at once? The PSP shares its time between
 * several sequences of instructions called threads. Main reads buttons and
 * draws the screens. The audio thread feeds sound to the speakers. A third
 * thread reads folders, titles and pictures. Main checks for their answers
 * on each trip through the loop.
 *
 * To follow a button, read update_current_screen(). To see when a change
 * becomes visible, follow redraw from the top of main() to
 * framebuffer_swap_buffers() near the bottom.
 */
#include <pspkernel.h>
#include <pspctrl.h>
#include <pspdisplay.h>
#include "audio/folder_queue.h"
#include "files/file_worker.h"
#include "input/controls.h"
#include "audio/mp3_player.h"

#include "lib/graphics/framebuffer.h"
#include "lib/init_subsystems/psp_callbacks.h"
#include "screens/file_browser_screen.h"
#include "screens/home_screen.h"
#include "screens/now_playing.h"
#include "state/app_state.h"
#include "state/settings.h"
#include "state/theme.h"

/* The PSP development kit turns this line into a label inside the
 * executable. PSPLink uses "psplayer" to find our running program. The
 * final two numbers are the major and minor parts of version 1.0. */
PSP_MODULE_INFO("psplayer", 0, 1, 0);

/**
 * @brief Give one turn of input to the screen that was open when it arrived.
 *
 * Suppose Cross opens Files. We finish this turn on the Home path, so that
 * same Confirm cannot also choose a row in Files. controls_read() remembers
 * held buttons across turns. Only another press can select the song.
 *
 * A return of one lets main keep running. A separate request through redraw
 * asks for a new picture. A song can pause without changing screens, so main
 * also checks for playback changes after this call.
 *
 * @param[in,out] redraw Main's pending frame request. Only ever set it to 1.
 * @param preparing 1 while the worker is looking for the startup demo.
 * @return 0 to exit, 1 to continue even when no reading was available.
 */
static int update_current_screen(int *redraw, int preparing) {
	/* Keep the actions and HOLD position only for this turn. */
	InputSample input;
	/* On failure neither field is ready. Try again on the next turn. */
	if (!controls_read(&input)) return 1;

	/* A single number can contain several actions, one per bit. */
	unsigned int actions = input.actions;
	/* Allow exit even before the first screen is ready. */
	if (actions & ACTION_EXIT) return 0;
	/* We still read the controller above so holding Cross through startup
	 * cannot accidentally start the demo when it appears. */
	if (preparing) return 1;

	/* Now Playing owns the device indicators as well as its commands. */
	if (app_state.active_screen == AUDIO_PLAYER) {
		/* HOLD and the headphone jack can change on a turn with no action.
		 * Set the flag through main's pointer so its next draw includes them. */
		if (now_playing_poll(input.hold)) *redraw = 1;
		/* A change in volume must never swallow a simultaneous command.
		 * Skip the handler only when there is nothing to do. */
		if (actions && now_playing_update(actions)) *redraw = 1;
		/* Finish here so a Play action cannot also pause in the browser. */
		return 1;
	}

	/* Home and Files have no device indicators. With no action there is
	 * nothing left to check here. Main still checks for playback changes. */
	if (!actions) return 1;
	/* A shoulder request reaches us only when a song is selected. End
	 * this turn before the newly opened player can interpret the request. */
	if (actions & ACTION_SHOW_PLAYER) {
		app_state.active_screen = AUDIO_PLAYER;
		*redraw = 1;
		return 1;
	}

	/* Outside Now Playing, Pause affects an existing song only. It can
	 * arrive together with another command, such as moving down a row. */
	if (actions & ACTION_PLAY_PAUSE) mp3_toggle_pause();
	/* The input reader gives us at most one of Stop, Previous and Next.
	 * Main will see Stop in the playback state it reads later this turn. */
	if (actions & ACTION_STOP) mp3_stop();
	else if (actions & (ACTION_PREVIOUS | ACTION_NEXT)) {
		/* The queue uses -1 for the song before this one and +1 for the
		 * song after it. */
		int direction = (actions & ACTION_PREVIOUS) ? -1 : 1;
		/* A rejected skip at either end leaves the picture unchanged. */
		if (folder_queue_skip(direction)) *redraw = 1;
	}

	/* Files alone owns the highlight. Let it apply movement before Confirm. */
	if (app_state.active_screen == FILE_BROWSER) {
		/* Only a visible change, such as a different row, needs a frame. */
		if (file_browser_screen_update(actions)) *redraw = 1;
	} else if (actions & ACTION_CONFIRM) {
		/* Confirm on Home opens the list. File selection waits for a new
		 * action after the browser has received its rows. */
		file_browser_open();
		app_state.active_screen = FILE_BROWSER;
		*redraw = 1;
	}
	/* Navigation and playback both leave the app running. */
	return 1;
}

/**
 * @brief Draw the screen that main chose for this frame.
 *
 * Suppose Cross just changed active_screen from HOME to FILE_BROWSER. The
 * switch now calls only the file browser. Its drawing goes into a second
 * image in memory while the LCD keeps showing Home. Main shows the new image
 * after the whole screen is ready.
 */
static void render_current_screen(void) {
	/* C starts at the matching case and keeps running down the page until
	 * break. Without the break after HOME we would also draw Files on top of
	 * it. The default gives us a usable screen even if the saved number is
	 * wrong. */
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
 * @brief Start the player, respond to the listener and close everything on
 *        exit.
 *
 * Read the while loop as one turn of the player. Check the buttons, find out
 * what the audio and file threads finished, then decide whether the picture
 * needs to change. The PSP can play many blocks of sound while the same
 * picture stays on the LCD.
 *
 * Order matters. Suppose the listener presses Stop just as a song ends. We
 * handle Stop first. That way a late message about the song ending cannot
 * start the next song against the listener's wishes.
 *
 * @return Zero if sceKernelExitGame returns after shutdown.
 */
int main(void) {
	/* is_running starts at 1. START changes it to 0. The PSP can also ask us
	 * to quit through a separate function, called a callback. */
	int is_running = 1;

	/* Listen for system exit requests even while startup is in progress. */
	psp_setup_callbacks();
	/* Zero uses the PSP's usual controller timing. Screens receive
	 * actions derived from buttons and the D-pad. Digital mode leaves out
	 * the stick coordinates that no control uses. */
	sceCtrlSetSamplingCycle(0);
	sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);

	/* Prepare the screen, choose a theme name, then load its pictures.
	 * A missing settings file still leaves us with the default name. */
	framebuffer_init();
	initSettingsState();
	initThemeState();

	/* If the background file thread starts, give it one job before choosing
	 * a screen. Look for the optional demo. Keep preparing at 1 until that
	 * thread has an answer. */
	int preparing = file_worker_start();
	/* A missing worker cannot send a reply. Skip the request in that case
	 * so the loop can reach Home. */
	if (preparing) file_worker_track("demo/track.mp3");
	/* Start at 1 so the first screen appears even if nobody touches a
	 * button. Later a new press and a change of song time can both set this
	 * to 1 in the same turn. We still draw only once. */
	int redraw = 1;
	/* Each trip handles one controller reading and any replies that have
	 * arrived. The loop continues only while we want to run AND the PSP has
	 * not requested exit. The ! turns an exit request into a false
	 * condition. */
	while (is_running && !psp_exit_requested()) {
		/* During startup use the first file reply to choose Home or Now
		 * Playing. file_worker_poll() checks once and returns immediately, so a
		 * slow file cannot stop us reading START. */
		if (preparing) {
			const FileResult *demo = file_worker_poll();
			/* NULL means that the worker has no answer yet. Leave
			 * preparing set so the next frame tries again. */
			if (demo) {
				/* demo is an address. The expression demo->opened reads the
				 * opened field at that address. A reply saying the song was
				 * missing is still an answer. Keep Home in that case, then
				 * clear preparing for either outcome. */
				if (demo->opened) {
					folder_queue_prepare_demo(&demo->track);
					app_state.active_screen = AUDIO_PLAYER;
				}
				preparing = 0;
			}
		}
		/* The & here means "address of". The button handler can set our redraw
		 * variable directly. Its separate return value tells us whether START
		 * was pressed. */
		is_running = update_current_screen(&redraw, preparing);
		/* START also works while we check for the demo. Break goes to
		 * the cleanup calls after the loop, skipping the rest of this turn. */
		if (!is_running) break;
		/* While the first file is still being checked, wait for the next
		 * display refresh. continue goes straight back to the while condition.
		 * We can check START again without trying to draw a screen too early. */
		if (preparing) {
			/* Keep START responsive while waiting for startup file I/O. */
			sceDisplayWaitVblankStart();
			continue;
		}
		/* Apply audio events after input. An explicit Stop or Skip wins
		 * over completion of the old song in the same frame. */
		mp3_update();
		PlaybackState status = mp3_state();
		/* First check whether the song finished by itself. Only then does &&
		 * call folder_queue_skip(1). If another song exists, read its new state
		 * immediately so its title never appears beside Finished. */
		if (status == PLAYBACK_FINISHED && folder_queue_skip(1)) {
			status = mp3_state();
			redraw = 1;
		}

		/* Apply file results after selection changes. A newer request
		 * invalidates old work before it can reach the visible state. */
		const FileResult *files = file_worker_poll();
		/* files is NULL when there is no reply. C checks the left side of &&
		 * first, so it only looks inside a real reply. A folder address means
		 * the worker has finished listing a directory. */
		if (files && files->folder) {
			file_browser_accept(files->folder);
			/* Remember the listing while away from Files, but redraw it
			 * only when its rows are visible. */
			if (app_state.active_screen == FILE_BROWSER) redraw = 1;
		} else if (files) {
			/* The remaining kind of reply describes a song. Assignment copies the
			 * letters of the title and artist into app_state. For the picture it
			 * copies just an address. The actual picture stays in the file
			 * thread's memory. Save the reply now because the next poll can reuse
			 * it. */
			app_state.track = files->track;
			/* A title arriving in the background should not wake a screen
			 * that never displays it. */
			if (app_state.active_screen == AUDIO_PLAYER) redraw = 1;
		}

		/* Zero keeps invisible timer ticks from triggering a redraw. */
		unsigned int elapsed = 0;
		/* Home never displays a timer. Files hides it while idle or in
		 * error. Now Playing also shows progress when paused or finished. */
		if (app_state.active_screen == AUDIO_PLAYER ||
		    (app_state.active_screen == FILE_BROWSER &&
		     status != PLAYBACK_IDLE && status != PLAYBACK_ERROR)) {
			elapsed = mp3_seconds();
		}
		/* Use one reading for the whole screen. If the sound thread counts
		 * another second while we draw, we will notice on the next trip. This
		 * keeps the clock and the progress bar in agreement. */
		if (status != app_state.playback || elapsed != app_state.elapsed) {
			app_state.playback = status;
			app_state.elapsed = elapsed;
			redraw = 1;
		}
		/* Two things must be true before drawing. Something changed, and the
		 * current screen has enough information to draw safely. Files has to
		 * wait for complete rows or an error message. Leave redraw set while it
		 * waits. */
		if (redraw && (app_state.active_screen != FILE_BROWSER || file_browser_ready())) {
			/* Draw into the image the LCD is not showing. Swap the two images only
			 * once the new one is complete. Clear redraw so an unchanged screen
			 * takes no drawing work next time. */
			framebuffer_begin_frame();
			render_current_screen();
			framebuffer_swap_buffers();
			redraw = 0;
		} else {
			/* Let the PSP sleep until the LCD starts its next refresh. Otherwise
			 * we would keep asking the same questions as fast as the processor
			 * could run. */
			sceDisplayWaitVblankStart();
		}
	}

	/* We have left the loop, so there are no more button presses to handle.
	 * Give each background thread a short time to stop using its files and
	 * memory before exiting. */
	mp3_shutdown();
	file_worker_shutdown();
	/* End GPU use before freeing the textures it sampled. */
	framebuffer_shutdown();
	freeThemeState();
	sceKernelExitGame();
	/* Normal completion if the system exit call returns to us. */
	return 0;
}
