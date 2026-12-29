/**
 * @file main.c
 * @brief Decide what the player should do next and what the listener should
 *        see.
 *
 * At launch controls_load() reads the editable button file once.
 * The examples below follow the defaults.
 * Start at main() near the bottom of this file. Imagine pressing Cross on a
 * song. The main loop reads that press, asks the audio code to start the
 * song and updates the bottom of Files. You can keep browsing or press R
 * twice to reach Now Playing through Settings. During playback, leaving
 * an open folder, album or mix idle also returns you there. Both roots stay open.
 *
 * How can both happen at once? The PSP shares its time between
 * several sequences of instructions called threads. Main reads buttons and
 * draws the screens. A Playlist menu temporarily owns every key and
 * keeps the list visible while a confirmed edit runs on the file worker.
 * The PSP keyboard adds its letters just before we show the finished frame.
 * The audio thread feeds sound to the speakers. A third
 * thread offers cached albums, checks for changes and then prepares
 * covers. You can still open a folder or choose a song during the scan. Main checks for their answers
 * on each trip through the loop.
 *
 * Before drawing, language_init fills the shared labels. Choosing
 * Español updates the next frame. Main saves a changed choice on exit.
 * To follow a button, read update_current_screen(). To see when a change
 * becomes visible, follow redraw from the top of main() to
 * framebuffer_swap_buffers() near the bottom.
 * With HOLD on, main still checks for the next song and can ask the
 * switch guard for volume and mute taps while the screen is dark. Only
 * drawing goes quiet after the last black frame. Unlock draws the
 * current title and clock even if several songs passed in the dark.
 * Actual PSP sleep is a different event. Before handling buttons or
 * decoder replies, service_sleep() keeps the selected row in RAM.
 * The MP3 worker closes its file and waits with the decoder intact.
 * After wake, it releases that decoder before a fresh start at zero.
 */
#include "state/language.h"
#include <pspkernel.h>
#include <string.h>
#include <pspctrl.h>
#include <pspdisplay.h>
#include <psppower.h>
#include "audio/folder_queue.h"
#include "files/file_worker.h"
#include "audio/cover.h"
#include "input/controls.h"
#include "audio/mp3_player.h"
#include "audio/pcm_reader.h"

#include "lib/graphics/framebuffer.h"
#include "lib/psp_status.h"
#include "lib/init_subsystems/psp_callbacks.h"
#include "screens/file_browser_screen.h"
#include "screens/playlist_menu.h"
#include "files/collections.h"
#include "screens/now_playing.h"
#include "screens/tab_bar.h"
#include "screens/settings_screen.h"
#include "state/app_state.h"
#include "state/settings.h"
#include "state/session.h"

/* The PSP development kit turns this line into a label inside the
 * executable. PSPLink uses "psplayer" to find our running program. The
 * final two numbers are the major and minor parts of version 0.2. */
PSP_MODULE_INFO("psplayer", 0, 0, 2);

/* Reserve at most 4 MiB for the player's own malloc calls, including
 * the 469 KiB of backgrounds that must survive between frames. Leaving
 * the rest to the PSP lets a FLAC decoder and a temporary JPEG reader
 * coexist. Neither module takes its private heap from this block. */
PSP_HEAP_SIZE_KB(4096);

/**
 * @brief Close the current song for system sleep and reopen it once on wake.
 *
 * If Kaizin was playing at 00:25, keep its selected row and cover.
 * Release its file before sleep. On wake finish closing the old worker
 * before playing Kaizin from 00:00. A paused track stays silent at zero
 * until Play. An idle player or a failed open never starts by itself.
 *
 * @param[out] redraw Set main's pending frame request after waking.
 * @return 1 to wait another turn for the system, 0 for normal processing.
 */
static int service_sleep(int *redraw) {
	/* Only the main thread uses these values. Zero means there is no
	 * interrupted session. A duplicate notice must preserve the original intent. */
	static int waiting;
	static int play_again;
	static unsigned int began; /* Start of the current wait, in microseconds. */
	static unsigned int wake; /* Wake stages seen since the last sleep notice. */
	unsigned int events = psp_take_power_events();
	/* The usual path needs no clock query or audio operation. */
	if (!waiting && !(events & PLAYER_SLEEP)) return 0;

	/* Remember whether sound should return before asking the worker
	 * to stop. A second notice must leave this decision alone. */
	if (!waiting) {
		PlaybackState state = mp3_state();
		play_again = state == PLAYBACK_PLAYING || state == PLAYBACK_LOADING;
		/* Paused also has an open file. Close it too, but leave the
		 * queue ready for Play after wake without making sound. */
		if (play_again || state == PLAYBACK_PAUSED) {
			mp3_prepare_sleep();
		}
		waiting = 1;
	}
	/* A switch press and the actual suspend can arrive separately.
	 * Answer both, keeping the original selection. A second sleep while
	 * storage is settling cancels any earlier permission to restart. */
	if (events & PLAYER_SLEEP) {
		wake = 0;
		began = sceKernelGetSystemTimeLow();
		psp_sleep_prepared();
	}
	/* Start the storage wait on the first wake signal. If completion
	 * comes 700 ms later, storage has already had the initial 500 ms.
	 * A duplicate notice must not push the deadline farther away. */
	unsigned int now = sceKernelGetSystemTimeLow();
	unsigned int stages = events & (PLAYER_WAKE | PLAYER_WAKE_COMPLETE);
	/* A combined sleep and wake also starts here, after audio cleanup. */
	if (!wake && stages) began = now;
	wake |= stages;

	/* The SDK warns that completion may arrive with a much later event.
	 * Allow a second for an early signal alone. With neither signal keep
	 * the previous 2 s fallback plus 0.5 s for the Memory Stick. */
	unsigned int delay = wake ? 1000000u : 2500000u;
	/* Even a completed wake gets at least half a second from first notice. */
	if (wake & PLAYER_WAKE_COMPLETE) delay = 500000u;
	/* Unsigned subtraction measures elapsed microseconds even across a
	 * clock wrap. Yield for 20 ms, then let main check for exit or a new
	 * power message before spending more time here. */
	if (now - began < delay) {
		sceKernelDelayThread(20000);
		return 1;
	}
	/* Ignore any more wake notices until a fresh sleep starts a cycle. */
	waiting = 0;
	/* Even if firmware skipped the wake notices, the next POWER press
	 * now belongs to a new song shutdown and may need its own lock. */
	psp_sleep_finished();
	/* Release any waiting MP3 worker, including one paused before sleep.
	 * A slow close retains ownership until mp3_update can collect it. */
	mp3_shutdown();
	/* A failed open leaves the selection available for a manual retry.
	 * Keep a paused song silent and never start audio on the way out. */
	if (play_again && !psp_exit_requested()) folder_queue_play();
	/* Time spent asleep does not count as reading a folder. Restart
	 * the selected delay and remove any shade left from before sleep. */
	app_state_idle(1, sceKernelGetSystemTimeLow());
	/* The screen may have lost its picture. Redraw even a paused tab. */
	*redraw = 1;
	return 0;
}

/**
 * @brief Give one turn of input to the screen that was open when it arrived.
 *
 * Press R in Browse to open Settings. Even if Cross is down too,
 * the highlighted song must stay silent. The input reader remembers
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
	/* Sony reads the controller while typing. Give its dialog a new
	 * frame even if the player would have to wait for a button sample.
	 * The menu consumes the first reading after the keyboard closes. */
	if (playlist_menu_typing()) {
		*redraw = 1;
		return 1;
	}
	/* Actions, activity and HOLD all come from this one reading. */
	InputSample input;
	/* A failed read cannot establish idleness. Wait for a good sample. */
	if (!controls_read(&input, playlist_menu_active())) return 1;

	/* The switch belongs to all tabs. Skip the clock read during normal
	 * use. A confirmed release also comes here to cancel the timer. */
	if (input.hold || app_state.hold != HOLD_OPEN) {
		/* Share one microsecond reading between the screen and sound keys. */
		unsigned int now = sceKernelGetSystemTimeLow();
		HoldPhase next = controls_hold_phase(app_state.hold, input.hold, now);
		/* Keep listening after the screen goes black. A new lock first
		 * discards any key held over from ordinary unlocked operation. */
		if (input.hold) psp_status_hold_sound(app_state.hold == HOLD_OPEN, now);
		/* Even a paused tab needs one fresh picture on lock or unlock. */
		if (next != app_state.hold) *redraw = 1;
		app_state.hold = next;
		/* Nothing is visible. Leave device labels until we wake up. */
		if (next == HOLD_DARK) return 1;
	}

	/* A single number can contain several actions, one per bit. */
	unsigned int actions = input.actions;
	/* A menu consumes the entire reading. In particular SELECT belongs
	 * to the keyboard while typing and L cannot switch the tab behind
	 * a deletion prompt. Restart the idle delay on every modal turn. */
	if (playlist_menu_active()) {
		app_state_idle(1, sceKernelGetSystemTimeLow());
		/* The menu captured its row at START. A quiet turn may now
		 * release the opening key or deliver the finished text. */
		if (playlist_menu_update(actions, 0, input.active)) *redraw = 1;
		return 1;
	}
	/* Allow exit even before the first screen is ready. */
	if (actions & ACTION_EXIT) return 0;
	/* We still read the controller above so holding Cross through startup
	 * cannot accidentally start the demo when it appears. */
	if (preparing) return 1;

	/* Only a timed tab or the last part of a fade needs a clock read.
	 * A held key, its release or an incomplete listing gives the user
	 * the full delay once the screen is available. */
	if (app_state.fade_alpha || (app_state.return_seconds &&
	    (app_state.active_screen == FILE_BROWSER || app_state.active_screen == PLAYLIST))) {
		/* At a root, keep resetting the clock even if a song plays.
		 * Once the fade has switched tabs, allow Now Playing to finish
		 * appearing without asking about the list we just left. */
		int busy = input.active || (app_state.active_screen != AUDIO_PLAYER &&
		                            !file_browser_idle_allowed());
		/* Run before dispatch. A press cancels the shade on the tab
		 * that received it, including one that has no action bound. */
		if (app_state_idle(busy, sceKernelGetSystemTimeLow())) *redraw = 1;
	}

	/* The enum follows the labels from left to right. Adding three
	 * positions on a four-tab bar is the same as going left once.
	 * Taking the remainder wraps Settings + R back to Now Playing. */
	if (actions & (ACTION_TAB_LEFT | ACTION_TAB_RIGHT)) {
		unsigned int step = actions == ACTION_TAB_LEFT ? SCREEN_COUNT - 1 : 1;
		app_state.active_screen = (app_state.active_screen + step) % SCREEN_COUNT;
		/* Keep an existing cursor. A demo can reach Browse without
		 * having scanned any music folders yet. */
		if (app_state.active_screen == FILE_BROWSER) file_browser_resume();
		*redraw = 1;
		/* Finish here so the new screen never acts on the same press. */
		return 1;
	}

	/* Now Playing owns the device indicators as well as its commands. */
	if (app_state.active_screen == AUDIO_PLAYER) {
		/* HOLD and the headphone jack can change on a turn with no action.
		 * Set the flag through main's pointer so its next draw includes them. */
		if (now_playing_poll(input.hold)) *redraw = 1;
		/* A change in volume must never swallow a simultaneous command.
		 * Skip the handler only when there is nothing to do. */
		/* The player and the top Playlist shortcut both address the RAM
		 * queue. Pass -1 so START never targets a saved file by accident. */
		if (actions & ACTION_CONTEXT) {
			/* An empty player has no order to shuffle or repeat. */
			if (folder_queue_current() && playlist_menu_update(actions, -1, 1)) *redraw = 1;
		} else if (actions && now_playing_update(actions)) {
			/* Transport commands reach the player only outside a menu. */
			*redraw = 1;
		}
		/* Finish here so a Play action cannot also pause in the browser. */
		return 1;
	}

	/* Settings borrows Browse's pictures, but the cursor belongs to
	 * its own menu. Confirm here must never start a song underneath. */
	if (app_state.active_screen == SETTINGS) {
		/* A boundary or disabled category needs no new frame. */
		if (actions && settings_screen_update(actions)) *redraw = 1;
		/* Keep playing while the listener considers a different delay. */
		return 1;
	}

	/* Both list tabs share their playback controls. Idle polls need no action. */
	if (!actions) return 1;

	/* In Browse, Pause affects an existing song only. It can
	 * arrive together with another command, such as moving down a row. */
	if (actions & ACTION_PLAY_PAUSE) mp3_toggle_pause();
	/* Browse owns all four directions. Only Now Playing can request a
	 * track change. Triangle still stops the song while looking around. */
	if (actions & ACTION_STOP) {
		mp3_stop();
	}

	/* Now Playing returned above. Only a visible change in Browse, such
	 * as moving to another row, needs a frame here. */
	if (file_browser_screen_update(actions)) *redraw = 1;
	/* Navigation and playback both leave the app running. */
	return 1;
}

/**
 * @brief Show Scan during discovery, then Art while preparing a picture.
 *
 * Main calls this after drawing the whole screen. Otherwise a row or
 * background could paint over the dots. The next ordinary frame erases
 * the previous phase, including the last dots when conversion ends.
 * No image, timer or separate notification buffer is needed.
 */
static void render_art_status(void) {
	/* Main sampled the worker once for this entire frame. */
	unsigned int phase = app_state.art_phase;
	/* Zero means idle. Leave the freshly painted footer untouched. */
	if (!phase) return;

	/* Browse, Playlist and Settings have a row of keys. Scan or Art shares the line above
	 * them with the clock. On the other screens the gap before
	 * SELECT leaves room in the bottom row itself.
	 *
	 *             352       365 370     398       x (end excluded)
	 * Lists  224   [ dots   )    [ Scan )    clock at x = 416
	 * Others 255   [ dots   )    [ Scan )    SELECT centered at 417
	 *
	 * Each dot starts at an offset inside a 13 by 13 pixel square.
	 * Starting at its top, follow the rim clockwise in eight steps. */
	int list = app_state.active_screen != AUDIO_PLAYER;
	int top = list ? 224 : 255;
	static const unsigned char dots[8][2] = {
		{5,0}, {9,1}, {10,5}, {9,9}, {5,10}, {1,9}, {0,5}, {1,1}
	};
	unsigned int accent = theme_colors[COLOR_BROWSE_ACCENT];
	/* Draw a three-pixel square followed by two smaller ones. For
	 * phase 1 the remainder after dividing by 8 gives 0, 7 and 6.
	 * Adding 7 keeps the unsigned index positive before division. */
	for (unsigned int i = 0; i < 3; ++i) {
		unsigned int index = (phase + 7 - i) % 8;
		framebuffer_fill_rect(352 + dots[index][0], top + dots[index][1],
		                      3 - i, 3 - i, accent);
	}
	/* The library and artwork jobs run in order. Both use the same
	 * four-cell slot [370,398) before SELECT. No second texture is needed. */
	const char *label = file_worker_indexing() ? ui.scan : ui.art;
	framebuffer_text(370, top + 2, label, theme_colors[COLOR_BROWSE_INK]);
}

/**
 * @brief Draw the screen that main chose for this frame.
 *
 * Try opening Playlist while a song plays. The shared header moves its
 * underline and the collection list replaces the large cover. The audio
 * worker still owns the same song until a song row is confirmed.
 */
static void render_current_screen(void) {
	/* The system uses white letters and translucent keys. Replace
	 * the entire list with dark blue-gray (#172839 in RGB, written
	 * as alpha, blue, green, red here). The visible area alone is
	 * cleared, so both hidden icon sheets survive the keyboard.
	 *
	 *    x = 0                 480         512
	 *        [ keyboard area   ][ padding   ]   y = 0 through 271
	 *
	 * Skip the tab and footer entirely. The native keyboard draws
	 * last, just before the swap, even while opening or closing. */
	if (playlist_menu_typing()) {
		framebuffer_clear(0xff392817);
		return;
	}
	/* Use the same screen choice that handled the buttons this turn. */
	if (app_state.active_screen == AUDIO_PLAYER) {
		now_playing_render();
	} else if (app_state.active_screen == SETTINGS) {
		/* A category list draws independently of any pending folder scan. */
		settings_screen_render();
	} else {
		/* Playlist and Browse share the song rows and use separate cursors. */
		file_browser_screen_render();
	}
	/* Even an empty player needs to show progress at the bottom. */
	render_art_status();
	/* Dim the entire tab, including its footer, behind a visible menu. */
	playlist_menu_render();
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
	/* is_running starts at 1. Exit changes it to 0. The PSP can also ask us
	 * to quit through a separate function, called a callback. */
	int is_running = 1;

	/* Listen for system exit requests even while startup is in progress. */
	psp_setup_callbacks();
	/* Remember where the game lives before passing work to threads
	 * without a starting directory. FLAC code stays on disk for now. */
	pcm_init();
	/* Resolve the real volume reader once while main still knows the
	 * application directory. No album or decoder needs to be open. */
	psp_status_init();
	/* Zero uses the PSP's usual controller timing. Screens receive
	 * actions derived from buttons and the D-pad. Digital mode leaves out
	 * the stick coordinates that no control uses. */
	sceCtrlSetSamplingCycle(0);
	sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
	/* Install both button maps before any screen asks for a prompt.
	 * Only new presses use them. The HOLD latch remains a system bit. */
	controls_load();

	/* All screens share the same resources. Initialization prepares
	 * the font and loads Classic once before any screen draws.
	 *
	 *    Main RAM                         VRAM
	 *    32 KiB font                      A and B, 272 KiB each
	 *    32 KiB command list              including two margin sheets
	 *    16 KiB buttons ──── upload ────→ margin A, then free RAM copy
	 *    16 KiB symbols ──── upload ────→ margin B, then free RAM copy
	 *    16 KiB formats ──── upload ────→ after page B, then free RAM copy
	 *    Menu 128 KiB ────── upload ────→ after badges, then free RAM copy
	 *    Browse 152 KiB ──── when shown → shared page A, 256 KiB
	 *    Player 317 KiB ──── when shown → same A and page B, 64 KiB
	 *    Keep both sources and 40 bytes of colors until shutdown.
	 *
	 * Missing icons leave short key labels. The player still opens. */
	framebuffer_init();
	initSettingsState();
	/* System follows the PSP unless a previous exit saved an override.
	 * Load all labels before the first frame, including missing icons. */
	language_init();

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
		 *    saved album scan → saved song details → Now Playing
		 *         ↓ missing or stale
		 *    empty Now Playing, music root prepared for Browse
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
				} else if (reply->opened) {
					/* The standalone demo keeps its own silent launch path. */
					folder_queue_prepare_demo(&reply->track);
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
			framebuffer_swap_buffers(NULL);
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
			/* Save only a song whose audio worker confirmed playback. */
			session_remember();
		}
		/* A natural end normally advances to the next song. A manual
		 * Stop, a failed decoder and Right on the last row never enter
		 * this branch. Each keeps the selection available to retry. */
		if (status == PLAYBACK_FINISHED) {
			/* At 8 of 8 repeat can request 8 or 1. Otherwise the worker has
			 * released the channel with no successor. Return to Ready,
			 * clear the shortcut and retire the bookmark in RAM only. */
			if (!folder_queue_skip(1)) {
				mp3_stop();
				folder_queue_clear();
				file_browser_queue_ended();
				session_remember();
			}
			/* Draw either the successor or the empty player this frame. */
			status = mp3_state();
			redraw = 1;
		}

		/* Apply file results after selection changes. A newer request
		 * invalidates old work before it can reach the visible state. */
		/* Accept a cached list or its replacement before handing the
		 * worker another job. A hidden tab will draw it on the next visit. */
		if (file_browser_refresh() && app_state.active_screen == PLAYLIST) redraw = 1;
		const FileResult *files = file_worker_poll();
		/* Only a finished edit can add or release a playlist name. */
		if (files && files->edit) {
			file_browser_edit_done(files->edit);
			redraw = 1;
		} else if (files && files->tile_only) {
			/* Only Playlist displays these small squares. */
			if (app_state.active_screen == PLAYLIST) redraw = 1;
		} else if (files && files->art_only) {
			/* A late conversion can replace a visible cover only while
			 * a song is selected. Keep the empty player free of old art. */
			if (app_state.queue.count) app_state.track.cover = files->track.cover;
			/* Browse has no cover to refresh. */
			if (app_state.active_screen == AUDIO_PLAYER) redraw = 1;
		} else if (files && files->folder) {
			/* Only a new listing chooses a row. While the reader checks
			 * speeds the listener may already have scrolled to song 9. */
			if (!files->badges_only) file_browser_accept(files->folder, 0);
			/* Remember the listing while away from Files, but redraw it
			 * only when its rows are visible. */
			ActiveScreen tab = files->folder->kind == BROWSE_FOLDER ? FILE_BROWSER : PLAYLIST;
			/* A late answer cannot move the listener back to another tab. */
			if (app_state.active_screen == tab) redraw = 1;
		} else if (files && app_state.queue.count) {
			/* A short last song can end before its labels arrive.
			 * Accept the answer only while there is still a selection. */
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

		/* Sample the worker once per turn. A change back to zero erases
		 * the dots. The normal HOLD check below still keeps the LCD dark. */
		/* A directory has no known total until it closes. Move one dot
		 * every eighth of a second, just as during artwork conversion.
		 * The remainder gives 0..7. Adding one leaves zero for idle. */
		unsigned int phase = file_worker_indexing() ?
		    1 + (sceKernelGetSystemTimeLow() / 125000u) % 8 : cover_spinner();
		/* Skip duplicate samples of the same dot to save a full frame. */
		if (phase != app_state.art_phase) {
			app_state.art_phase = phase;
			redraw = 1;
		}
		/* Zero keeps invisible timer ticks from triggering a redraw. */
		unsigned int elapsed = 0;
		/* Browse hides the clock while idle or in error. Now Playing
		 * also shows progress when paused. */
		if (app_state.active_screen == AUDIO_PLAYER ||
		    (status != PLAYBACK_IDLE && status != PLAYBACK_ERROR)) {
			/* The worker clock already returns zero for idle and failed songs. */
			elapsed = mp3_seconds();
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
			/* Both lists show the same clock. Settings has no timer. */
			if (app_state.active_screen != SETTINGS) redraw = 1;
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
			/* Both effects use one GPU rectangle over the 480 × 272
			 * visible pixels. HOLD takes priority. Moving 112 left by
			 * 24 bits gives 0x70000000, black at 112/255 opacity.
			 * The firmware retains control of the physical backlight. */
			unsigned int alpha = app_state.hold == HOLD_DIM ? 112u : app_state.fade_alpha;
			/* At full brightness skip the extra drawing operation. */
			if (alpha) {
				framebuffer_fill_rect(0, 0, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT, alpha << 24);
			}
			framebuffer_swap_buffers(playlist_menu_overlay);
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
	/* No screen will poll the meter after this point. Stop its user
	 * module before releasing the reader that answers its calls. */
	psp_status_shutdown();
	/* The selected song and clock survive worker cleanup. This is
	 * the only save in a run, including an exit requested by the PSP. */
	session_save();
	/* The timer file is independent of the song. A write failure
	 * cannot keep the user from closing the player. */
	settings_save_display();
	/* Opening Playback never writes to the card. Commit its choice
	 * even if the listener left Now Playing empty for this session. */
	settings_save_playback();
	/* Keep switch preferences separate from the current queue. */
	settings_save_hold();
	/* Even without a selected song, keep an explicit language change. */
	language_save();
	/* Finish the last drawing commands before returning to the system. */
	framebuffer_shutdown();
	sceKernelExitGame();
	/* Normal completion if the system exit call returns to us. */
	return 0;
}
