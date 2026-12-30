/**
 * @file main.c
 * @brief Decide what the player should do next and what the listener should
 *        see.
 *
 * Check Classic before applying an optional theme preference. When
 * Settings requests another folder, keep drawing this one until the file
 * thread hands back eight complete pages. Change all of them before the
 * next draw so the list and its text always come from the same folder.
 * A missing English dictionary, Classic theme or required module
 * opens an exit-only repair screen. An incomplete installation never
 * restores or saves a queue, so copying the missing file back is enough
 * to try the same bookmark again.
 *
 * At launch controls_load() reads the editable button file once.
 * Settings swaps bindings in RAM. Exit saves only a changed map.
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
 * During startup the switch guard covers setup through the first
 * usable frame and for half a second afterward. Controls need no wait.
 * Actual PSP sleep is a different event. Before handling buttons or
 * decoder replies, service_sleep() keeps the selected row in RAM.
 * The power callback has already asked audio to close. Main waits for
 * that work and any current file job before requesting deferred sleep. Only a song that was playing
 * or loading reopens at its saved second. Pause keeps that time silently.
 */
#include "state/language.h"
#include "lib/package.h"
#include "lib/graphics/theme_cache.h"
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
 * final two numbers are the major and minor parts of version 0.3. */
PSP_MODULE_INFO("psplayer", 0, 0, 3);

/* Reserve at most 4 MiB for the player's own malloc calls, including
 * the 469 KiB of backgrounds that must survive between frames. Leaving
 * the rest to the PSP lets a FLAC decoder and a temporary JPEG reader
 * coexist. Neither module takes its private heap from this block. */
PSP_HEAP_SIZE_KB(4096);

/**
 * @brief Close the current song for system sleep and reopen it once on wake.
 *
 * If Kaizin was playing at 00:25, keep its selected row and cover.
 * Close the file and decoder before sleep. If the worker took too long,
 * try collecting it again after wake. A paused track stays silent at 00:25
 * until Play. An idle player or a failed open never starts by itself.
 *
 * @param[out] redraw Set main's pending frame request after waking.
 * @return 1 to wait another turn for the system, 0 for normal processing.
 */
static int service_sleep(int *redraw) {
	/* Only the main thread uses these values. Zero means there is no
	 * interrupted session. A duplicate notice must preserve the original intent. */
	static int waiting;
	static PlaybackState before; /* Playing resumes, Paused waits for Play. */
	static unsigned int second; /* A RAM bookmark for this sleep cycle only. */
	static unsigned int began; /* Start of the current wait, in microseconds. */
	static unsigned int wake; /* Wake stages seen since the last sleep notice. */
	unsigned int events = psp_take_power_events();
	/* The usual path needs no clock query or audio operation. */
	if (!waiting && !(events & PLAYER_SLEEP)) return 0;

	/* Remember whether sound should return before asking the worker
	 * to stop. A second notice must leave this decision alone. */
	if (!waiting) {
		/* Shutdown will change the status and hide the clock. Copy both
		 * first so a pause at 00:25 survives without writing to the card. */
		before = mp3_state();
		second = mp3_seconds();
		/* Remember this choice just once. A second notification after
		 * stopping audio would otherwise replace Playing with Idle. */
		waiting = 1;
	}
	/* A switch press and the actual suspend can arrive separately.
	 * Answer both, keeping the original selection. A second sleep while
	 * storage is settling cancels any earlier permission to restart. */
	if (events & PLAYER_SLEEP) {
		wake = 0;
		/* The previous frame already finished its GPU commands at swap.
		 * Main now submits no new drawing or file jobs. Join even when
		 * Ready is visible because Stop can still be closing the file.
		 * Wait for file work even if audio is slow. A combined wake
		 * cancels the explicit request. */
		int audio_ready = mp3_shutdown();
		int files_ready = file_worker_prepare_sleep();
		psp_sleep_prepared(audio_ready && files_ready && events == PLAYER_SLEEP);
		/* If no wake notice arrives, give storage the full recovery
		 * interval. Time spent closing audio or inside the suspend
		 * request cannot count as time waiting for the card to return. */
		began = sceKernelGetSystemTimeLow();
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
	/* Retry cleanup if the pre-sleep wait expired during a driver call.
	 * A slow close retains ownership until mp3_update can collect it. */
	mp3_shutdown();
	/* A failed open leaves the selection available for a manual retry.
	 * Keep a paused song silent and never start audio on the way out. */
	if (!psp_exit_requested()) mp3_wake(before, second);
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
		/* A confirmed Exit and the PSP HOME callback share the same
		 * flag. Leave before drawing another frame in either case. */
		return !psp_exit_requested();
	}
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
		/* A return visit should show the live controls without the bold
		 * edits or confirmation from the previous visit. */
		if (app_state.active_screen == SETTINGS) settings_screen_reset_feedback();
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
			if (playlist_menu_update(actions, -1, 1)) *redraw = 1;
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
		if (actions & ACTION_CONTEXT) {
			/* Settings has no song under its cursor. Offer Exit alone. */
			*redraw = playlist_menu_update(actions, MENU_NO_ITEM, 1);
		} else if (actions && settings_screen_update(actions)) {
			/* A category change or an Exit confirmation needs a frame. */
			*redraw = 1;
		}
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
	/* An empty directory has no song actions. START still lets the
	 * listener leave, even on a missing or unreadable Memory Stick. */
	if ((actions & ACTION_CONTEXT) && !playlist_menu_active())
		*redraw = playlist_menu_update(actions, MENU_NO_ITEM, 1);
	/* Navigation and playback both leave the app running. */
	return 1;
}

/**
 * @brief Show Scan during discovery, then Art while preparing a picture.
 *
 * Main calls this after drawing the whole screen. Otherwise a row or
 * background could paint over the dots. The next ordinary frame erases
 * the previous phase, including the last dots when conversion ends.
 * The menu sheet also holds the two spinner strips, so switching tabs
 * never starts a file read. A missing sheet leaves the label visible.
 */
static void render_art_status(void) {
	/* Main sampled the worker once for this entire frame. */
	unsigned int phase = app_state.art_phase;
	/* Zero means idle. Leave the freshly painted footer untouched. */
	if (!phase) return;

	/* Browse, Playlist and Settings have a row of keys. Scan or Art shares the line above
	 * them with the clock. On the other screens the gap before
	 * START leaves room in the bottom row itself.
	 *
	 *             352       365 370     398       x (end excluded)
	 * Lists  224   [ dots   )    [ Scan )    clock at x = 416
	 * Others 255   [ dots   )    [ Scan )    START centered at 417
	 *
	 * Each footer has eight 13 × 13 frames in a single horizontal PNG.
	 * Phase 1 starts at column 0, phase 8 starts at 91 and phase 9
	 * wraps to zero. Subtract one only after ruling out idle above. */
	int list = app_state.active_screen != AUDIO_PLAYER;
	int top = list ? 224 : 255;
	ThemeBackground image = list ? BACKGROUND_LIST_SPINNER : BACKGROUND_PLAYER_SPINNER;
	int offset = ((phase - 1) % 8) * 13;
	framebuffer_strip(image, 352, top, offset, 13);
	/* The library and artwork jobs run in order. Both use the same
	 * four-cell slot [370,398) before START. No second texture is needed. */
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
 * @brief Find the first essential file that prevents an ordinary launch.
 *
 * A Spanish listener still needs a complete default English dictionary.
 * Check it and Classic before the worker can use a cached library or
 * artwork. A PRX for a format the current album never uses is required
 * too. Leave the slower content checks to the loader and file worker.
 *
 * @param picture Main's 96-byte path buffer for a missing PNG.
 * @return A permanent path, the borrowed picture buffer, or NULL if ready.
 */
static const char *installation_problem(char picture[96]) {
	/* Built-in text can explain a missing external dictionary. */
	if (!language_check(0)) return "language/dictionary/en.ini";
	const char *definition = settings_check(DEFAULT_ACTIVE_THEME);
	/* With the whole theme absent, name its definition first. */
	if (definition) return definition;
	const char *missing = package_required();
	/* A cached sheet must never hide a missing shipped copy or PRX. */
	if (missing) return missing;
	/* The original PNGs let the listener rebuild this theme later. */
	return theme_sources_present(picture) ? NULL : picture;
}

/**
 * @brief Show the file to repair and accept only Exit.
 *
 * The listener might have lost the entire theme folder. Reuse the
 * ordinary menu strips when available. Built-in colors and letters
 * still work when even the exit icon is missing. Keep the same frame
 * on the LCD until exit or a wake notification calls for a fresh draw.
 *
 * @param path Borrowed installation name kept alive by main until exit.
 */
static void require_repair(const char *path) {
	int redraw = 1; /* The first frame must appear before any input. */
	/* Ignore tabs, Play and START. Only Confirm or Sony's
	 * system exit ends this loop. No music worker exists yet. */
	while (!psp_exit_requested()) {
		/* Sleep may interrupt even this screen. Wait for storage to return. */
		if (service_sleep(&redraw)) continue;
		/* One GPU submission is enough while the message stays still. */
		if (redraw) {
			/* Classic's menu is 328 pixels across, centered on the LCD.
			 * x [76,404)  y [60,88)   heading
			 *               [88,184)  two filename rows and two instructions
			 *               [184,212) Exit only */
			framebuffer_begin_frame();
			const unsigned ink = theme_colors[COLOR_BROWSE_INK];
			framebuffer_clear(ink);
			/* Reuse the context menu page when it is available. */
			if (framebuffer_background(BACKGROUND_MENU_HEADER, 76, 60)) {
				/* Each strip adds 24 rows. Stop at the top of the footer. */
				for (int y = 88; y < 184; y += 24)
					framebuffer_background(BACKGROUND_MENU_DETAIL, 76, y);
				framebuffer_background(BACKGROUND_MENU_FOOTER, 76, 184);
			} else {
				/* Without Classic, draw the panel and rule from built-in colors. */
				framebuffer_fill_rect(76, 60, 328, 152, theme_colors[COLOR_PLAYER_EMPTY]);
				framebuffer_fill_rect(76, 60, 328, 2, theme_colors[COLOR_BROWSE_ACCENT]);
			}
			framebuffer_text(86, 70, ui.install_title, ink);
			/* 44 letters x 7 pixels fit between the ten-pixel margins.
			 * A long PNG path continues on the second line in full. */
			char line[45];
			size_t split = strlen(path);
			/* Keep now_playing_header.png together below its folder.
			 * Future paths without a suitable slash split at column 44. */
			if (split > 44) {
				const char *slash = strrchr(path, '/');
				split = slash && slash - path < 44 ? (size_t)(slash - path) + 1 : 44;
			}
			memcpy(line, path, split);
			line[split] = 0;
			framebuffer_text(86, 96, line, theme_colors[COLOR_BROWSE_ACCENT]);
			/* Short paths leave the second row clear. */
			if (path[split]) framebuffer_text(86, 120, path + split, theme_colors[COLOR_BROWSE_ACCENT]);
			framebuffer_text(86, 144, ui.install_copy, ink);
			framebuffer_text(86, 168, ui.install_restart, ink);
			framebuffer_button(NAV_CONFIRM, 103, 198);
			framebuffer_text(127, 194, ui.exit, ink);
			framebuffer_swap_buffers(NULL);
			psp_status_guard(0, GUARD_INTERACTIVE);
			redraw = 0;
		}
		InputSample input; /* Navigation bindings match the visible prompt. */
		/* An unavailable sample grants no permission to exit. */
		if (controls_read(&input, 1) && (input.actions & ACTION_CONFIRM)) break;
		sceDisplayWaitVblankStart(); /* Yield instead of polling continuously. */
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
	/* is_running starts at 1. Exit changes it to 0. The PSP can also ask us
	 * to quit through a separate function, called a callback. */
	int is_running = 1;

	/* The PSP can deliver a locked press at unlock. Keep the lock
	 * only while connecting the callback and the guard that can ignore
	 * that press. A low or unknown battery must stay free to sleep. */
	int launch_lock = scePowerIsLowBattery() == 0 && scePowerLock(0) == 0;
	/* Read the small verification table before the first service asks
	 * for a PRX. Only the worker will write it after the startup scan. */
	package_begin();
	/* Connect the guard before starting the thread that reports POWER.
	 * An early switch message must never reach a half-loaded adapter. */
	psp_status_init();
	psp_setup_callbacks();
	/* Release our own lock even if the module was missing. Never ask
	 * the PSP to release another service's lock after a failed call. */
	if (launch_lock) scePowerUnlock(0);
	/* Remember the app folder before starting the workers. The startup
	 * guard now covers this, the display, settings and session restore. */
	pcm_init();
	int launching = 1; /* Clear once after the first usable frame. */
	/* Zero uses the PSP's usual controller timing. Screens receive
	 * actions derived from buttons and the D-pad. Digital mode leaves out
	 * the stick coordinates that no control uses. */
	sceCtrlSetSamplingCycle(0);
	sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
	/* Install both button maps before any screen asks for a prompt.
	 * Only new presses use them. The HOLD latch remains a system bit. */
	controls_load();

	/* Check mandatory Classic before reading any theme preference.
	 * The repair screen can therefore never depend on Dark Mode. */
	char picture[96]; /* Kept alive while the repair screen borrows a name. */
	const char *problem = installation_problem(picture);
	/* A broken installation must not create settings or change the bookmark.
	 * Choose one complete design before uploading the first pixel. */
	if (!problem) {
		initSettingsState();
		theme_cache_select();
	}

	/* All screens share the same resources. Initialization prepares
	 * the font and loads one theme before any screen draws.
	 *
	 *    Main RAM                         VRAM
	 *    128 KiB shared font atlas        A and B, 272 KiB each
	 *    32 KiB command list              including two margin sheets
	 *    16 KiB buttons ──── upload ────→ margin A, then free RAM copy
	 *    16 KiB symbols ──── upload ────→ margin B, then free RAM copy
	 *    16 KiB formats ──── upload ────→ after page B, then free RAM copy
	 *    Menu 128 KiB ────── upload ────→ after badges, then free RAM copy
	 *    Browse 152 KiB ──── when shown → shared page A, 256 KiB
	 *    Player 317 KiB ──── when shown → same A and page B, 64 KiB
	 *    Keep both sources and 56 bytes of colors until shutdown.
	 *
	 * Short key labels keep Exit readable even without Classic. */
	framebuffer_init();
	/* System follows the PSP unless a previous exit saved an override.
	 * Load all labels before the first frame, including missing icons. */
	language_init();
	/* A partial install must not start the worker or save an empty queue
	 * over a real bookmark. Only graphics and system services need cleanup. */
	if (problem) {
		require_repair(problem);
		psp_status_shutdown();
		framebuffer_shutdown();
		sceKernelExitGame();
		return 0; /* A test wrapper may return instead of leaving the process. */
	}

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
		 * Keep polling once per turn so HOME works during a slow scan. */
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
		 * variable directly. Its separate return value tells us whether the listener
		 * confirmed Exit. */
		/* Keep the old phase for this turn so the screen goes black once,
		 * even if the next hour of music changes the clock 3,600 times. */
		HoldPhase previous = app_state.hold;
		is_running = update_current_screen(&redraw, preparing);
		/* HOME also works while we check for the demo. Break goes to
		 * the cleanup calls after the loop, skipping the rest of this turn. */
		if (!is_running || psp_exit_requested()) break;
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
		 * We can check HOME again without trying to draw a screen too early. */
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
		/* No file reply is needed to report a missing dictionary. If the
		 * warning just appeared or cleared, refresh even a paused menu. */
		int had_warning = file_worker_problem() != NULL;
		const FileResult *files = file_worker_poll();
		/* A hidden Settings tab will already draw on the next visit. */
		if (app_state.active_screen == SETTINGS && had_warning != (file_worker_problem() != NULL))
			redraw = 1;
		/* The last swap finished before this poll. Main can now replace
		 * a theme page without racing the GPU or changing the song. */
		if (files && files->design) {
			/* Nothing draws between these uploads. On failure the worker
			 * already freed its copies and the old display remains intact. */
			if (files->design > 0) {
				/* Visit each sheet once. The installer keeps tab images in
				 * RAM and frees the icon buffers after copying into VRAM. */
				for (int i = 0; i < THEME_COUNT; ++i)
					framebuffer_install_theme(i, files->pages[i]);
			}
			psp_status_guard(0, GUARD_ART_READY); /* Include the last upload in the guard. */
			settings_screen_theme_done(files->design > 0);
			redraw = 1;
		} else if (files && files->theme_data) {
			/* Ordinary cache work can still replace just one edited sheet. */
			framebuffer_install_theme(files->sheet, files->theme_data);
			redraw = 1;
		} else if (files && files->edit) {
			/* Only a finished edit can add or release a playlist name. */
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
		/* A confirmed rebuild includes short gaps between pictures.
		 * Keep the dots moving across them. The final transition to
		 * zero redraws the result even on a paused Settings screen. */
		unsigned int phase = file_worker_indexing() || file_worker_cache_status() == CACHE_BUSY ?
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
			/* HOLD takes priority and uses the designer's fixed opacity.
			 * For a tab transition keep only the low 24 color bits. The
			 * timer supplies the high byte so a fade can reach full cover
			 * regardless of its color. Neither effect changes the backlight. */
			unsigned int overlay = app_state.hold == HOLD_DIM ? theme_colors[COLOR_HOLD_DIM] :
			                       (theme_colors[COLOR_FADE] & 0x00ffffffu) |
			                       ((unsigned int)app_state.fade_alpha << 24);
			/* An opacity of zero would leave every pixel untouched. */
			if (overlay >> 24) {
				framebuffer_fill_rect(0, 0, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT, overlay);
			}
			framebuffer_swap_buffers(playlist_menu_overlay);
			/* We reached this swap only after the session reply. The
			 * first usable picture starts 500 ms of extra protection.
			 * Later frames must never keep extending that interval. */
			if (launching) {
				psp_status_guard(0, GUARD_INTERACTIVE);
				launching = 0;
			}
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
	/* A preview, failed load or switch back to the original writes nothing. */
	settings_save_theme();
	/* Opening Playback never writes to the card. Commit its choice
	 * even if the listener left Now Playing empty for this session. */
	settings_save_playback();
	/* Keep switch preferences separate from the current queue. */
	settings_save_hold();
	/* Even without a selected song, keep an explicit language change. */
	language_save();
	/* No worker is editing files now. Save all button exchanges together. */
	controls_save();
	/* Finish the last drawing commands before returning to the system. */
	framebuffer_shutdown();
	sceKernelExitGame();
	/* Normal completion if the system exit call returns to us. */
	return 0;
}
