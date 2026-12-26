# Function index

Start with [main](../003-now-playing.md#main) and follow one press of Cross
through [now_playing_update](../003-now-playing.md#now_playing_update),
[folder_queue_play](../003-now-playing.md#folder_queue_play) and
[mp3_play](../playback-review.md#mp3_play). The worker takes over in
[audio_thread](../playback-review.md#audio_thread).

Select a function name for its explanation and full implementation. The
source column opens its definition. A header link opens the public contract.
A dash means the function has no separate project header declaration.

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

- **Variables and lifetime.** In [update_current_screen](../003-now-playing.md#update_current_screen),
  `previous` is a static local. It remembers the last button mask between
  calls. The local `pad` holds one new sample. Holding Cross sets the same
  bit twice, so the second sample produces no new Cross press.
- **Macros and constants.** In [framebuffer.h](../../src/lib/graphics/framebuffer.h),
  `#define` gives names to the visible width and the stored row length.
  [framebuffer_clear](framebuffer.md#framebuffer_clear) asks the GE to clear 480 visible
  columns on each 512-pixel row. The header uses `#pragma once`
  to avoid processing its declarations twice in one compilation.
- **Branches.** In [now_playing_update](../003-now-playing.md#now_playing_update),
  the first matching branch wins. Pressing Square and Cross together stops
  playback. The later Cross branch cannot immediately restart the song.
- **Loops and exits.** In [output_track](../playback-review.md#output_track),
  [wait_for_playback](../playback-review.md#wait_for_playback) can sleep
  until a command arrives. A `break` on EOF leads to channel cleanup.
  [audio_thread](../playback-review.md#audio_thread) closes the stream
  before publishing the terminal event.

## Player and PSP test code

### `src/main.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`update_current_screen`](../003-now-playing.md#update_current_screen) | [L40](../../src/main.c#L40) | — |
| [`render_current_screen`](../003-now-playing.md#render_current_screen) | [L103](../../src/main.c#L103) | — |
| [`main`](../003-now-playing.md#main) | [L130](../../src/main.c#L130) | — |

### `src/audio/folder_queue.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`folder_queue_scan_target`](../002-folder-playback.md#folder_queue_scan_target) | [L33](../../src/audio/folder_queue.c#L33) | [L20](../../src/audio/folder_queue.h#L20) |
| [`folder_queue_prepare_demo`](../003-now-playing.md#folder_queue_prepare_demo) | [L43](../../src/audio/folder_queue.c#L43) | [L26](../../src/audio/folder_queue.h#L26) |
| [`play_track`](../002-folder-playback.md#play_track) | [L59](../../src/audio/folder_queue.c#L59) | — |
| [`folder_queue_play`](../003-now-playing.md#folder_queue_play) | [L80](../../src/audio/folder_queue.c#L80) | [L29](../../src/audio/folder_queue.h#L29) |
| [`folder_queue_start`](../002-folder-playback.md#folder_queue_start) | [L92](../../src/audio/folder_queue.c#L92) | [L37](../../src/audio/folder_queue.h#L37) |
| [`folder_queue_skip`](../002-folder-playback.md#folder_queue_skip) | [L116](../../src/audio/folder_queue.c#L116) | [L47](../../src/audio/folder_queue.h#L47) |

### `src/audio/mp3_player.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`wait_for_playback`](../playback-review.md#wait_for_playback) | [L45](../../src/audio/mp3_player.c#L45) | — |
| [`output_track`](../playback-review.md#output_track) | [L60](../../src/audio/mp3_player.c#L60) | — |
| [`audio_thread`](../playback-review.md#audio_thread) | [L98](../../src/audio/mp3_player.c#L98) | — |
| [`collect_worker`](../playback-review.md#collect_worker) | [L119](../../src/audio/mp3_player.c#L119) | — |
| [`start_worker`](../playback-review.md#start_worker) | [L133](../../src/audio/mp3_player.c#L133) | — |
| [`mp3_update`](../playback-review.md#mp3_update) | [L163](../../src/audio/mp3_player.c#L163) | [L50](../../src/audio/mp3_player.h#L50) |
| [`mp3_stop`](../playback-review.md#mp3_stop) | [L192](../../src/audio/mp3_player.c#L192) | [L42](../../src/audio/mp3_player.h#L42) |
| [`mp3_shutdown`](../playback-review.md#mp3_shutdown) | [L205](../../src/audio/mp3_player.c#L205) | [L58](../../src/audio/mp3_player.h#L58) |
| [`mp3_play`](../playback-review.md#mp3_play) | [L221](../../src/audio/mp3_player.c#L221) | [L32](../../src/audio/mp3_player.h#L32) |
| [`mp3_toggle_pause`](../playback-review.md#mp3_toggle_pause) | [L249](../../src/audio/mp3_player.c#L249) | [L39](../../src/audio/mp3_player.h#L39) |
| [`mp3_state`](../playback-review.md#mp3_state) | [L264](../../src/audio/mp3_player.c#L264) | [L64](../../src/audio/mp3_player.h#L64) |
| [`mp3_seconds`](../playback-review.md#mp3_seconds) | [L273](../../src/audio/mp3_player.c#L273) | [L71](../../src/audio/mp3_player.h#L71) |
| [`mp3_name`](../playback-review.md#mp3_name) | [L284](../../src/audio/mp3_player.c#L284) | [L78](../../src/audio/mp3_player.h#L78) |

### `src/audio/decoder.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`stream_start`](../playback-review.md#stream_start) | [L49](../../src/audio/decoder.c#L49) | — |
| [`refill`](../playback-review.md#refill) | [L78](../../src/audio/decoder.c#L78) | — |
| [`decoder_close`](../playback-review.md#decoder_close) | [L101](../../src/audio/decoder.c#L101) | [L31](../../src/audio/decoder.h#L31) |
| [`decoder_open`](../playback-review.md#decoder_open) | [L118](../../src/audio/decoder.c#L118) | [L20](../../src/audio/decoder.h#L20) |
| [`decoder_read`](../playback-review.md#decoder_read) | [L172](../../src/audio/decoder.c#L172) | [L28](../../src/audio/decoder.h#L28) |

### `src/audio/audio_output.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`audio_output_close`](../playback-review.md#audio_output_close) | [L18](../../src/audio/audio_output.c#L18) | [L32](../../src/audio/audio_output.h#L32) |
| [`audio_output_write`](../playback-review.md#audio_output_write) | [L42](../../src/audio/audio_output.c#L42) | [L25](../../src/audio/audio_output.h#L25) |

### `src/audio/track_info.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`cover_pixel`](../003-now-playing.md#cover_pixel) | [L50](../../src/audio/track_info.c#L50) | — |
| [`load_cover`](../003-now-playing.md#load_cover) | [L81](../../src/audio/track_info.c#L81) | — |
| [`read_size`](../003-now-playing.md#read_size) | [L143](../../src/audio/track_info.c#L143) | — |
| [`read_tags`](../003-now-playing.md#read_tags) | [L164](../../src/audio/track_info.c#L164) | — |
| [`track_info_defaults`](../003-now-playing.md#track_info_defaults) | [L227](../../src/audio/track_info.c#L227) | [L33](../../src/audio/track_info.h#L33) |
| [`track_info_load`](../003-now-playing.md#track_info_load) | [L246](../../src/audio/track_info.c#L246) | [L45](../../src/audio/track_info.h#L45) |

### `src/files/file_worker.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`compare_entries`](../005-file-worker.md#compare_entries) | [L46](../../src/files/file_worker.c#L46) | — |
| [`scan_folder`](../005-file-worker.md#scan_folder) | [L58](../../src/files/file_worker.c#L58) | — |
| [`file_thread`](../005-file-worker.md#file_thread) | [L117](../../src/files/file_worker.c#L117) | — |
| [`file_worker_start`](../005-file-worker.md#file_worker_start) | [L149](../../src/files/file_worker.c#L149) | [L21](../../src/files/file_worker.h#L21) |
| [`file_worker_cancel_scan`](../005-file-worker.md#file_worker_cancel_scan) | [L170](../../src/files/file_worker.c#L170) | [L32](../../src/files/file_worker.h#L32) |
| [`file_worker_scan`](../005-file-worker.md#file_worker_scan) | [L182](../../src/files/file_worker.c#L182) | [L29](../../src/files/file_worker.h#L29) |
| [`file_worker_track`](../005-file-worker.md#file_worker_track) | [L196](../../src/files/file_worker.c#L196) | [L40](../../src/files/file_worker.h#L40) |
| [`file_worker_poll`](../005-file-worker.md#file_worker_poll) | [L210](../../src/files/file_worker.c#L210) | [L46](../../src/files/file_worker.h#L46) |
| [`file_worker_shutdown`](../005-file-worker.md#file_worker_shutdown) | [L245](../../src/files/file_worker.c#L245) | [L49](../../src/files/file_worker.h#L49) |

### `src/lib/graphics/block_font.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`draw_block_e`](block-font.md#draw_block_e) | [L24](../../src/lib/graphics/block_font.c#L24) | — |
| [`draw_block_h`](block-font.md#draw_block_h) | [L37](../../src/lib/graphics/block_font.c#L37) | — |
| [`draw_block_m`](block-font.md#draw_block_m) | [L49](../../src/lib/graphics/block_font.c#L49) | — |
| [`draw_block_o`](block-font.md#draw_block_o) | [L66](../../src/lib/graphics/block_font.c#L66) | — |
| [`block_font_draw_home`](block-font.md#block_font_draw_home) | [L77](../../src/lib/graphics/block_font.c#L77) | [L12](../../src/lib/graphics/block_font.h#L12) |

### `src/lib/graphics/framebuffer.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`prepare_font`](framebuffer.md#prepare_font) | [L53](../../src/lib/graphics/framebuffer.c#L53) | — |
| [`finish_list`](framebuffer.md#finish_list) | [L75](../../src/lib/graphics/framebuffer.c#L75) | — |
| [`reserve_draw`](framebuffer.md#reserve_draw) | [L84](../../src/lib/graphics/framebuffer.c#L84) | — |
| [`framebuffer_rgb`](framebuffer.md#framebuffer_rgb) | [L101](../../src/lib/graphics/framebuffer.c#L101) | [L25](../../src/lib/graphics/framebuffer.h#L25) |
| [`framebuffer_begin_frame`](framebuffer.md#framebuffer_begin_frame) | [L109](../../src/lib/graphics/framebuffer.c#L109) | [L34](../../src/lib/graphics/framebuffer.h#L34) |
| [`framebuffer_init`](framebuffer.md#framebuffer_init) | [L119](../../src/lib/graphics/framebuffer.c#L119) | [L31](../../src/lib/graphics/framebuffer.h#L31) |
| [`framebuffer_swap_buffers`](framebuffer.md#framebuffer_swap_buffers) | [L162](../../src/lib/graphics/framebuffer.c#L162) | [L43](../../src/lib/graphics/framebuffer.h#L43) |
| [`framebuffer_shutdown`](framebuffer.md#framebuffer_shutdown) | [L173](../../src/lib/graphics/framebuffer.c#L173) | [L37](../../src/lib/graphics/framebuffer.h#L37) |
| [`framebuffer_clear`](framebuffer.md#framebuffer_clear) | [L182](../../src/lib/graphics/framebuffer.c#L182) | [L49](../../src/lib/graphics/framebuffer.h#L49) |
| [`framebuffer_fill_rect`](framebuffer.md#framebuffer_fill_rect) | [L197](../../src/lib/graphics/framebuffer.c#L197) | [L59](../../src/lib/graphics/framebuffer.h#L59) |
| [`bind_page`](framebuffer.md#bind_page) | [L223](../../src/lib/graphics/framebuffer.c#L223) | — |
| [`write_sprite`](framebuffer.md#write_sprite) | [L260](../../src/lib/graphics/framebuffer.c#L260) | — |
| [`framebuffer_draw_region`](framebuffer.md#framebuffer_draw_region) | [L274](../../src/lib/graphics/framebuffer.c#L274) | [L68](../../src/lib/graphics/framebuffer.h#L68) |
| [`framebuffer_text`](framebuffer.md#framebuffer_text) | [L316](../../src/lib/graphics/framebuffer.c#L316) | [L77](../../src/lib/graphics/framebuffer.h#L77) |

### `src/lib/init_subsystems/init_sampling_analog.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`init_sampling_analog`](startup.md#init_sampling_analog) | [L14](../../src/lib/init_subsystems/init_sampling_analog.c#L14) | [L12](../../src/lib/init_subsystems/init_sampling_analog.h#L12) |

### `src/lib/init_subsystems/init_store.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`fileExists`](settings.md#fileexists) | [L34](../../src/lib/init_subsystems/init_store.c#L34) | — |
| [`writeDefaultSettings`](settings.md#writedefaultsettings) | [L56](../../src/lib/init_subsystems/init_store.c#L56) | — |
| [`init_store`](settings.md#init_store) | [L84](../../src/lib/init_subsystems/init_store.c#L84) | [L14](../../src/lib/init_subsystems/init_store.h#L14) |

### `src/lib/init_subsystems/psp_callbacks.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`exit_callback`](../playback-review.md#exit_callback) | [L26](../../src/lib/init_subsystems/psp_callbacks.c#L26) | — |
| [`callback_thread`](../playback-review.md#callback_thread) | [L46](../../src/lib/init_subsystems/psp_callbacks.c#L46) | — |
| [`psp_setup_callbacks`](../playback-review.md#psp_setup_callbacks) | [L69](../../src/lib/init_subsystems/psp_callbacks.c#L69) | [L12](../../src/lib/init_subsystems/psp_callbacks.h#L12) |
| [`psp_exit_requested`](../playback-review.md#psp_exit_requested) | [L87](../../src/lib/init_subsystems/psp_callbacks.c#L87) | [L18](../../src/lib/init_subsystems/psp_callbacks.h#L18) |

### `src/lib/psp_status.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`psp_status_read`](../003-device-status.md#psp_status_read) | [L22](../../src/lib/psp_status.c#L22) | [L28](../../src/lib/psp_status.h#L28) |

### `src/lib/store.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`skipWhitespace`](settings.md#skipwhitespace) | [L16](../../src/lib/store.c#L16) | — |
| [`trimRight`](settings.md#trimright) | [L31](../../src/lib/store.c#L31) | — |
| [`trim`](settings.md#trim) | [L57](../../src/lib/store.c#L57) | — |
| [`copyValue`](settings.md#copyvalue) | [L74](../../src/lib/store.c#L74) | — |
| [`storeReadString`](settings.md#storereadstring) | [L112](../../src/lib/store.c#L112) | [L28](../../src/lib/store.h#L28) |

### `src/lib/theme.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`themeLoadTexture`](theme.md#themeloadtexture) | [L19](../../src/lib/theme.c#L19) | [L17](../../src/lib/theme.h#L17) |
| [`themeFreeTexture`](theme.md#themefreetexture) | [L77](../../src/lib/theme.c#L77) | [L23](../../src/lib/theme.h#L23) |

### `src/screens/file_browser_screen.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`file_browser_resume`](../002-folder-playback.md#file_browser_resume) | [L40](../../src/screens/file_browser_screen.c#L40) | [L39](../../src/screens/file_browser_screen.h#L39) |
| [`file_browser_open`](../002-folder-playback.md#file_browser_open) | [L48](../../src/screens/file_browser_screen.c#L48) | [L19](../../src/screens/file_browser_screen.h#L19) |
| [`file_browser_accept`](../002-folder-playback.md#file_browser_accept) | [L61](../../src/screens/file_browser_screen.c#L61) | [L25](../../src/screens/file_browser_screen.h#L25) |
| [`file_browser_ready`](../002-folder-playback.md#file_browser_ready) | [L73](../../src/screens/file_browser_screen.c#L73) | [L31](../../src/screens/file_browser_screen.h#L31) |
| [`file_browser_screen_update`](../002-folder-playback.md#file_browser_screen_update) | [L85](../../src/screens/file_browser_screen.c#L85) | [L49](../../src/screens/file_browser_screen.h#L49) |
| [`file_browser_screen_render`](../002-folder-playback.md#file_browser_screen_render) | [L149](../../src/screens/file_browser_screen.c#L149) | [L56](../../src/screens/file_browser_screen.h#L56) |

### `src/screens/home_screen.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`home_screen_render`](../playback-review.md#home_screen_render) | [L26](../../src/screens/home_screen.c#L26) | [L13](../../src/screens/home_screen.h#L13) |

### `src/screens/now_playing.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`now_playing_poll`](../003-device-status.md#now_playing_poll) | [L37](../../src/screens/now_playing.c#L37) | [L15](../../src/screens/now_playing.h#L15) |
| [`now_playing_update`](../003-now-playing.md#now_playing_update) | [L64](../../src/screens/now_playing.c#L64) | [L26](../../src/screens/now_playing.h#L26) |
| [`draw_cover`](../003-now-playing.md#draw_cover) | [L107](../../src/screens/now_playing.c#L107) | — |
| [`draw_progress`](../003-now-playing.md#draw_progress) | [L127](../../src/screens/now_playing.c#L127) | — |
| [`draw_device_status`](../003-device-status.md#draw_device_status) | [L151](../../src/screens/now_playing.c#L151) | — |
| [`now_playing_render`](../003-now-playing.md#now_playing_render) | [L180](../../src/screens/now_playing.c#L180) | [L35](../../src/screens/now_playing.h#L35) |

### `src/state/settings.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`isSafeThemeName`](settings.md#issafethemename) | [L31](../../src/state/settings.c#L31) | — |
| [`loadSettingsFromPath`](settings.md#loadsettingsfrompath) | [L68](../../src/state/settings.c#L68) | — |
| [`initSettingsState`](settings.md#initsettingsstate) | [L93](../../src/state/settings.c#L93) | [L17](../../src/state/settings.h#L17) |
| [`getActiveThemeName`](settings.md#getactivethemename) | [L117](../../src/state/settings.c#L117) | [L23](../../src/state/settings.h#L23) |

### `src/state/theme.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`load_home_texture`](theme.md#load_home_texture) | [L35](../../src/state/theme.c#L35) | — |
| [`initThemeState`](theme.md#initthemestate) | [L57](../../src/state/theme.c#L57) | [L16](../../src/state/theme.h#L16) |
| [`getHomeBackgroundTexture`](theme.md#gethomebackgroundtexture) | [L86](../../src/state/theme.c#L86) | [L23](../../src/state/theme.h#L23) |
| [`getHomeMenuBackgroundTexture`](theme.md#gethomemenubackgroundtexture) | [L96](../../src/state/theme.c#L96) | [L30](../../src/state/theme.h#L30) |
| [`freeThemeState`](theme.md#freethemestate) | [L104](../../src/state/theme.c#L104) | [L35](../../src/state/theme.h#L35) |

### `tests/psplink/volume_reader.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`module_start`](../003-device-status.md#module_start) | [L23](../../tests/psplink/volume_reader.c#L23) | — |
| [`module_stop`](../003-device-status.md#module_stop) | [L36](../../tests/psplink/volume_reader.c#L36) | — |
| [`psplayer_system_volume`](../003-device-status.md#psplayer_system_volume) | [L47](../../tests/psplink/volume_reader.c#L47) | [L12](../../tests/psplink/volume_reader.h#L12) |

### `tests/psplink/status_preview.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`__wrap_psp_status_read`](../003-device-status.md#__wrap_psp_status_read) | [L16](../../tests/psplink/status_preview.c#L16) | — |

### `tests/psplink/usb_input.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`__wrap_sceCtrlReadBufferPositive`](../001-development-tools/usb-input-review.md#1-read-the-physical-controller-and-add-one-tap) | [L77](../../tests/psplink/usb_input.c#L77) | — |
| [`__wrap_sceKernelExitGame`](../001-development-tools/usb-input-review.md#2-release-the-usb-channel-on-exit) | [L114](../../tests/psplink/usb_input.c#L114) | — |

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
| [`mp3_play`](app-state-test.md#mp3_play) | [L29](../../tests/check-app-state.c#L29) | — |
| [`mp3_state`](app-state-test.md#mp3_state) | [L41](../../tests/check-app-state.c#L41) | — |
| [`track_info_defaults`](app-state-test.md#track_info_defaults) | [L52](../../tests/check-app-state.c#L52) | — |
| [`file_worker_track`](app-state-test.md#file_worker_track) | [L66](../../tests/check-app-state.c#L66) | — |
| [`main`](app-state-test.md#main) | [L76](../../tests/check-app-state.c#L76) | — |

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
| [`checkDecoder`](../003-playback-tests.md#checkdecoder) | [L186](../../tests/ppsspp-navigation.mjs#L186) | — |
| [`checkFileWorker`](../003-playback-tests.md#checkfileworker) | [L217](../../tests/ppsspp-navigation.mjs#L217) | — |
| [`checkWorker`](../003-playback-tests.md#checkworker) | [L244](../../tests/ppsspp-navigation.mjs#L244) | — |
| [`checkExit`](../003-playback-tests.md#checkexit) | [L278](../../tests/ppsspp-navigation.mjs#L278) | — |
| [`checkAlbum`](../003-playback-tests.md#checkalbum) | [L302](../../tests/ppsspp-navigation.mjs#L302) | — |
| [`checkFolders`](../003-playback-tests.md#checkfolders) | [L350](../../tests/ppsspp-navigation.mjs#L350) | — |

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
