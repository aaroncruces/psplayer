# Function index

Start with an action you recognize. Each link below opens one explanation.
Expand **Read the full function** to see the code alongside it.

### What happens when I press Cross?

1. [Main](../003-now-playing.md#main) asks
   [which actions just arrived](controls.md#controls_read).
   The [button example](../conventions.md#check-an-explanation-by-hand)
   shows why holding Cross cannot press it twice.
2. On **Home**, Cross opens [Files](../002-folder-playback.md#file_browser_open).
   On a **song in Files**, Cross [chooses the row](../002-folder-playback.md#file_browser_screen_update)
   and [remembers its folder](../002-folder-playback.md#folder_queue_start).
   Files stays open. Press a shoulder button to see Now Playing.
3. On the demo's **Ready** screen there is already a song selected.
   [Now Playing](../003-now-playing.md#now_playing_update) asks the queue
   to [play that selection](../003-now-playing.md#folder_queue_play).
4. Both ways of starting a song reach [mp3_play](../playback-review.md#mp3_play).
   It saves the filename. The PSP starts a separate
   [audio thread](../playback-review.md#audio_thread) so you can keep
   using the buttons while the song plays.

### Where do I look next?

| Question | Follow this example |
| --- | --- |
| Why does Next still play my album when I browse elsewhere? | [The two folder lists](../002-folder-playback.md#folder_queue_scan_target) |
| How do MP3 bytes become sound and elapsed seconds? | [One piece of audio](../playback-review.md#output_track) |
| Why does a small picture need a loop that repeats rows? | [A two-row cover](../006-artwork.md#sample_row) |
| How does the PSP draw the letter A? | [The shared image of letters](framebuffer.md#prepare_font) |
| Why does Home draw one picture in two parts? | [Loading the rows](theme.md#themeloadtexture) and [placing them on screen](../playback-review.md#draw_home_image) |
| How can several files see the same current song? | [The one shared state variable](startup.md#shared-application-state) |

For each C function, **Source** opens the `.c` file where the work happens.
**Header** opens the `.h` file explaining how to call it. A dash means
there is no separate declaration in a project header.

- [Player and PSP test code](#player-and-psp-test-code)
- [Desktop tools](#desktop-tools)
- [Automated tests](#automated-tests)

The index covers project-defined named functions, including file-local C
helpers, Python methods and nested functions. Inline callbacks appear inside
their enclosing function. SDK imports and external libraries are outside this
index. Scripts with only top-level commands have no function entries.

The [global state record](startup.md#shared-application-state) is data.
Its declaration and definition are explained alongside the startup code.

## Reading the C code

Follow a single frame or audio block and watch which values survive the
next iteration.

- **Variables and lifetime.** In [controls_read](controls.md#controls_read),
  `pad` holds a new controller reading each time the function runs.
  The word `static` lets `previous` remember the last good reading even
  after the function returns.
- **Macros and constants.** In [framebuffer.h](../../src/lib/graphics/framebuffer.h),
  `#define` gives names to the visible width and the stored row length.
  [framebuffer_clear](framebuffer.md#framebuffer_clear) asks the graphics chip to clear 480 visible
  columns on each 512-pixel row. The header uses `#pragma once`
  to avoid processing its declarations twice in one compilation.
- **Branches.** On Now Playing, [controls_read](controls.md#controls_read)
  gives Square priority over Cross. Press them together and
  [now_playing_update](../003-now-playing.md#now_playing_update) receives
  just Stop. There is no second command to restart the song.
- **Loops and exits.** In [output_track](../playback-review.md#output_track),
  [wait_for_playback](../playback-review.md#wait_for_playback) can sleep
  while paused. At the end of a file, `break` leaves the loop. The code
  after the loop gives the audio channel back to the PSP. Then
  [audio_thread](../playback-review.md#audio_thread) closes the song
  and tells main how it ended.

## Player and PSP test code

### `src/main.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`update_current_screen`](../003-now-playing.md#update_current_screen) | [L58](../../src/main.c#L58) | — |
| [`render_current_screen`](../003-now-playing.md#render_current_screen) | [L132](../../src/main.c#L132) | — |
| [`main`](../003-now-playing.md#main) | [L169](../../src/main.c#L169) | — |

### `src/audio/folder_queue.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`folder_queue_scan_target`](../002-folder-playback.md#folder_queue_scan_target) | [L46](../../src/audio/folder_queue.c#L46) | [L28](../../src/audio/folder_queue.h#L28) |
| [`folder_queue_prepare_demo`](../003-now-playing.md#folder_queue_prepare_demo) | [L62](../../src/audio/folder_queue.c#L62) | [L39](../../src/audio/folder_queue.h#L39) |
| [`play_track`](../002-folder-playback.md#play_track) | [L87](../../src/audio/folder_queue.c#L87) | — |
| [`folder_queue_play`](../003-now-playing.md#folder_queue_play) | [L116](../../src/audio/folder_queue.c#L116) | [L47](../../src/audio/folder_queue.h#L47) |
| [`folder_queue_start`](../002-folder-playback.md#folder_queue_start) | [L134](../../src/audio/folder_queue.c#L134) | [L61](../../src/audio/folder_queue.h#L61) |
| [`folder_queue_skip`](../002-folder-playback.md#folder_queue_skip) | [L171](../../src/audio/folder_queue.c#L171) | [L74](../../src/audio/folder_queue.h#L74) |

### `src/audio/mp3_player.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`wait_for_playback`](../playback-review.md#wait_for_playback) | [L69](../../src/audio/mp3_player.c#L69) | — |
| [`output_track`](../playback-review.md#output_track) | [L103](../../src/audio/mp3_player.c#L103) | — |
| [`audio_thread`](../playback-review.md#audio_thread) | [L173](../../src/audio/mp3_player.c#L173) | — |
| [`collect_worker`](../playback-review.md#collect_worker) | [L206](../../src/audio/mp3_player.c#L206) | — |
| [`start_worker`](../playback-review.md#start_worker) | [L226](../../src/audio/mp3_player.c#L226) | — |
| [`mp3_update`](../playback-review.md#mp3_update) | [L273](../../src/audio/mp3_player.c#L273) | [L70](../../src/audio/mp3_player.h#L70) |
| [`mp3_stop`](../playback-review.md#mp3_stop) | [L321](../../src/audio/mp3_player.c#L321) | [L60](../../src/audio/mp3_player.h#L60) |
| [`mp3_shutdown`](../playback-review.md#mp3_shutdown) | [L340](../../src/audio/mp3_player.c#L340) | [L79](../../src/audio/mp3_player.h#L79) |
| [`mp3_play`](../playback-review.md#mp3_play) | [L365](../../src/audio/mp3_player.c#L365) | [L41](../../src/audio/mp3_player.h#L41) |
| [`mp3_toggle_pause`](../playback-review.md#mp3_toggle_pause) | [L410](../../src/audio/mp3_player.c#L410) | [L51](../../src/audio/mp3_player.h#L51) |
| [`mp3_state`](../playback-review.md#mp3_state) | [L434](../../src/audio/mp3_player.c#L434) | [L90](../../src/audio/mp3_player.h#L90) |
| [`mp3_seconds`](../playback-review.md#mp3_seconds) | [L448](../../src/audio/mp3_player.c#L448) | [L102](../../src/audio/mp3_player.h#L102) |
| [`mp3_name`](../playback-review.md#mp3_name) | [L466](../../src/audio/mp3_player.c#L466) | [L114](../../src/audio/mp3_player.h#L114) |

### `src/audio/cover.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`cover_load`](../006-artwork.md#cover_load) | [L463](../../src/audio/cover.c#L463) | [L42](../../src/audio/cover.h#L42) |
| [`prepare_crop`](../006-artwork.md#prepare_crop) | [L86](../../src/audio/cover.c#L86) | — |
| [`sample_row`](../006-artwork.md#sample_row) | [L159](../../src/audio/cover.c#L159) | — |
| [`cover_pixel`](../006-artwork.md#cover_pixel) | [L119](../../src/audio/cover.c#L119) | — |
| [`decode_jpeg`](../006-artwork.md#decode_jpeg) | [L268](../../src/audio/cover.c#L268) | — |
| [`jpeg_error`](../006-artwork.md#jpeg_error) | [L207](../../src/audio/cover.c#L207) | — |
| [`cmyk_to_rgb`](../006-artwork.md#cmyk_to_rgb) | [L233](../../src/audio/cover.c#L233) | — |
| [`decode_png`](../006-artwork.md#decode_png) | [L358](../../src/audio/cover.c#L358) | — |

### `src/audio/decoder.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`stream_start`](../playback-review.md#stream_start) | [L66](../../src/audio/decoder.c#L66) | — |
| [`refill`](../playback-review.md#refill) | [L112](../../src/audio/decoder.c#L112) | — |
| [`decoder_close`](../playback-review.md#decoder_close) | [L151](../../src/audio/decoder.c#L151) | [L51](../../src/audio/decoder.h#L51) |
| [`decoder_open`](../playback-review.md#decoder_open) | [L185](../../src/audio/decoder.c#L185) | [L29](../../src/audio/decoder.h#L29) |
| [`decoder_read`](../playback-review.md#decoder_read) | [L273](../../src/audio/decoder.c#L273) | [L42](../../src/audio/decoder.h#L42) |

### `src/audio/audio_output.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`audio_output_close`](../playback-review.md#audio_output_close) | [L32](../../src/audio/audio_output.c#L32) | [L55](../../src/audio/audio_output.h#L55) |
| [`audio_output_write`](../playback-review.md#audio_output_write) | [L69](../../src/audio/audio_output.c#L69) | [L40](../../src/audio/audio_output.h#L40) |

### `src/audio/track_info.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`read_size`](../003-now-playing.md#read_size) | [L32](../../src/audio/track_info.c#L32) | — |
| [`read_tags`](../003-now-playing.md#read_tags) | [L67](../../src/audio/track_info.c#L67) | — |
| [`track_info_defaults`](../003-now-playing.md#track_info_defaults) | [L163](../../src/audio/track_info.c#L163) | [L38](../../src/audio/track_info.h#L38) |
| [`track_info_load`](../003-now-playing.md#track_info_load) | [L193](../../src/audio/track_info.c#L193) | [L56](../../src/audio/track_info.h#L56) |

### `src/files/file_worker.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`compare_entries`](../005-file-worker.md#compare_entries) | [L72](../../src/files/file_worker.c#L72) | — |
| [`scan_folder`](../005-file-worker.md#scan_folder) | [L101](../../src/files/file_worker.c#L101) | — |
| [`file_thread`](../005-file-worker.md#file_thread) | [L204](../../src/files/file_worker.c#L204) | — |
| [`file_worker_start`](../005-file-worker.md#file_worker_start) | [L257](../../src/files/file_worker.c#L257) | [L37](../../src/files/file_worker.h#L37) |
| [`file_worker_cancel_scan`](../005-file-worker.md#file_worker_cancel_scan) | [L295](../../src/files/file_worker.c#L295) | [L60](../../src/files/file_worker.h#L60) |
| [`file_worker_scan`](../005-file-worker.md#file_worker_scan) | [L314](../../src/files/file_worker.c#L314) | [L51](../../src/files/file_worker.h#L51) |
| [`file_worker_track`](../005-file-worker.md#file_worker_track) | [L338](../../src/files/file_worker.c#L338) | [L72](../../src/files/file_worker.h#L72) |
| [`file_worker_poll`](../005-file-worker.md#file_worker_poll) | [L366](../../src/files/file_worker.c#L366) | [L84](../../src/files/file_worker.h#L84) |
| [`file_worker_shutdown`](../005-file-worker.md#file_worker_shutdown) | [L424](../../src/files/file_worker.c#L424) | [L94](../../src/files/file_worker.h#L94) |

### `src/input/controls.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`controls_read`](controls.md#controls_read) | [L28](../../src/input/controls.c#L28) | [L48](../../src/input/controls.h#L48) |

### `src/lib/graphics/framebuffer.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`prepare_font`](framebuffer.md#prepare_font) | [L82](../../src/lib/graphics/framebuffer.c#L82) | — |
| [`finish_list`](framebuffer.md#finish_list) | [L119](../../src/lib/graphics/framebuffer.c#L119) | — |
| [`reserve_draw`](framebuffer.md#reserve_draw) | [L134](../../src/lib/graphics/framebuffer.c#L134) | — |
| [`framebuffer_rgb`](framebuffer.md#framebuffer_rgb) | [L157](../../src/lib/graphics/framebuffer.c#L157) | [L38](../../src/lib/graphics/framebuffer.h#L38) |
| [`framebuffer_begin_frame`](framebuffer.md#framebuffer_begin_frame) | [L172](../../src/lib/graphics/framebuffer.c#L172) | [L56](../../src/lib/graphics/framebuffer.h#L56) |
| [`framebuffer_init`](framebuffer.md#framebuffer_init) | [L191](../../src/lib/graphics/framebuffer.c#L191) | [L47](../../src/lib/graphics/framebuffer.h#L47) |
| [`framebuffer_swap_buffers`](framebuffer.md#framebuffer_swap_buffers) | [L250](../../src/lib/graphics/framebuffer.c#L250) | [L73](../../src/lib/graphics/framebuffer.h#L73) |
| [`framebuffer_shutdown`](framebuffer.md#framebuffer_shutdown) | [L267](../../src/lib/graphics/framebuffer.c#L267) | [L64](../../src/lib/graphics/framebuffer.h#L64) |
| [`framebuffer_clear`](framebuffer.md#framebuffer_clear) | [L282](../../src/lib/graphics/framebuffer.c#L282) | [L83](../../src/lib/graphics/framebuffer.h#L83) |
| [`framebuffer_fill_rect`](framebuffer.md#framebuffer_fill_rect) | [L304](../../src/lib/graphics/framebuffer.c#L304) | [L98](../../src/lib/graphics/framebuffer.h#L98) |
| [`bind_page`](framebuffer.md#bind_page) | [L345](../../src/lib/graphics/framebuffer.c#L345) | — |
| [`write_sprite`](framebuffer.md#write_sprite) | [L398](../../src/lib/graphics/framebuffer.c#L398) | — |
| [`framebuffer_draw_region`](framebuffer.md#framebuffer_draw_region) | [L423](../../src/lib/graphics/framebuffer.c#L423) | [L113](../../src/lib/graphics/framebuffer.h#L113) |
| [`framebuffer_text`](framebuffer.md#framebuffer_text) | [L483](../../src/lib/graphics/framebuffer.c#L483) | [L128](../../src/lib/graphics/framebuffer.h#L128) |

### `src/lib/init_subsystems/psp_callbacks.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`exit_callback`](../playback-review.md#exit_callback) | [L38](../../src/lib/init_subsystems/psp_callbacks.c#L38) | — |
| [`callback_thread`](../playback-review.md#callback_thread) | [L63](../../src/lib/init_subsystems/psp_callbacks.c#L63) | — |
| [`psp_setup_callbacks`](../playback-review.md#psp_setup_callbacks) | [L93](../../src/lib/init_subsystems/psp_callbacks.c#L93) | [L22](../../src/lib/init_subsystems/psp_callbacks.h#L22) |
| [`psp_exit_requested`](../playback-review.md#psp_exit_requested) | [L117](../../src/lib/init_subsystems/psp_callbacks.c#L117) | [L33](../../src/lib/init_subsystems/psp_callbacks.h#L33) |

### `src/lib/psp_status.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`psp_status_read`](../003-device-status.md#psp_status_read) | [L34](../../src/lib/psp_status.c#L34) | [L41](../../src/lib/psp_status.h#L41) |

### `src/lib/store.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`skipWhitespace`](settings.md#skipwhitespace) | [L32](../../src/lib/store.c#L32) | — |
| [`trimRight`](settings.md#trimright) | [L54](../../src/lib/store.c#L54) | — |
| [`trim`](settings.md#trim) | [L90](../../src/lib/store.c#L90) | — |
| [`storeReadString`](settings.md#storereadstring) | [L122](../../src/lib/store.c#L122) | [L41](../../src/lib/store.h#L41) |

### `src/lib/theme.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`themeLoadTexture`](theme.md#themeloadtexture) | [L37](../../src/lib/theme.c#L37) | [L40](../../src/lib/theme.h#L40) |
| [`themeFreeTexture`](theme.md#themefreetexture) | [L119](../../src/lib/theme.c#L119) | [L51](../../src/lib/theme.h#L51) |

### `src/screens/file_browser_screen.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`file_browser_resume`](../002-folder-playback.md#file_browser_resume) | [L54](../../src/screens/file_browser_screen.c#L54) | [L56](../../src/screens/file_browser_screen.h#L56) |
| [`file_browser_open`](../002-folder-playback.md#file_browser_open) | [L66](../../src/screens/file_browser_screen.c#L66) | [L25](../../src/screens/file_browser_screen.h#L25) |
| [`file_browser_accept`](../002-folder-playback.md#file_browser_accept) | [L86](../../src/screens/file_browser_screen.c#L86) | [L36](../../src/screens/file_browser_screen.h#L36) |
| [`file_browser_ready`](../002-folder-playback.md#file_browser_ready) | [L103](../../src/screens/file_browser_screen.c#L103) | [L47](../../src/screens/file_browser_screen.h#L47) |
| [`file_browser_screen_update`](../002-folder-playback.md#file_browser_screen_update) | [L125](../../src/screens/file_browser_screen.c#L125) | [L68](../../src/screens/file_browser_screen.h#L68) |
| [`file_browser_screen_render`](../002-folder-playback.md#file_browser_screen_render) | [L218](../../src/screens/file_browser_screen.c#L218) | [L77](../../src/screens/file_browser_screen.h#L77) |

### `src/screens/home_screen.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`draw_home_image`](../playback-review.md#draw_home_image) | [L39](../../src/screens/home_screen.c#L39) | — |
| [`home_screen_render`](../playback-review.md#home_screen_render) | [L61](../../src/screens/home_screen.c#L61) | [L20](../../src/screens/home_screen.h#L20) |

### `src/screens/now_playing.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`now_playing_poll`](../003-device-status.md#now_playing_poll) | [L51](../../src/screens/now_playing.c#L51) | [L27](../../src/screens/now_playing.h#L27) |
| [`now_playing_update`](../003-now-playing.md#now_playing_update) | [L94](../../src/screens/now_playing.c#L94) | [L39](../../src/screens/now_playing.h#L39) |
| [`draw_cover`](../003-now-playing.md#draw_cover) | [L148](../../src/screens/now_playing.c#L148) | — |
| [`draw_progress`](../003-now-playing.md#draw_progress) | [L176](../../src/screens/now_playing.c#L176) | — |
| [`draw_device_status`](../003-device-status.md#draw_device_status) | [L209](../../src/screens/now_playing.c#L209) | — |
| [`now_playing_render`](../003-now-playing.md#now_playing_render) | [L256](../../src/screens/now_playing.c#L256) | [L49](../../src/screens/now_playing.h#L49) |

### `src/state/settings.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`isSafeThemeName`](settings.md#issafethemename) | [L42](../../src/state/settings.c#L42) | — |
| [`initSettingsState`](settings.md#initsettingsstate) | [L89](../../src/state/settings.c#L89) | [L25](../../src/state/settings.h#L25) |
| [`getActiveThemeName`](settings.md#getactivethemename) | [L153](../../src/state/settings.c#L153) | [L37](../../src/state/settings.h#L37) |

### `src/state/theme.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`load_home_texture`](theme.md#load_home_texture) | [L59](../../src/state/theme.c#L59) | — |
| [`initThemeState`](theme.md#initthemestate) | [L93](../../src/state/theme.c#L93) | [L27](../../src/state/theme.h#L27) |
| [`getHomeBackgroundTexture`](theme.md#gethomebackgroundtexture) | [L134](../../src/state/theme.c#L134) | [L38](../../src/state/theme.h#L38) |
| [`getHomeMenuBackgroundTexture`](theme.md#gethomemenubackgroundtexture) | [L149](../../src/state/theme.c#L149) | [L50](../../src/state/theme.h#L50) |
| [`freeThemeState`](theme.md#freethemestate) | [L161](../../src/state/theme.c#L161) | [L58](../../src/state/theme.h#L58) |

### `tests/psplink/volume_reader.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`module_start`](../003-device-status.md#module_start) | [L34](../../tests/psplink/volume_reader.c#L34) | — |
| [`module_stop`](../003-device-status.md#module_stop) | [L52](../../tests/psplink/volume_reader.c#L52) | — |
| [`psplayer_system_volume`](../003-device-status.md#psplayer_system_volume) | [L69](../../tests/psplink/volume_reader.c#L69) | [L23](../../tests/psplink/volume_reader.h#L23) |

### `tests/psplink/status_preview.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`__wrap_psp_status_read`](../003-device-status.md#__wrap_psp_status_read) | [L29](../../tests/psplink/status_preview.c#L29) | — |

### `tests/psplink/usb_input.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`__wrap_sceCtrlReadBufferPositive`](../001-development-tools/usb-input-review.md#1-read-the-physical-controller-and-add-one-tap) | [L102](../../tests/psplink/usb_input.c#L102) | — |
| [`__wrap_sceKernelExitGame`](../001-development-tools/usb-input-review.md#2-release-the-usb-channel-on-exit) | [L149](../../tests/psplink/usb_input.c#L149) | — |

## Desktop tools

### `scripts/inspect-library.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`read_library`](inspect-library.md#read_library) | [L22](../../scripts/inspect-library.py#L22) | — |
| [`rows`](inspect-library.md#rows) | [L40](../../scripts/inspect-library.py#L40) | — |
| [`text`](inspect-library.md#text) | [L60](../../scripts/inspect-library.py#L60) | — |
| [`groups`](inspect-library.md#groups) | [L75](../../scripts/inspect-library.py#L75) | — |
| [`main`](inspect-library.md#main) | [L103](../../scripts/inspect-library.py#L103) | — |

### `scripts/ppsspp-session.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`request_stop`](../001-development-tools/session-review.md#request_stop-1) | [L24](../../scripts/ppsspp-session.py#L24) | — |
| [`stop_all`](../001-development-tools/session-review.md#stop_all) | [L30](../../scripts/ppsspp-session.py#L30) | — |
| [`start_wrapper`](../001-development-tools/session-review.md#start_wrapper) | [L37](../../scripts/ppsspp-session.py#L37) | — |
| [`run`](../001-development-tools/session-review.md#run-1) | [L55](../../scripts/ppsspp-session.py#L55) | — |

### `scripts/psplink-reload.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`send`](../001-development-tools/reload-review.md#1-send) | [L14](../../scripts/psplink-reload.py#L14) | — |
| [`exchange`](../001-development-tools/reload-review.md#2-exchange) | [L21](../../scripts/psplink-reload.py#L21) | — |
| [`restart`](../001-development-tools/reload-review.md#3-restart) | [L36](../../scripts/psplink-reload.py#L36) | — |
| [`reload_player`](../001-development-tools/reload-review.md#4-reload_player) | [L54](../../scripts/psplink-reload.py#L54) | — |

### `scripts/psplink-session.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`request_stop`](../001-development-tools/session-review.md#request_stop) | [L25](../../scripts/psplink-session.py#L25) | — |
| [`clean`](../001-development-tools/session-review.md#clean) | [L30](../../scripts/psplink-session.py#L30) | — |
| [`start_host`](../001-development-tools/session-review.md#start_host) | [L40](../../scripts/psplink-session.py#L40) | — |
| [`wait_for`](../001-development-tools/session-review.md#wait_for) | [L59](../../scripts/psplink-session.py#L59) | — |
| [`start_shell`](../001-development-tools/session-review.md#start_shell) | [L73](../../scripts/psplink-session.py#L73) | — |
| [`launch`](../001-development-tools/session-review.md#launch) | [L83](../../scripts/psplink-session.py#L83) | — |
| [`run`](../001-development-tools/session-review.md#run) | [L121](../../scripts/psplink-session.py#L121) | — |
| [`main`](../001-development-tools/session-review.md#main) | [L153](../../scripts/psplink-session.py#L153) | — |

### `scripts/runtime_assets.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`digest`](asset-tools.md#digest) | [L21](../../scripts/runtime_assets.py#L21) | — |
| [`texture`](asset-tools.md#texture) | [L25](../../scripts/runtime_assets.py#L25) | — |
| [`prepare`](asset-tools.md#prepare) | [L50](../../scripts/runtime_assets.py#L50) | — |
| [`install`](asset-tools.md#install) | [L70](../../scripts/runtime_assets.py#L70) | — |
| [`build`](asset-tools.md#build) | [L98](../../scripts/runtime_assets.py#L98) | — |

### `scripts/session_process.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`locked`](../001-development-tools/session-review.md#locked) | [L16](../../scripts/session_process.py#L16) | — |
| [`__init__`](../001-development-tools/session-review.md#process__init__) | [L29](../../scripts/session_process.py#L29) | — |
| [`identity`](../001-development-tools/session-review.md#processidentity) | [L34](../../scripts/session_process.py#L34) | — |
| [`marker`](../001-development-tools/session-review.md#processmarker) | [L46](../../scripts/session_process.py#L46) | — |
| [`start`](../001-development-tools/session-review.md#processstart) | [L49](../../scripts/session_process.py#L49) | — |
| [`matches`](../001-development-tools/session-review.md#processmatches) | [L70](../../scripts/session_process.py#L70) | — |
| [`running`](../001-development-tools/session-review.md#processrunning) | [L82](../../scripts/session_process.py#L82) | — |
| [`members`](../001-development-tools/session-review.md#processmembers) | [L86](../../scripts/session_process.py#L86) | — |
| [`stop`](../001-development-tools/session-review.md#processstop) | [L91](../../scripts/session_process.py#L91) | — |

### `scripts/transform-png-raw.sh`

| Function review | Source | Header |
| --- | --- | --- |
| [`usage`](asset-tools.md#usage) | [L24](../../scripts/transform-png-raw.sh#L24) | — |

## Automated tests

### `tests/check-app-state.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`mp3_play`](app-state-test.md#mp3_play) | [L44](../../tests/check-app-state.c#L44) | — |
| [`mp3_state`](app-state-test.md#mp3_state) | [L62](../../tests/check-app-state.c#L62) | — |
| [`track_info_defaults`](app-state-test.md#track_info_defaults) | [L80](../../tests/check-app-state.c#L80) | — |
| [`file_worker_track`](app-state-test.md#file_worker_track) | [L99](../../tests/check-app-state.c#L99) | — |
| [`main`](app-state-test.md#main) | [L119](../../tests/check-app-state.c#L119) | — |

### `tests/check-controls.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`sceCtrlReadBufferPositive`](controls.md#scectrlreadbufferpositive) | [L35](../../tests/check-controls.c#L35) | — |
| [`expect_input`](controls.md#expect_input) | [L55](../../tests/check-controls.c#L55) | — |
| [`main`](controls.md#main) | [L74](../../tests/check-controls.c#L74) | — |

### `tests/check-build.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`make`](check-build.md#make) | [L12](../../tests/check-build.py#L12) | — |
| [`files`](check-build.md#files) | [L22](../../tests/check-build.py#L22) | — |

### `tests/ppsspp-navigation.mjs`

| Function review | Source | Header |
| --- | --- | --- |
| [`request`](../003-playback-tests.md#request) | [L20](../../tests/ppsspp-navigation.mjs#L20) | — |
| [`displayStats`](../003-playback-tests.md#displaystats) | [L43](../../tests/ppsspp-navigation.mjs#L43) | — |
| [`capture`](../003-playback-tests.md#capture) | [L63](../../tests/ppsspp-navigation.mjs#L63) | — |
| [`press`](../003-playback-tests.md#press) | [L108](../../tests/ppsspp-navigation.mjs#L108) | — |
| [`log`](../003-playback-tests.md#log) | [L119](../../tests/ppsspp-navigation.mjs#L119) | — |
| [`outputs`](../003-playback-tests.md#outputs) | [L125](../../tests/ppsspp-navigation.mjs#L125) | — |
| [`checkTone`](../003-playback-tests.md#checktone) | [L140](../../tests/ppsspp-navigation.mjs#L140) | — |
| [`releases`](../003-playback-tests.md#releases) | [L166](../../tests/ppsspp-navigation.mjs#L166) | — |
| [`checkDecoder`](../003-playback-tests.md#checkdecoder) | [L190](../../tests/ppsspp-navigation.mjs#L190) | — |
| [`checkFileWorker`](../003-playback-tests.md#checkfileworker) | [L221](../../tests/ppsspp-navigation.mjs#L221) | — |
| [`checkWorker`](../003-playback-tests.md#checkworker) | [L248](../../tests/ppsspp-navigation.mjs#L248) | — |
| [`checkExit`](../003-playback-tests.md#checkexit) | [L282](../../tests/ppsspp-navigation.mjs#L282) | — |
| [`checkAlbum`](../003-playback-tests.md#checkalbum) | [L306](../../tests/ppsspp-navigation.mjs#L306) | — |
| [`checkFolders`](../003-playback-tests.md#checkfolders) | [L354](../../tests/ppsspp-navigation.mjs#L354) | — |

### `tests/test_library_inspector.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`sample`](test-library-inspector.md#sample) | [L17](../../tests/test_library_inspector.py#L17) | — |
| [`string`](test-library-inspector.md#string) | [L22](../../tests/test_library_inspector.py#L22) | — |
| [`inspect`](test-library-inspector.md#inspect) | [L44](../../tests/test_library_inspector.py#L44) | — |
| [`test_album_and_artist_indexes`](test-library-inspector.md#test_album_and_artist_indexes) | [L54](../../tests/test_library_inspector.py#L54) | — |
| [`test_empty_library`](test-library-inspector.md#test_empty_library) | [L65](../../tests/test_library_inspector.py#L65) | — |
| [`test_invalid_data`](test-library-inspector.md#test_invalid_data) | [L72](../../tests/test_library_inspector.py#L72) | — |

### `tests/test_psplink_reload.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`setUp`](test-psplink-reload.md#setup) | [L23](../../tests/test_psplink_reload.py#L23) | — |
| [`reader`](test-psplink-reload.md#reader) | [L42](../../tests/test_psplink_reload.py#L42) | — |
| [`check_failure`](test-psplink-reload.md#check_failure) | [L50](../../tests/test_psplink_reload.py#L50) | — |
| [`test_missing_and_abandoned`](test-psplink-reload.md#test_missing_and_abandoned) | [L57](../../tests/test_psplink_reload.py#L57) | — |
| [`test_full_pipe`](test-psplink-reload.md#test_full_pipe) | [L64](../../tests/test_psplink_reload.py#L64) | — |
| [`test_concurrent_reload_rejected`](test-psplink-reload.md#test_concurrent_reload_rejected) | [L75](../../tests/test_psplink_reload.py#L75) | — |
| [`test_build_failure_sends_nothing`](test-psplink-reload.md#test_build_failure_sends_nothing) | [L86](../../tests/test_psplink_reload.py#L86) | — |
| [`test_regular_file_survives`](test-psplink-reload.md#test_regular_file_survives) | [L100](../../tests/test_psplink_reload.py#L100) | — |
| [`test_custom_fifo_gets_one_launch`](test-psplink-reload.md#test_custom_fifo_gets_one_launch) | [L107](../../tests/test_psplink_reload.py#L107) | — |
| [`session`](test-psplink-reload.md#session) | [L115](../../tests/test_psplink_reload.py#L115) | — |
| [`test_running_usb_player`](test-psplink-reload.md#test_running_usb_player) | [L136](../../tests/test_psplink_reload.py#L136) | — |
| [`test_already_exited`](test-psplink-reload.md#test_already_exited) | [L144](../../tests/test_psplink_reload.py#L144) | — |
| [`test_stale_log_never_confirms_launch`](test-psplink-reload.md#test_stale_log_never_confirms_launch) | [L149](../../tests/test_psplink_reload.py#L149) | — |
| [`test_failed_reset_prevents_launch`](test-psplink-reload.md#test_failed_reset_prevents_launch) | [L154](../../tests/test_psplink_reload.py#L154) | — |
| [`test_wrong_prx_never_confirms_launch`](test-psplink-reload.md#test_wrong_prx_never_confirms_launch) | [L159](../../tests/test_psplink_reload.py#L159) | — |

### `tests/test_session_ownership.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`wait_until`](test-session-ownership.md#wait_until) | [L18](../../tests/test_session_ownership.py#L18) | — |
| [`alive`](test-session-ownership.md#alive) | [L28](../../tests/test_session_ownership.py#L28) | — |
| [`setUp`](test-session-ownership.md#setup) | [L38](../../tests/test_session_ownership.py#L38) | — |
| [`tool`](test-session-ownership.md#tool) | [L55](../../tests/test_session_ownership.py#L55) | — |
| [`invoke`](test-session-ownership.md#invoke) | [L63](../../tests/test_session_ownership.py#L63) | — |
| [`test_stale_and_foreign_identifiers`](test-session-ownership.md#test_stale_and_foreign_identifiers) | [L69](../../tests/test_session_ownership.py#L69) | — |
| [`test_bad_state_and_regular_file`](test-session-ownership.md#test_bad_state_and_regular_file) | [L90](../../tests/test_session_ownership.py#L90) | — |
| [`test_foreign_port`](test-session-ownership.md#test_foreign_port) | [L103](../../tests/test_session_ownership.py#L103) | — |
| [`fake_psplink`](test-session-ownership.md#fake_psplink) | [L117](../../tests/test_session_ownership.py#L117) | — |
| [`test_host_and_child_stop`](test-session-ownership.md#test_host_and_child_stop) | [L127](../../tests/test_session_ownership.py#L127) | — |
| [`test_copied_checkout_cannot_stop_original`](test-session-ownership.md#test_copied_checkout_cannot_stop_original) | [L142](../../tests/test_session_ownership.py#L142) | — |
| [`test_only_owned_process_gets_forced_stop`](test-session-ownership.md#test_only_owned_process_gets_forced_stop) | [L155](../../tests/test_session_ownership.py#L155) | — |
| [`test_debug_stop_closes_only_its_own_bridge`](test-session-ownership.md#test_debug_stop_closes_only_its_own_bridge) | [L174](../../tests/test_session_ownership.py#L174) | — |
| [`test_debug_prepare_failure_closes_bridge`](test-session-ownership.md#test_debug_prepare_failure_closes_bridge) | [L189](../../tests/test_session_ownership.py#L189) | — |
| [`test_unconfirmed_debugger`](test-session-ownership.md#test_unconfirmed_debugger) | [L199](../../tests/test_session_ownership.py#L199) | — |
| [`test_emulator_reload_and_stop`](test-session-ownership.md#test_emulator_reload_and_stop) | [L208](../../tests/test_session_ownership.py#L208) | — |
| [`test_managed_run`](test-session-ownership.md#test_managed_run) | [L240](../../tests/test_session_ownership.py#L240) | — |
| [`test_held_launcher_signal`](test-session-ownership.md#test_held_launcher_signal) | [L260](../../tests/test_session_ownership.py#L260) | — |
| [`test_volume_reader_handshake`](test-session-ownership.md#test_volume_reader_handshake) | [L275](../../tests/test_session_ownership.py#L275) | — |

### `tests/test_usb_input.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`tap`](test-usb-input.md#tap) | [L21](../../tests/test_usb_input.py#L21) | — |
| [`test_all_button_codes`](test-usb-input.md#test_all_button_codes) | [L40](../../tests/test_usb_input.py#L40) | — |
| [`test_closed_echo_wrong_button_and_timeout`](test-usb-input.md#test_closed_echo_wrong_button_and_timeout) | [L50](../../tests/test_usb_input.py#L50) | — |
