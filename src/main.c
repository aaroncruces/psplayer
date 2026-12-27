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
 * With HOLD on, the main loop still checks for the next song. Only
 * drawing goes quiet after the last black frame. Unlock draws the
 * current title and clock even if several songs passed in the dark.
 * Actual PSP sleep is a different event. Before handling buttons or
 * decoder replies, service_sleep() keeps a bookmark in RAM and retires
 * the old stream so a failed read on wake cannot advance the album.
 */
#include <pspkernel.h>
#include <pspctrl.h>
#include <pspdisplay.h>
#include <psppower.h>
#include "audio/folder_queue.h"
#include "files/file_worker.h"
#include "input/controls.h"
#include "audio/mp3_player.h"
#include "audio/pcm_reader.h"

#include "lib/graphics/framebuffer.h"
#include "lib/init_subsystems/psp_callbacks.h"
#include "screens/file_browser_screen.h"
#include "screens/now_playing.h"
#include "state/app_state.h"
#include "state/settings.h"
#include "state/session.h"

/* The PSP development kit turns this line into a label inside the
 * executable. PSPLink uses "psplayer" to find our running program. The
 * final two numbers are the major and minor parts of version 1.0. */
PSP_MODULE_INFO("psplayer", 0, 1, 0);

/* Reserve at most 4 MiB for the player's own malloc calls, including
 * the 469 KiB of backgrounds that must survive between frames. Leaving
 * the rest to the PSP lets a FLAC decoder and a temporary JPEG reader
 * coexist. Neither module takes its private heap from this block. */
PSP_HEAP_SIZE_KB(4096);

/**
 * @brief Close the current song for system sleep and reopen it once on wake.
 *
 * If Kaizin was playing at 00:25, keep its selected row, cover and second
 * in memory. Stop the worker before its old file handle can report an error
 * as the Memory Stick powers down. On wake use the same bookmark path as
 * a normal launch. A paused track stays quiet at its saved position until
 * Cross. An idle player or a failed open never starts by itself.
 *
 * @param[out] redraw Set main's pending frame request after waking.
 * @return 1 to wait another turn for the system, 0 for normal processing.
 */
static int service_sleep(int *redraw) {
	/* Only the main thread uses these values. Zero means there is no
	 * interrupted session. A second sleep notice must not erase the time. */
	static int waiting;
	static int play_again;
	static unsigned int began; /* Low 32 bits of the clock in microseconds. */
	unsigned int events = psp_take_power_events();
	/* The usual path needs no clock query or audio operation. */
	if (!waiting && !(events & PLAYER_SLEEP)) return 0;

	/* The first sleep notice owns the bookmark. Main has not collected
	 * a failure from the outgoing worker yet, so its clock is still valid. */
	if (!waiting) {
		PlaybackState state = mp3_state();
		play_again = state == PLAYBACK_PLAYING || state == PLAYBACK_LOADING;
		/* Paused also has an open file. Keep its time, but leave the
		 * queue ready for Cross rather than playing without permission. */
		if (play_again || state == PLAYBACK_PAUSED) {
			app_state.resume_seconds = mp3_seconds();
			/* Stop wakes a paused worker. The wait is bounded to 500 ms.
			 * A slow worker keeps ownership until normal cleanup finishes. */
			mp3_shutdown();
		}
		began = sceKernelGetSystemTimeLow();
		waiting = 1;
	}
	/* Wait in short sleeps so an exit request can still reach main. If
	 * firmware omits the wake notice, two seconds of running clock time
	 * prevent the player from staying stuck here indefinitely. */
	if (!(events & PLAYER_WAKE) && sceKernelGetSystemTimeLow() - began < 2000000u) {
		sceKernelDelayThread(20000);
		return 1;
	}
	/* A second wake notification without another sleep is harmless.
	 * Give the Memory Stick time to come back before asking for the file. */
	waiting = 0;
	sceKernelDelayThread(500000);
	/* A real failure leaves the bookmark intact for a manual retry.
	 * Keep a paused song silent and never start audio on the way out. */
	if (play_again && !psp_exit_requested()) folder_queue_play();
	/* The screen may have lost its picture. Redraw even a paused tab. */
	*redraw = 1;
	return 0;
}

/**
 * @brief Give one turn of input to the screen that was open when it arrived.
 *
 * Suppose a shoulder press opens Now Playing. Finish handling Browse
 * before that same press can send us back. The input reader remembers
 * held buttons across turns, so switching again takes a new press.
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

	/* The switch belongs to both tabs. Skip the clock read during normal
	 * use. The first unlocked reading also comes here to cancel the timer. */
	if (input.hold || app_state.hold != HOLD_OPEN) {
		HoldPhase next = controls_hold_phase(app_state.hold, input.hold,
		                                    sceKernelGetSystemTimeLow());
		/* Even a paused tab needs one fresh picture on lock or unlock. */
		if (next != app_state.hold) *redraw = 1;
		app_state.hold = next;
		/* Nothing is visible. Leave device labels until we wake up. */
		if (next == HOLD_DARK) return 1;
	}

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

	/* Browse has no device indicators. With no action there is
	 * nothing left to check here. Main still checks for playback changes. */
	if (!actions) return 1;
	/* Either shoulder opens the player, even with no song. Finish
	 * this turn here so the same press cannot immediately go back. */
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
	if (actions & ACTION_STOP) {
		/* A deliberate Stop also clears a pending restart position. */
		app_state.resume_seconds = 0;
		mp3_stop();
	} else if (actions & (ACTION_PREVIOUS | ACTION_NEXT)) {
		/* The queue uses -1 for the song before this one and +1 for the
		 * song after it. */
		int direction = (actions & ACTION_PREVIOUS) ? -1 : 1;
		/* A rejected skip at either end leaves the picture unchanged. */
		if (folder_queue_skip(direction)) *redraw = 1;
	}

	/* Now Playing returned above. Only a visible change in Browse, such
	 * as moving to another row, needs a frame here. */
	if (file_browser_screen_update(actions)) *redraw = 1;
	/* Navigation and playback both leave the app running. */
	return 1;
}

/**
 * @brief Draw the screen that main chose for this frame.
 *
 * Browse already has a list or a notice when main calls us. Now Playing
 * uses the last selection or its empty view. Draw just one of them into the hidden
 * buffer so the next swap reveals a complete screen.
 */
static void render_current_screen(void) {
	/* Use the same screen choice that handled the buttons this turn. */
	if (app_state.active_screen == AUDIO_PLAYER) {
		now_playing_render();
	} else {
		/* The first normal frame is the music list itself. */
		file_browser_screen_render();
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
	/* is_running starts at 1. SELECT changes it to 0. The PSP can also ask us
	 * to quit through a separate function, called a callback. */
	int is_running = 1;

	/* Listen for system exit requests even while startup is in progress. */
	psp_setup_callbacks();
	/* Remember where the game lives before passing work to threads
	 * without a starting directory. FLAC code stays on disk for now. */
	pcm_init();
	/* Zero uses the PSP's usual controller timing. Screens receive
	 * actions derived from buttons and the D-pad. Digital mode leaves out
	 * the stick coordinates that no control uses. */
	sceCtrlSetSamplingCycle(0);
	sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);

	/* Both screens share the same resources. Initialization prepares
	 * the font and loads Classic once before either screen draws.
	 *
	 *    Main RAM                         VRAM
	 *    32 KiB font                      A and B, 272 KiB each
	 *    32 KiB command list              including two margin sheets
	 *    16 KiB buttons ──── upload ────→ margin A, then free RAM copy
	 *    16 KiB symbols ──── upload ────→ margin B, then free RAM copy
	 *     8 KiB formats ──── upload ────→ after page B, then free RAM copy
	 *    Browse 152 KiB ──── when shown → shared page A, 256 KiB
	 *    Player 317 KiB ──── when shown → same A and page B, 64 KiB
	 *    Keep both sources and 40 bytes of colors until shutdown.
	 *
	 * Missing icons leave short key labels. The player still opens. */
	framebuffer_init();
	initSettingsState();

	/* If the background file thread starts, give it one job before choosing
	 * a screen. Look for the optional demo. Keep preparing at 1 until that
	 * thread has an answer. */
	int preparing = file_worker_start();
	/* Only a queued probe can give us a reply. Skip the wait if the
	 * worker could not start or could not save the path. */
	if (preparing) preparing = file_worker_track("demo/track.mp3");
	/* Browse reports a failed scan if the reader itself is unavailable. */
	if (!preparing) {
		file_browser_open();
	}
	/* Start at 1 so the first screen appears even if nobody touches a
	 * button. Later a new press and a change of song time can both set this
	 * to 1 in the same turn. We still draw only once. */
	int redraw = 1;
	/* Each trip handles one controller reading and any replies that have
	 * arrived. The loop continues only while we want to run AND the PSP has
	 * not requested exit. The ! turns an exit request into a false
	 * condition. */
	while (is_running && !psp_exit_requested()) {
		/* Sleep wins over an error or Finished from the old decoder.
		 * While waiting, check for exit again before touching any file. */
		if (service_sleep(&redraw)) continue;
		/* Only one startup request is outstanding at a time.
		 *
		 *    demo probe ── found ─────────────────→ demo Ready
		 *         ↓ missing
		 *    saved album scan → saved song details → restored tab
		 *         ↓ missing or stale
		 *    ordinary Browse at the music root
		 *
		 * Keep polling once per turn so SELECT works during a slow scan. */
		if (preparing) {
			const FileResult *reply = file_worker_poll();
			/* No answer yet. Keep waiting without submitting the same work twice. */
			if (reply) {
				/* Only a successful scan or selection queues another job. */
				preparing = 0;
				/* The folder reply belongs to the saved album. A match
				 * queues its metadata without asking the decoder to play. */
				if (reply->folder) {
					preparing = session_restore(reply->folder);
				} else if (app_state.queue.count) {
					/* A pinned queue identifies the reply to that metadata
					 * request. Even an unreadable tag supplies filename defaults. */
					app_state.track = reply->track;
					/* A shorter file may have replaced the original song.
					 * Never show 05:00 beside a known length of 01:34.
					 * Zero means unknown, so the decoder checks on Play. */
					if (app_state.track.duration &&
					    app_state.resume_seconds >= app_state.track.duration) {
						app_state.resume_seconds = 0;
					}
				} else if (reply->opened) {
					/* The standalone demo keeps its own silent launch path. */
					folder_queue_prepare_demo(&reply->track);
					app_state.active_screen = AUDIO_PLAYER;
				} else {
					/* Only a missing demo leads us to the exit bookmark. */
					preparing = session_scan();
				}
				/* No further job and no selection means a new or stale
				 * installation. Start the ordinary root scan exactly once. */
				if (!preparing && !app_state.queue.count) file_browser_open();
			}
		}
		/* The & here means "address of". The button handler can set our redraw
		 * variable directly. Its separate return value tells us whether SELECT
		 * was pressed. */
		/* Keep the old phase for this turn so the screen goes black once,
		 * even if the next hour of music changes the clock 3,600 times. */
		HoldPhase previous = app_state.hold;
		is_running = update_current_screen(&redraw, preparing);
		/* SELECT also works while we check for the demo. Break goes to
		 * the cleanup calls after the loop, skipping the rest of this turn. */
		if (!is_running) break;
		/* Send one black picture, then leave the panel under system control.
		 * The visible clear covers [0,480) × [0,272), leaving both
		 * hidden icon sheets untouched for the first frame on unlock. */
		if (app_state.hold == HOLD_DARK && previous != HOLD_DARK) {
			framebuffer_begin_frame();
			framebuffer_clear(0xff000000);
			framebuffer_swap_buffers();
		}
		/* While the first file is still being checked, wait for the next
		 * display refresh. continue goes straight back to the while condition.
		 * We can check SELECT again without trying to draw a screen too early. */
		if (preparing) {
			/* While dark we need only a short sleep between input reads.
			 * A pending library scan must not depend on an active LCD. */
			if (app_state.hold == HOLD_DARK) sceKernelDelayThread(33000);
			/* Otherwise follow the normal display rate during startup. */
			else sceDisplayWaitVblankStart();
			continue;
		}
		/* Apply audio events after input. An explicit Stop or Skip wins
		 * over completion of the old song in the same frame. */
		/* Remember that this was a new request even if the decoder
		 * started so quickly that Loading never appeared on screen. */
		int opening = mp3_state() == PLAYBACK_LOADING;
		mp3_update();
		PlaybackState status = mp3_state();
		/* Remember only a confirmed start. A failed or cancelled open
		 * must not replace the last song we actually heard. */
		if (opening && (status == PLAYBACK_PLAYING || status == PLAYBACK_FINISHED)) {
			/* A successful start hands timing to the audio worker.
			 * Until this point a failed attempt can still be retried. */
			app_state.resume_seconds = 0;
			session_remember();
		}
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
			file_browser_accept(files->folder, 0);
			/* Remember the listing while away from Files, but redraw it
			 * only when its rows are visible. */
			if (app_state.active_screen == FILE_BROWSER) redraw = 1;
		} else if (files) {
			/* A song reply replaces all the labels in one assignment. On a
			 * skip within an album, this is the first time the new labels
			 * become visible. The next poll can reuse the reply.
			 *
			 *    FileResult.track             app_state.track
			 *    title, artist, album ─copy─→ title, artist, album
			 *    duration             ─copy─→ duration
			 *    cover address        ─copy─→ cover address
			 *          └──────────→ one RGB565 page ←─────┘
			 *
			 * The file worker owns the pixels. A missing cover copies
			 * a NULL address, which asks Now Playing for a placeholder. */
			app_state.track = files->track;
			/* A title arriving in the background should not wake a screen
			 * that never displays it. */
			if (app_state.active_screen == AUDIO_PLAYER) redraw = 1;
		}

		/* Zero keeps invisible timer ticks from triggering a redraw. */
		unsigned int elapsed = 0;
		/* Browse hides the clock while idle or in error. Now Playing
		 * also shows progress when paused or finished. */
		if (app_state.active_screen == AUDIO_PLAYER ||
		    (status != PLAYBACK_IDLE && status != PLAYBACK_ERROR)) {
			/* Before the first Play the saved clock belongs to the
			 * selection. Once sound starts the audio worker owns it. */
			elapsed = (status == PLAYBACK_IDLE || status == PLAYBACK_ERROR)
				? app_state.resume_seconds : mp3_seconds();
		}
		/* Use one reading for the whole screen. If the sound thread counts
		 * another second while we draw, we will notice on the next trip. This
		 * keeps the clock and the progress bar in agreement. */
		if (status != app_state.playback || elapsed != app_state.elapsed) {
			/* One tick per playing second keeps an unattended album going.
			 * Reset only automatic suspend. A display tick could wake the
			 * backlight. Paused and stopped songs allow ordinary sleep. */
			if (app_state.hold != HOLD_OPEN && status == PLAYBACK_PLAYING) {
				scePowerTick(PSP_POWER_TICK_SUSPEND);
			}
			app_state.playback = status;
			app_state.elapsed = elapsed;
			redraw = 1;
		}
		/* Draw changes only while visible and once the current screen has
		 * complete rows or an error. Keep redraw set while waiting. */
		if (app_state.hold == HOLD_DARK) {
			/* Keep processing song changes above, but sleep between switch
			 * checks. About 30 checks a second keeps unlock responsive.
			 * Leave redraw pending so the next visible frame is current. */
			sceKernelDelayThread(33000);
		} else if (redraw && (app_state.active_screen != FILE_BROWSER || file_browser_ready())) {
			/* Follow a press of Pause through these three calls.
			 *
			 *   begin     CPU starts a list in RAM
			 *   render    CPU adds rectangles and text → GE draws Paused
			 *   swap      wait for GE → queue switch → wait for VBlank
			 *                                                  ↓
			 *                                      LCD now shows Paused
			 *
			 * The CPU never copies a whole canvas to VRAM. The GE draws
			 * there directly. Clear redraw so a quiet turn can sleep. */
			framebuffer_begin_frame();
			render_current_screen();
			/* Blend black over just the visible area. A top byte of 0x70
			 * covers 112/255 of each color. The firmware retains control
			 * of the physical backlight and the listener’s brightness setting. */
			if (app_state.hold == HOLD_DIM) {
				framebuffer_fill_rect(0, 0, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT, 0x70000000);
			}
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
	/* The last displayed clock and tab survive worker cleanup. This is
	 * the only save in a run, including an exit requested by the PSP. */
	session_save();
	/* Finish the last drawing commands before returning to the system. */
	framebuffer_shutdown();
	sceKernelExitGame();
	/* Normal completion if the system exit call returns to us. */
	return 0;
}
