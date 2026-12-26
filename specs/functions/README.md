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

## Reading the C code

Follow a single frame or audio block and watch which values survive the
next iteration.

- **Variables and lifetime.** In [update_current_screen](../003-now-playing.md#update_current_screen),
  `previous` is a static local. It remembers the last button mask between
  calls. The local `pad` holds one new sample. Holding Cross sets the same
  bit twice, so the second sample produces no new Cross press.
- **Macros and constants.** In [framebuffer.h](../../src/lib/graphics/framebuffer.h),
  `#define` gives names to the visible width and the stored row length.
  [framebuffer_clear](framebuffer.md#framebuffer_clear) paints 480 pixels
  and steps 512 pixels to the next row. The header uses `#pragma once`
  to avoid processing its declarations twice in one compilation.
- **Branches.** In [now_playing_update](../003-now-playing.md#now_playing_update),
  the first matching branch wins. Pressing Square and Cross together stops
  playback. The later Cross branch cannot immediately restart the song.
- **Loops and exits.** In [output_track](../playback-review.md#output_track),
  `continue` during pause returns to the stop check. A `break` at the end
  of a song proceeds to channel cleanup. A `return` sends a result back to
  [audio_thread](../playback-review.md#audio_thread), where cleanup labels
  let failed setup steps skip resources the worker never acquired.

## Player and PSP test code

### `src/main.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`update_current_screen`](../003-now-playing.md#update_current_screen) | [L38](../../src/main.c#L38) | — |
| [`render_current_screen`](../003-now-playing.md#render_current_screen) | [L93](../../src/main.c#L93) | — |
| [`main`](../003-now-playing.md#main) | [L120](../../src/main.c#L120) | — |

### `src/audio/folder_queue.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`folder_queue_prepare_demo`](../003-now-playing.md#folder_queue_prepare_demo) | [L34](../../src/audio/folder_queue.c#L34) | [L26](../../src/audio/folder_queue.h#L26) |
| [`folder_queue_play`](../003-now-playing.md#folder_queue_play) | [L52](../../src/audio/folder_queue.c#L52) | [L35](../../src/audio/folder_queue.h#L35) |
| [`play_track`](../002-folder-playback.md#play_track) | [L66](../../src/audio/folder_queue.c#L66) | — |
| [`folder_queue_start`](../002-folder-playback.md#folder_queue_start) | [L83](../../src/audio/folder_queue.c#L83) | [L50](../../src/audio/folder_queue.h#L50) |
| [`folder_queue_skip`](../002-folder-playback.md#folder_queue_skip) | [L111](../../src/audio/folder_queue.c#L111) | [L60](../../src/audio/folder_queue.h#L60) |
| [`folder_queue_position`](../002-folder-playback.md#folder_queue_position) | [L129](../../src/audio/folder_queue.c#L129) | [L66](../../src/audio/folder_queue.h#L66) |
| [`folder_queue_count`](../002-folder-playback.md#folder_queue_count) | [L140](../../src/audio/folder_queue.c#L140) | [L72](../../src/audio/folder_queue.h#L72) |

### `src/audio/mp3_player.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`stream_start`](../playback-review.md#stream_start) | [L54](../../src/audio/mp3_player.c#L54) | — |
| [`refill`](../playback-review.md#refill) | [L83](../../src/audio/mp3_player.c#L83) | — |
| [`release_channel`](../playback-review.md#release_channel) | [L111](../../src/audio/mp3_player.c#L111) | — |
| [`output_track`](../playback-review.md#output_track) | [L134](../../src/audio/mp3_player.c#L134) | — |
| [`audio_thread`](../playback-review.md#audio_thread) | [L212](../../src/audio/mp3_player.c#L212) | — |
| [`mp3_stop`](../playback-review.md#mp3_stop) | [L269](../../src/audio/mp3_player.c#L269) | [L49](../../src/audio/mp3_player.h#L49) |
| [`mp3_play`](../playback-review.md#mp3_play) | [L291](../../src/audio/mp3_player.c#L291) | [L33](../../src/audio/mp3_player.h#L33) |
| [`mp3_toggle_pause`](../playback-review.md#mp3_toggle_pause) | [L337](../../src/audio/mp3_player.c#L337) | [L41](../../src/audio/mp3_player.h#L41) |
| [`mp3_state`](../playback-review.md#mp3_state) | [L347](../../src/audio/mp3_player.c#L347) | [L55](../../src/audio/mp3_player.h#L55) |
| [`mp3_seconds`](../playback-review.md#mp3_seconds) | [L358](../../src/audio/mp3_player.c#L358) | [L62](../../src/audio/mp3_player.h#L62) |
| [`mp3_name`](../playback-review.md#mp3_name) | [L369](../../src/audio/mp3_player.c#L369) | [L69](../../src/audio/mp3_player.h#L69) |

### `src/audio/track_info.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`cover_pixel`](../003-now-playing.md#cover_pixel) | [L46](../../src/audio/track_info.c#L46) | — |
| [`load_cover`](../003-now-playing.md#load_cover) | [L77](../../src/audio/track_info.c#L77) | — |
| [`read_size`](../003-now-playing.md#read_size) | [L135](../../src/audio/track_info.c#L135) | — |
| [`read_tags`](../003-now-playing.md#read_tags) | [L155](../../src/audio/track_info.c#L155) | — |
| [`track_info_load`](../003-now-playing.md#track_info_load) | [L219](../../src/audio/track_info.c#L219) | [L33](../../src/audio/track_info.h#L33) |
| [`track_info_get`](../003-now-playing.md#track_info_get) | [L246](../../src/audio/track_info.c#L246) | [L42](../../src/audio/track_info.h#L42) |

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
| [`framebuffer_pixels`](framebuffer.md#framebuffer_pixels) | [L28](../../src/lib/graphics/framebuffer.c#L28) | — |
| [`framebuffer_rgb`](framebuffer.md#framebuffer_rgb) | [L42](../../src/lib/graphics/framebuffer.c#L42) | [L23](../../src/lib/graphics/framebuffer.h#L23) |
| [`framebuffer_clear_full_buffer`](framebuffer.md#framebuffer_clear_full_buffer) | [L54](../../src/lib/graphics/framebuffer.c#L54) | — |
| [`framebuffer_init`](../playback-review.md#framebuffer_init) | [L70](../../src/lib/graphics/framebuffer.c#L70) | [L29](../../src/lib/graphics/framebuffer.h#L29) |
| [`framebuffer_swap_buffers`](../playback-review.md#framebuffer_swap_buffers) | [L101](../../src/lib/graphics/framebuffer.c#L101) | [L35](../../src/lib/graphics/framebuffer.h#L35) |
| [`framebuffer_clear`](framebuffer.md#framebuffer_clear) | [L128](../../src/lib/graphics/framebuffer.c#L128) | [L41](../../src/lib/graphics/framebuffer.h#L41) |
| [`framebuffer_fill_rect`](framebuffer.md#framebuffer_fill_rect) | [L151](../../src/lib/graphics/framebuffer.c#L151) | [L51](../../src/lib/graphics/framebuffer.h#L51) |
| [`expand5To8`](framebuffer.md#expand5to8) | [L204](../../src/lib/graphics/framebuffer.c#L204) | — |
| [`expand4To8`](framebuffer.md#expand4to8) | [L214](../../src/lib/graphics/framebuffer.c#L214) | — |
| [`expand6To8`](framebuffer.md#expand6to8) | [L225](../../src/lib/graphics/framebuffer.c#L225) | — |
| [`blendChannel`](framebuffer.md#blendchannel) | [L238](../../src/lib/graphics/framebuffer.c#L238) | — |
| [`framebuffer_blit_rgb565`](framebuffer.md#framebuffer_blit_rgb565) | [L255](../../src/lib/graphics/framebuffer.c#L255) | [L64](../../src/lib/graphics/framebuffer.h#L64) |
| [`framebuffer_blit_rgba4444_alpha`](framebuffer.md#framebuffer_blit_rgba4444_alpha) | [L344](../../src/lib/graphics/framebuffer.c#L344) | [L84](../../src/lib/graphics/framebuffer.h#L84) |
| [`framebuffer_text`](../playback-review.md#framebuffer_text) | [L452](../../src/lib/graphics/framebuffer.c#L452) | [L100](../../src/lib/graphics/framebuffer.h#L100) |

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
| [`themeLoadTexture`](theme.md#themeloadtexture) | [L19](../../src/lib/theme.c#L19) | [L25](../../src/lib/theme.h#L25) |
| [`themeFreeTexture`](theme.md#themefreetexture) | [L68](../../src/lib/theme.c#L68) | [L31](../../src/lib/theme.h#L31) |

### `src/screens/file_browser_screen.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`file_browser_resume`](../002-folder-playback.md#file_browser_resume) | [L51](../../src/screens/file_browser_screen.c#L51) | [L25](../../src/screens/file_browser_screen.h#L25) |
| [`compare_entries`](../002-folder-playback.md#compare_entries) | [L65](../../src/screens/file_browser_screen.c#L65) | — |
| [`file_browser_open`](../002-folder-playback.md#file_browser_open) | [L79](../../src/screens/file_browser_screen.c#L79) | [L17](../../src/screens/file_browser_screen.h#L17) |
| [`play_selection`](../002-folder-playback.md#play_selection) | [L140](../../src/screens/file_browser_screen.c#L140) | — |
| [`file_browser_screen_update`](../002-folder-playback.md#file_browser_screen_update) | [L162](../../src/screens/file_browser_screen.c#L162) | [L34](../../src/screens/file_browser_screen.h#L34) |
| [`file_browser_screen_render`](../002-folder-playback.md#file_browser_screen_render) | [L214](../../src/screens/file_browser_screen.c#L214) | [L41](../../src/screens/file_browser_screen.h#L41) |

### `src/screens/home_screen.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`home_screen_render`](../playback-review.md#home_screen_render) | [L29](../../src/screens/home_screen.c#L29) | [L13](../../src/screens/home_screen.h#L13) |

### `src/screens/now_playing.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`now_playing_poll`](../003-device-status.md#now_playing_poll) | [L37](../../src/screens/now_playing.c#L37) | [L15](../../src/screens/now_playing.h#L15) |
| [`now_playing_update`](../003-now-playing.md#now_playing_update) | [L63](../../src/screens/now_playing.c#L63) | [L25](../../src/screens/now_playing.h#L25) |
| [`draw_cover`](../003-now-playing.md#draw_cover) | [L96](../../src/screens/now_playing.c#L96) | — |
| [`draw_progress`](../003-now-playing.md#draw_progress) | [L116](../../src/screens/now_playing.c#L116) | — |
| [`draw_device_status`](../003-device-status.md#draw_device_status) | [L140](../../src/screens/now_playing.c#L140) | — |
| [`now_playing_render`](../003-now-playing.md#now_playing_render) | [L169](../../src/screens/now_playing.c#L169) | [L34](../../src/screens/now_playing.h#L34) |

### `src/state/app_state.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`setActiveScreen`](startup.md#setactivescreen) | [L18](../../src/state/app_state.c#L18) | [L21](../../src/state/app_state.h#L21) |
| [`getActiveScreen`](startup.md#getactivescreen) | [L27](../../src/state/app_state.c#L27) | [L27](../../src/state/app_state.h#L27) |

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
| [`load_home_texture`](theme.md#load_home_texture) | [L37](../../src/state/theme.c#L37) | — |
| [`initThemeState`](theme.md#initthemestate) | [L60](../../src/state/theme.c#L60) | [L16](../../src/state/theme.h#L16) |
| [`getHomeBackgroundTexture`](theme.md#gethomebackgroundtexture) | [L89](../../src/state/theme.c#L89) | [L23](../../src/state/theme.h#L23) |
| [`getHomeMenuBackgroundTexture`](theme.md#gethomemenubackgroundtexture) | [L99](../../src/state/theme.c#L99) | [L30](../../src/state/theme.h#L30) |
| [`freeThemeState`](theme.md#freethemestate) | [L107](../../src/state/theme.c#L107) | [L35](../../src/state/theme.h#L35) |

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

### `tests/check-build.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`make`](check-build.md#make) | [L12](../../tests/check-build.py#L12) | — |
| [`files`](check-build.md#files) | [L22](../../tests/check-build.py#L22) | — |

### `tests/ppsspp-navigation.mjs`

| Function review | Source | Header |
| --- | --- | --- |
| [`request`](../003-playback-tests.md#request) | [L20](../../tests/ppsspp-navigation.mjs#L20) | — |
| [`capture`](../003-playback-tests.md#capture) | [L46](../../tests/ppsspp-navigation.mjs#L46) | — |
| [`press`](../003-playback-tests.md#press) | [L89](../../tests/ppsspp-navigation.mjs#L89) | — |
| [`log`](../003-playback-tests.md#log) | [L100](../../tests/ppsspp-navigation.mjs#L100) | — |
| [`outputs`](../003-playback-tests.md#outputs) | [L106](../../tests/ppsspp-navigation.mjs#L106) | — |
| [`checkTone`](../003-playback-tests.md#checktone) | [L121](../../tests/ppsspp-navigation.mjs#L121) | — |
| [`releases`](../003-playback-tests.md#releases) | [L142](../../tests/ppsspp-navigation.mjs#L142) | — |
| [`checkAlbum`](../003-playback-tests.md#checkalbum) | [L161](../../tests/ppsspp-navigation.mjs#L161) | — |
| [`checkFolders`](../003-playback-tests.md#checkfolders) | [L191](../../tests/ppsspp-navigation.mjs#L191) | — |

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
