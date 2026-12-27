# Function index

Start with an action you recognize. Each link below opens one explanation.
Expand **Read the full function** to see the code alongside it.

### What happens when I press Cross?

1. [Main](../003-now-playing.md#main) asks
   [which actions just arrived](controls.md#controls_read).
   The [button example](../conventions.md#check-an-explanation-by-hand)
   shows why holding Cross cannot press it twice.
2. In **Browse**, Cross [opens the highlighted folder](../002-folder-playback.md#file_browser_open).
   On the [current playing or paused file](../002-folder-playback.md#can_toggle_selected),
   Cross pauses or resumes. For another song it [chooses the row](../002-folder-playback.md#file_browser_screen_update)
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
| How does the player choose between MP3, AAC, FLAC, WMA and WAV? | [Detection](../playback-review.md#audio_probe), [decode and output](../playback-review.md#one-output-path) and [the CPU warning](../003-now-playing.md#song_badges) |
| Which file feeds each VRAM page? | [Startup files](framebuffer.md#load_theme) and [tab changes](framebuffer.md#select_backgrounds) |
| How do the folder, note and MP3 badge change on selection? | [Packing the variant](asset-tools.md#prepare) and [choosing the row](../002-folder-playback.md#file_browser_screen_render) |
| Where do dark themes set text colors? | [Ten theme colors](asset-tools.md#colors) |
| How do we catch a redundant upload? | [Emulator padding check](../003-playback-tests.md#checktabs) |
| How does the highlight follow a song? | [One stored strip, different screen rows](framebuffer.md#framebuffer_background) |
| Where do the two framebuffer margins go? | [VRAM map and memory budget](framebuffer.md#where-circle-lives) |
| How does the GE combine two pixel formats? | [Texture reads and framebuffer writes](framebuffer.md#source-and-destination-formats) |
| What happens to an icon when we swap buffers? | [One frame from Pause to the LCD](framebuffer.md#one-frame-from-pause-to-the-lcd) |
| How does the same song reopen silently? | [Bookmark and restart](../003-now-playing.md#return-to-the-last-song) and [packet lookup](../playback-review.md#resume_start) |
| Where do the screen coordinates come from? | [Browse rows](../002-folder-playback.md#file_browser_screen_render) and [Now Playing regions](../003-now-playing.md#now_playing_render) |
| Why did the cover and tags flash between songs? | [Two requests for one song](../003-now-playing.md#two-requests-for-one-song) and [one shared picture](../006-artwork.md#when-do-we-decode-again) |
| Why does Next still play my album when I browse elsewhere? | [The two folder lists](../002-folder-playback.md#folder_queue_scan_target) |
| How do MP3 bytes become sound and elapsed seconds? | [One piece of audio](../playback-review.md#output_track) |
| Why does a small picture need a loop that repeats rows? | [A two-row cover](../006-artwork.md#sample_row) |
| How does the PSP draw the letter A? | [The shared image of letters](framebuffer.md#prepare_font) |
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
| [`service_sleep`](../003-now-playing.md#service_sleep) | [L68](../../src/main.c#L68) | — |
| [`update_current_screen`](../003-now-playing.md#update_current_screen) | [L128](../../src/main.c#L128) | — |
| [`render_current_screen`](../003-now-playing.md#render_current_screen) | [L208](../../src/main.c#L208) | — |
| [`main`](../003-now-playing.md#main) | [L233](../../src/main.c#L233) | — |

### `src/audio/folder_queue.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`folder_queue_scan_target`](../002-folder-playback.md#folder_queue_scan_target) | [L56](../../src/audio/folder_queue.c#L56) | [L28](../../src/audio/folder_queue.h#L28) |
| [`folder_queue_prepare_demo`](../003-now-playing.md#folder_queue_prepare_demo) | [L72](../../src/audio/folder_queue.c#L72) | [L39](../../src/audio/folder_queue.h#L39) |
| [`folder_queue_path`](../002-folder-playback.md#folder_queue_path) | [L94](../../src/audio/folder_queue.c#L94) | [L57](../../src/audio/folder_queue.h#L57) |
| [`play_track`](../002-folder-playback.md#play_track) | [L122](../../src/audio/folder_queue.c#L122) | — |
| [`folder_queue_play`](../003-now-playing.md#folder_queue_play) | [L166](../../src/audio/folder_queue.c#L166) | [L47](../../src/audio/folder_queue.h#L47) |
| [`folder_queue_matches`](../002-folder-playback.md#folder_queue_matches) | [L183](../../src/audio/folder_queue.c#L183) | [L70](../../src/audio/folder_queue.h#L70) |
| [`folder_queue_select`](../002-folder-playback.md#folder_queue_select) | [L209](../../src/audio/folder_queue.c#L209) | [L83](../../src/audio/folder_queue.h#L83) |
| [`folder_queue_start`](../002-folder-playback.md#folder_queue_start) | [L247](../../src/audio/folder_queue.c#L247) | [L98](../../src/audio/folder_queue.h#L98) |
| [`folder_queue_skip`](../002-folder-playback.md#folder_queue_skip) | [L277](../../src/audio/folder_queue.c#L277) | [L113](../../src/audio/folder_queue.h#L113) |

### `src/audio/mp3_player.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`wait_for_playback`](../playback-review.md#wait_for_playback) | [L73](../../src/audio/mp3_player.c#L73) | — |
| [`output_track`](../playback-review.md#output_track) | [L112](../../src/audio/mp3_player.c#L112) | — |
| [`recover_position`](../playback-review.md#recover_position) | [L186](../../src/audio/mp3_player.c#L186) | — |
| [`audio_thread`](../playback-review.md#audio_thread) | [L229](../../src/audio/mp3_player.c#L229) | — |
| [`collect_worker`](../playback-review.md#collect_worker) | [L284](../../src/audio/mp3_player.c#L284) | — |
| [`start_worker`](../playback-review.md#start_worker) | [L304](../../src/audio/mp3_player.c#L304) | — |
| [`mp3_update`](../playback-review.md#mp3_update) | [L352](../../src/audio/mp3_player.c#L352) | [L72](../../src/audio/mp3_player.h#L72) |
| [`mp3_stop`](../playback-review.md#mp3_stop) | [L404](../../src/audio/mp3_player.c#L404) | [L62](../../src/audio/mp3_player.h#L62) |
| [`mp3_shutdown`](../playback-review.md#mp3_shutdown) | [L423](../../src/audio/mp3_player.c#L423) | [L82](../../src/audio/mp3_player.h#L82) |
| [`mp3_play`](../playback-review.md#mp3_play) | [L452](../../src/audio/mp3_player.c#L452) | [L43](../../src/audio/mp3_player.h#L43) |
| [`mp3_toggle_pause`](../playback-review.md#mp3_toggle_pause) | [L500](../../src/audio/mp3_player.c#L500) | [L53](../../src/audio/mp3_player.h#L53) |
| [`mp3_state`](../playback-review.md#mp3_state) | [L524](../../src/audio/mp3_player.c#L524) | [L93](../../src/audio/mp3_player.h#L93) |
| [`mp3_seconds`](../playback-review.md#mp3_seconds) | [L538](../../src/audio/mp3_player.c#L538) | [L105](../../src/audio/mp3_player.h#L105) |
| [`mp3_name`](../playback-review.md#mp3_name) | [L559](../../src/audio/mp3_player.c#L559) | [L117](../../src/audio/mp3_player.h#L117) |

### `src/audio/cover.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`read_cover`](../006-artwork.md#read_cover) | [L204](../../src/audio/cover.c#L204) | — |
| [`make_cover`](../006-artwork.md#make_cover) | [L272](../../src/audio/cover.c#L272) | — |
| [`save_cover`](../006-artwork.md#save_cover) | [L231](../../src/audio/cover.c#L231) | — |
| [`index_covers`](../006-artwork.md#index_covers) | [L132](../../src/audio/cover.c#L132) | — |
| [`remember_cover`](../006-artwork.md#remember_cover) | [L170](../../src/audio/cover.c#L170) | — |
| [`cover_hash`](../006-artwork.md#cover_hash) | [L110](../../src/audio/cover.c#L110) | — |
| [`cover_load`](../006-artwork.md#cover_load) | [L325](../../src/audio/cover.c#L325) | [L64](../../src/audio/cover.h#L64) |

### `src/codecs/artwork.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`module_start`](../006-artwork.md#module_start) | [L568](../../src/codecs/artwork.c#L568) | — |
| [`read_artwork`](../006-artwork.md#read_artwork) | [L520](../../src/codecs/artwork.c#L520) | — |
| [`module_stop`](../006-artwork.md#module_stop) | [L590](../../src/codecs/artwork.c#L590) | — |
| [`prepare_crop`](../006-artwork.md#prepare_crop) | [L78](../../src/codecs/artwork.c#L78) | — |
| [`sample_row`](../006-artwork.md#sample_row) | [L163](../../src/codecs/artwork.c#L163) | — |
| [`cover_pixel`](../006-artwork.md#cover_pixel) | [L123](../../src/codecs/artwork.c#L123) | — |
| [`decode_jpeg`](../006-artwork.md#decode_jpeg) | [L290](../../src/codecs/artwork.c#L290) | — |
| [`jpeg_error`](../006-artwork.md#jpeg_error) | [L211](../../src/codecs/artwork.c#L211) | — |
| [`jpeg_progress`](../006-artwork.md#jpeg_progress) | [L230](../../src/codecs/artwork.c#L230) | — |
| [`cmyk_to_rgb`](../006-artwork.md#cmyk_to_rgb) | [L255](../../src/codecs/artwork.c#L255) | — |
| [`decode_png`](../006-artwork.md#decode_png) | [L425](../../src/codecs/artwork.c#L425) | — |

### `src/audio/audio_format.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`audio_format`](../playback-review.md#audio_format) | [L28](../../src/audio/audio_format.c#L28) | [L95](../../src/audio/audio_format.h#L95) |
| [`audio_little_word`](../playback-review.md#audio_little_word) | [L63](../../src/audio/audio_format.c#L63) | [L120](../../src/audio/audio_format.h#L120) |
| [`wave_header`](../playback-review.md#wave_header) | [L207](../../src/audio/audio_format.c#L207) | — |
| [`asf_short`](../playback-review.md#asf_short) | [L262](../../src/audio/audio_format.c#L262) | — |
| [`asf_text`](../playback-review.md#asf_text) | [L279](../../src/audio/audio_format.c#L279) | — |
| [`asf_credits`](../playback-review.md#asf_credits) | [L311](../../src/audio/audio_format.c#L311) | — |
| [`audio_wma`](../playback-review.md#audio_wma) | [L378](../../src/audio/audio_format.c#L378) | [L84](../../src/audio/audio_format.h#L84) |
| [`adts_rate`](../playback-review.md#adts_rate) | [L459](../../src/audio/audio_format.c#L459) | — |
| [`adts_packet`](../playback-review.md#adts_packet) | [L489](../../src/audio/audio_format.c#L489) | [L65](../../src/audio/audio_format.h#L65) |
| [`audio_atrac`](../playback-review.md#audio_atrac) | [L86](../../src/audio/audio_format.c#L86) | [L46](../../src/audio/audio_format.h#L46) |
| [`audio_probe`](../playback-review.md#audio_probe) | [L520](../../src/audio/audio_format.c#L520) | [L109](../../src/audio/audio_format.h#L109) |

### `src/audio/m4a.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`big_word`](../aac-playback.md#big_word) | [L35](../../src/audio/m4a.c#L35) | — |
| [`child`](../aac-playback.md#child) | [L52](../../src/audio/m4a.c#L52) | — |
| [`prefix`](../aac-playback.md#prefix) | [L85](../../src/audio/m4a.c#L85) | — |
| [`aac_rate`](../aac-playback.md#aac_rate) | [L103](../../src/audio/m4a.c#L103) | — |
| [`credit`](../aac-playback.md#credit) | [L161](../../src/audio/m4a.c#L161) | — |
| [`m4a_header`](../aac-playback.md#m4a_header) | [L195](../../src/audio/m4a.c#L195) | [L38](../../src/audio/m4a.h#L38) |
| [`packet_size`](../aac-playback.md#packet_size) | [L270](../../src/audio/m4a.c#L270) | — |
| [`m4a_position`](../aac-playback.md#m4a_position) | [L322](../../src/audio/m4a.c#L322) | [L52](../../src/audio/m4a.h#L52) |
| [`m4a_packet`](../aac-playback.md#m4a_packet) | [L350](../../src/audio/m4a.c#L350) | [L66](../../src/audio/m4a.h#L66) |

### `src/codecs/aac.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`aac_decode`](../aac-playback.md#aac_decode) | [L45](../../src/codecs/aac.c#L45) | — |
| [`module_start`](../aac-playback.md#module_start) | [L78](../../src/codecs/aac.c#L78) | — |
| [`module_stop`](../aac-playback.md#module_stop) | [L109](../../src/codecs/aac.c#L109) | — |

### `src/codecs/at3.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`atrac_decode`](../atrac-playback.md#atrac_decode) | [L74](../../src/codecs/at3.c#L74) | — |
| [`module_start`](../atrac-playback.md#module_start) | [L112](../../src/codecs/at3.c#L112) | — |
| [`module_stop`](../atrac-playback.md#module_stop) | [L145](../../src/codecs/at3.c#L145) | — |

### `src/codecs/at1.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`prepare`](../minidisc.md#prepare) | [L73](../../src/codecs/at1.c#L73) | — |
| [`rotate`](../minidisc.md#rotate) | [L120](../../src/codecs/at1.c#L120) | — |
| [`synthesize`](../minidisc.md#synthesize) | [L138](../../src/codecs/at1.c#L138) | — |
| [`join_bands`](../minidisc.md#join_bands) | [L208](../../src/codecs/at1.c#L208) | — |
| [`bits`](../minidisc.md#bits) | [L243](../../src/codecs/at1.c#L243) | — |
| [`unpack`](../minidisc.md#unpack) | [L264](../../src/codecs/at1.c#L264) | — |
| [`render`](../minidisc.md#render) | [L331](../../src/codecs/at1.c#L331) | — |
| [`at1_decode`](../minidisc.md#at1_decode) | [L370](../../src/codecs/at1.c#L370) | — |
| [`module_start`](../minidisc.md#module_start) | [L390](../../src/codecs/at1.c#L390) | — |
| [`module_stop`](../minidisc.md#module_stop) | [L413](../../src/codecs/at1.c#L413) | — |

### `tests/check-atrac1.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`main`](../minidisc.md#main) | [L28](../../tests/check-atrac1.c#L28) | — |

### `src/codecs/wml.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`module_start`](../wma-startup.md#module_start) | [L36](../../src/codecs/wml.c#L36) | — |
| [`module_stop`](../wma-startup.md#module_stop) | [L59](../../src/codecs/wml.c#L59) | — |

### `src/codecs/wma.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`wma_bytes`](../wma-playback.md#wma_bytes) | [L65](../../src/codecs/wma.c#L65) | — |
| [`wma_seek`](../wma-playback.md#wma_seek) | [L83](../../src/codecs/wma.c#L83) | — |
| [`wma_close`](../wma-playback.md#wma_close) | [L99](../../src/codecs/wma.c#L99) | — |
| [`wma_fill`](../wma-playback.md#wma_fill) | [L120](../../src/codecs/wma.c#L120) | — |
| [`wma_read`](../wma-playback.md#wma_read) | [L168](../../src/codecs/wma.c#L168) | — |
| [`wma_open`](../wma-playback.md#wma_open) | [L201](../../src/codecs/wma.c#L201) | — |
| [`module_start`](../wma-playback.md#module_start) | [L252](../../src/codecs/wma.c#L252) | — |
| [`module_stop`](../wma-playback.md#module_stop) | [L277](../../src/codecs/wma.c#L277) | — |

### `src/codecs/flac.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`flac_header`](../playback-review.md#flac_header) | [L54](../../src/codecs/flac.c#L54) | — |
| [`flac_frame`](../playback-review.md#flac_frame) | [L81](../../src/codecs/flac.c#L81) | — |
| [`flac_open`](../playback-review.md#flac_open) | [L128](../../src/codecs/flac.c#L128) | — |
| [`flac_read`](../playback-review.md#flac_read) | [L160](../../src/codecs/flac.c#L160) | — |
| [`flac_command`](../playback-review.md#flac_command) | [L210](../../src/codecs/flac.c#L210) | — |
| [`module_start`](../playback-review.md#module_start) | [L244](../../src/codecs/flac.c#L244) | — |
| [`module_stop`](../playback-review.md#module_stop) | [L266](../../src/codecs/flac.c#L266) | — |
| [`flac_error`](../playback-review.md#flac_error) | [L109](../../src/codecs/flac.c#L109) | — |

### `src/audio/pcm_reader.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`pcm_init`](../playback-review.md#pcm_init) | [L86](../../src/audio/pcm_reader.c#L86) | [L25](../../src/audio/pcm_reader.h#L25) |
| [`pcm_release`](../playback-review.md#pcm_release) | [L112](../../src/audio/pcm_reader.c#L112) | [L34](../../src/audio/pcm_reader.h#L34) |
| [`load_flac`](../playback-review.md#load_flac) | [L148](../../src/audio/pcm_reader.c#L148) | — |
| [`release_service`](../playback-review.md#release_service) | [L183](../../src/audio/pcm_reader.c#L183) | — |
| [`start_service`](../playback-review.md#start_service) | [L212](../../src/audio/pcm_reader.c#L212) | — |
| [`prepare_wma`](../playback-review.md#prepare_wma) | [L247](../../src/audio/pcm_reader.c#L247) | — |
| [`pcm_shutdown`](../playback-review.md#pcm_shutdown) | [L281](../../src/audio/pcm_reader.c#L281) | [L43](../../src/audio/pcm_reader.h#L43) |
| [`open_wma`](../playback-review.md#open_wma) | [L302](../../src/audio/pcm_reader.c#L302) | — |
| [`open_atrac`](../playback-review.md#open_atrac) | [L352](../../src/audio/pcm_reader.c#L352) | — |
| [`open_aac`](../playback-review.md#open_aac) | [L407](../../src/audio/pcm_reader.c#L407) | — |
| [`read_aac`](../playback-review.md#read_aac) | [L468](../../src/audio/pcm_reader.c#L468) | — |
| [`pcm_close`](../playback-review.md#pcm_close) | [L492](../../src/audio/pcm_reader.c#L492) | [L79](../../src/audio/pcm_reader.h#L79) |
| [`pcm_open`](../playback-review.md#pcm_open) | [L523](../../src/audio/pcm_reader.c#L523) | [L57](../../src/audio/pcm_reader.h#L57) |
| [`pcm_read`](../playback-review.md#pcm_read) | [L572](../../src/audio/pcm_reader.c#L572) | [L70](../../src/audio/pcm_reader.h#L70) |

### `src/audio/decoder.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`stream_start`](../playback-review.md#stream_start) | [L82](../../src/audio/decoder.c#L82) | — |
| [`resume_start`](../playback-review.md#resume_start) | [L142](../../src/audio/decoder.c#L142) | — |
| [`refill`](../playback-review.md#refill) | [L215](../../src/audio/decoder.c#L215) | — |
| [`decoder_close`](../playback-review.md#decoder_close) | [L258](../../src/audio/decoder.c#L258) | [L76](../../src/audio/decoder.h#L76) |
| [`decoder_open`](../playback-review.md#decoder_open) | [L301](../../src/audio/decoder.c#L301) | [L43](../../src/audio/decoder.h#L43) |
| [`decoder_read`](../playback-review.md#decoder_read) | [L452](../../src/audio/decoder.c#L452) | [L67](../../src/audio/decoder.h#L67) |

### `src/audio/audio_output.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`audio_output_close`](../playback-review.md#audio_output_close) | [L32](../../src/audio/audio_output.c#L32) | [L55](../../src/audio/audio_output.h#L55) |
| [`audio_output_write`](../playback-review.md#audio_output_write) | [L69](../../src/audio/audio_output.c#L69) | [L40](../../src/audio/audio_output.h#L40) |

### `src/audio/track_info.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`read_size`](../003-now-playing.md#read_size) | [L38](../../src/audio/track_info.c#L38) | — |
| [`decode_label`](../003-now-playing.md#decode_label) | [L69](../../src/audio/track_info.c#L69) | — |
| [`read_tags`](../003-now-playing.md#read_tags) | [L132](../../src/audio/track_info.c#L132) | — |
| [`track_info_defaults`](../003-now-playing.md#track_info_defaults) | [L326](../../src/audio/track_info.c#L326) | [L42](../../src/audio/track_info.h#L42) |
| [`read_credits`](../003-now-playing.md#read_credits) | [L207](../../src/audio/track_info.c#L207) | — |
| [`find_credits`](../003-now-playing.md#find_credits) | [L285](../../src/audio/track_info.c#L285) | — |
| [`track_info_load`](../003-now-playing.md#track_info_load) | [L356](../../src/audio/track_info.c#L356) | [L63](../../src/audio/track_info.h#L63) |

### `src/files/file_worker.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`compare_entries`](../005-file-worker.md#compare_entries) | [L73](../../src/files/file_worker.c#L73) | — |
| [`scan_folder`](../005-file-worker.md#scan_folder) | [L102](../../src/files/file_worker.c#L102) | — |
| [`file_thread`](../005-file-worker.md#file_thread) | [L243](../../src/files/file_worker.c#L243) | — |
| [`file_worker_start`](../005-file-worker.md#file_worker_start) | [L296](../../src/files/file_worker.c#L296) | [L37](../../src/files/file_worker.h#L37) |
| [`file_worker_cancel_scan`](../005-file-worker.md#file_worker_cancel_scan) | [L334](../../src/files/file_worker.c#L334) | [L60](../../src/files/file_worker.h#L60) |
| [`file_worker_scan`](../005-file-worker.md#file_worker_scan) | [L353](../../src/files/file_worker.c#L353) | [L51](../../src/files/file_worker.h#L51) |
| [`file_worker_track`](../005-file-worker.md#file_worker_track) | [L378](../../src/files/file_worker.c#L378) | [L74](../../src/files/file_worker.h#L74) |
| [`file_worker_poll`](../005-file-worker.md#file_worker_poll) | [L410](../../src/files/file_worker.c#L410) | [L86](../../src/files/file_worker.h#L86) |
| [`file_worker_shutdown`](../005-file-worker.md#file_worker_shutdown) | [L480](../../src/files/file_worker.c#L480) | [L96](../../src/files/file_worker.h#L96) |

### `src/input/controls.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`controls_hold_phase`](controls.md#controls_hold_phase) | [L34](../../src/input/controls.c#L34) | [L57](../../src/input/controls.h#L57) |
| [`controls_read`](controls.md#controls_read) | [L59](../../src/input/controls.c#L59) | [L72](../../src/input/controls.h#L72) |

### `src/lib/graphics/framebuffer.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`prepare_font`](framebuffer.md#prepare_font) | [L289](../../src/lib/graphics/framebuffer.c#L289) | — |
| [`finish_list`](framebuffer.md#finish_list) | [L336](../../src/lib/graphics/framebuffer.c#L336) | — |
| [`read_atlas`](framebuffer.md#read_atlas) | [L355](../../src/lib/graphics/framebuffer.c#L355) | — |
| [`upload_page`](framebuffer.md#upload_page) | [L399](../../src/lib/graphics/framebuffer.c#L399) | — |
| [`load_theme`](framebuffer.md#load_theme) | [L439](../../src/lib/graphics/framebuffer.c#L439) | — |
| [`reserve_draw`](framebuffer.md#reserve_draw) | [L485](../../src/lib/graphics/framebuffer.c#L485) | — |
| [`framebuffer_rgb`](framebuffer.md#framebuffer_rgb) | [L509](../../src/lib/graphics/framebuffer.c#L509) | [L150](../../src/lib/graphics/framebuffer.h#L150) |
| [`framebuffer_begin_frame`](framebuffer.md#framebuffer_begin_frame) | [L524](../../src/lib/graphics/framebuffer.c#L524) | [L175](../../src/lib/graphics/framebuffer.h#L175) |
| [`framebuffer_init`](framebuffer.md#framebuffer_init) | [L551](../../src/lib/graphics/framebuffer.c#L551) | [L166](../../src/lib/graphics/framebuffer.h#L166) |
| [`framebuffer_swap_buffers`](framebuffer.md#framebuffer_swap_buffers) | [L623](../../src/lib/graphics/framebuffer.c#L623) | [L201](../../src/lib/graphics/framebuffer.h#L201) |
| [`framebuffer_shutdown`](framebuffer.md#framebuffer_shutdown) | [L650](../../src/lib/graphics/framebuffer.c#L650) | [L185](../../src/lib/graphics/framebuffer.h#L185) |
| [`framebuffer_clear`](framebuffer.md#framebuffer_clear) | [L679](../../src/lib/graphics/framebuffer.c#L679) | [L211](../../src/lib/graphics/framebuffer.h#L211) |
| [`framebuffer_fill_rect`](framebuffer.md#framebuffer_fill_rect) | [L708](../../src/lib/graphics/framebuffer.c#L708) | [L227](../../src/lib/graphics/framebuffer.h#L227) |
| [`bind_page`](framebuffer.md#bind_page) | [L760](../../src/lib/graphics/framebuffer.c#L760) | — |
| [`write_sprite`](framebuffer.md#write_sprite) | [L821](../../src/lib/graphics/framebuffer.c#L821) | — |
| [`framebuffer_draw_region`](framebuffer.md#framebuffer_draw_region) | [L854](../../src/lib/graphics/framebuffer.c#L854) | [L250](../../src/lib/graphics/framebuffer.h#L250) |
| [`select_backgrounds`](framebuffer.md#select_backgrounds) | [L921](../../src/lib/graphics/framebuffer.c#L921) | — |
| [`framebuffer_background`](framebuffer.md#framebuffer_background) | [L980](../../src/lib/graphics/framebuffer.c#L980) | [L98](../../src/lib/graphics/framebuffer.h#L98) |
| [`framebuffer_icon`](framebuffer.md#framebuffer_icon) | [L1006](../../src/lib/graphics/framebuffer.c#L1006) | [L135](../../src/lib/graphics/framebuffer.h#L135) |
| [`framebuffer_text`](framebuffer.md#framebuffer_text) | [L1051](../../src/lib/graphics/framebuffer.c#L1051) | [L265](../../src/lib/graphics/framebuffer.h#L265) |

### `src/lib/init_subsystems/psp_callbacks.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`exit_callback`](../playback-review.md#exit_callback) | [L110](../../src/lib/init_subsystems/psp_callbacks.c#L110) | — |
| [`power_callback`](../playback-review.md#power_callback) | [L44](../../src/lib/init_subsystems/psp_callbacks.c#L44) | — |
| [`psp_take_power_events`](../playback-review.md#psp_take_power_events) | [L87](../../src/lib/init_subsystems/psp_callbacks.c#L87) | [L29](../../src/lib/init_subsystems/psp_callbacks.h#L29) |
| [`callback_thread`](../playback-review.md#callback_thread) | [L135](../../src/lib/init_subsystems/psp_callbacks.c#L135) | — |
| [`psp_setup_callbacks`](../playback-review.md#psp_setup_callbacks) | [L172](../../src/lib/init_subsystems/psp_callbacks.c#L172) | [L41](../../src/lib/init_subsystems/psp_callbacks.h#L41) |
| [`psp_exit_requested`](../playback-review.md#psp_exit_requested) | [L196](../../src/lib/init_subsystems/psp_callbacks.c#L196) | [L52](../../src/lib/init_subsystems/psp_callbacks.h#L52) |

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

### `src/screens/file_browser_screen.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`file_browser_resume`](../002-folder-playback.md#file_browser_resume) | [L71](../../src/screens/file_browser_screen.c#L71) | [L60](../../src/screens/file_browser_screen.h#L60) |
| [`file_browser_open`](../002-folder-playback.md#file_browser_open) | [L83](../../src/screens/file_browser_screen.c#L83) | [L28](../../src/screens/file_browser_screen.h#L28) |
| [`file_browser_accept`](../002-folder-playback.md#file_browser_accept) | [L104](../../src/screens/file_browser_screen.c#L104) | [L40](../../src/screens/file_browser_screen.h#L40) |
| [`file_browser_ready`](../002-folder-playback.md#file_browser_ready) | [L125](../../src/screens/file_browser_screen.c#L125) | [L51](../../src/screens/file_browser_screen.h#L51) |
| [`can_toggle_selected`](../002-folder-playback.md#can_toggle_selected) | [L142](../../src/screens/file_browser_screen.c#L142) | — |
| [`file_browser_screen_update`](../002-folder-playback.md#file_browser_screen_update) | [L164](../../src/screens/file_browser_screen.c#L164) | [L73](../../src/screens/file_browser_screen.h#L73) |
| [`file_browser_screen_render`](../002-folder-playback.md#file_browser_screen_render) | [L266](../../src/screens/file_browser_screen.c#L266) | [L84](../../src/screens/file_browser_screen.h#L84) |

### `src/screens/tab_bar.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`tab_bar_render`](../003-now-playing.md#tab_bar_render) | [L36](../../src/screens/tab_bar.c#L36) | [L24](../../src/screens/tab_bar.h#L24) |

### `src/screens/song_badges.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`song_badges`](../003-now-playing.md#song_badges) | [L27](../../src/screens/song_badges.c#L27) | [L26](../../src/screens/song_badges.h#L26) |

### `src/screens/now_playing.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`now_playing_poll`](../003-device-status.md#now_playing_poll) | [L61](../../src/screens/now_playing.c#L61) | [L29](../../src/screens/now_playing.h#L29) |
| [`now_playing_update`](../003-now-playing.md#now_playing_update) | [L104](../../src/screens/now_playing.c#L104) | [L41](../../src/screens/now_playing.h#L41) |
| [`draw_cover`](../003-now-playing.md#draw_cover) | [L165](../../src/screens/now_playing.c#L165) | — |
| [`draw_progress`](../003-now-playing.md#draw_progress) | [L205](../../src/screens/now_playing.c#L205) | — |
| [`draw_device_status`](../003-device-status.md#draw_device_status) | [L252](../../src/screens/now_playing.c#L252) | — |
| [`now_playing_render`](../003-now-playing.md#now_playing_render) | [L324](../../src/screens/now_playing.c#L324) | [L54](../../src/screens/now_playing.h#L54) |

### `src/state/session.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`session_scan`](../003-now-playing.md#session_scan) | [L51](../../src/state/session.c#L51) | [L26](../../src/state/session.h#L26) |
| [`session_restore`](../003-now-playing.md#session_restore) | [L99](../../src/state/session.c#L99) | [L37](../../src/state/session.h#L37) |
| [`session_remember`](../003-now-playing.md#session_remember) | [L139](../../src/state/session.c#L139) | [L45](../../src/state/session.h#L45) |
| [`session_save`](../003-now-playing.md#session_save) | [L153](../../src/state/session.c#L153) | [L53](../../src/state/session.h#L53) |

### `src/state/settings.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`isSafeThemeName`](settings.md#issafethemename) | [L42](../../src/state/settings.c#L42) | — |
| [`initSettingsState`](settings.md#initsettingsstate) | [L89](../../src/state/settings.c#L89) | [L25](../../src/state/settings.h#L25) |
| [`getActiveThemeName`](settings.md#getactivethemename) | [L153](../../src/state/settings.c#L153) | [L37](../../src/state/settings.h#L37) |

### `tests/psplink/wma_helper.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`module_start`](../wma-probe.md#module_start) | [L38](../../tests/psplink/wma_helper.c#L38) | — |
| [`psplayer_wma_boot_result`](../wma-probe.md#psplayer_wma_boot_result) | [L56](../../tests/psplink/wma_helper.c#L56) | [L20](../../tests/psplink/wma_helper.h#L20) |
| [`module_stop`](../wma-probe.md#module_stop) | [L71](../../tests/psplink/wma_helper.c#L71) | — |

### `tests/psplink/wma_probe.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`test_album`](../wma-probe.md#test_album) | [L602](../../tests/psplink/wma_probe.c#L602) | — |
| [`main`](../wma-probe.md#main) | [L762](../../tests/psplink/wma_probe.c#L762) | — |
| [`workspace`](../wma-probe.md#workspace) | [L146](../../tests/psplink/wma_probe.c#L146) | — |
| [`play_song`](../wma-probe.md#play_song) | [L399](../../tests/psplink/wma_probe.c#L399) | — |
| [`draw_song`](../wma-probe.md#draw_song) | [L318](../../tests/psplink/wma_probe.c#L318) | — |
| [`try_file`](../wma-probe.md#try_file) | [L530](../../tests/psplink/wma_probe.c#L530) | — |
| [`read_bytes`](../wma-probe.md#read_bytes) | [L112](../../tests/psplink/wma_probe.c#L112) | — |
| [`seek_bytes`](../wma-probe.md#seek_bytes) | [L130](../../tests/psplink/wma_probe.c#L130) | — |
| [`decode_packet`](../wma-probe.md#decode_packet) | [L170](../../tests/psplink/wma_probe.c#L170) | — |
| [`collect_tone`](../wma-probe.md#collect_tone) | [L221](../../tests/psplink/wma_probe.c#L221) | — |
| [`show_volume`](../wma-probe.md#show_volume) | [L285](../../tests/psplink/wma_probe.c#L285) | — |
| [`listen_test`](../wma-probe.md#listen_test) | [L723](../../tests/psplink/wma_probe.c#L723) | — |
| [`play_clips`](../wma-probe.md#play_clips) | [L678](../../tests/psplink/wma_probe.c#L678) | — |

### `tests/psplink/power_guard.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`module_start`](../hold-guard.md#module_start) | [L93](../../tests/psplink/power_guard.c#L93) | — |
| [`psplayer_guard_switch`](../hold-guard.md#psplayer_guard_switch) | [L129](../../tests/psplink/power_guard.c#L129) | [L24](../../tests/psplink/power_guard.h#L24) |
| [`guard_query`](../hold-guard.md#guard_query) | [L53](../../tests/psplink/power_guard.c#L53) | — |
| [`module_stop`](../hold-guard.md#module_stop) | [L110](../../tests/psplink/power_guard.c#L110) | — |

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
| [`run`](../001-development-tools/session-review.md#run) | [L136](../../scripts/psplink-session.py#L136) | — |
| [`main`](../001-development-tools/session-review.md#main) | [L168](../../scripts/psplink-session.py#L168) | — |

### `scripts/runtime_assets.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`digest`](asset-tools.md#digest) | [L21](../../scripts/runtime_assets.py#L21) | — |
| [`texture`](asset-tools.md#texture) | [L25](../../scripts/runtime_assets.py#L25) | — |
| [`backgrounds`](asset-tools.md#backgrounds) | [L62](../../scripts/runtime_assets.py#L62) | — |
| [`pack_background`](asset-tools.md#pack_background) | [L112](../../scripts/runtime_assets.py#L112) | — |
| [`colors`](asset-tools.md#colors) | [L149](../../scripts/runtime_assets.py#L149) | — |
| [`prepare`](asset-tools.md#prepare) | [L174](../../scripts/runtime_assets.py#L174) | — |
| [`install`](asset-tools.md#install) | [L265](../../scripts/runtime_assets.py#L265) | — |
| [`build`](asset-tools.md#build) | [L297](../../scripts/runtime_assets.py#L297) | — |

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
| [`mp3_play`](app-state-test.md#mp3_play) | [L49](../../tests/check-app-state.c#L49) | — |
| [`mp3_state`](app-state-test.md#mp3_state) | [L69](../../tests/check-app-state.c#L69) | — |
| [`track_info_defaults`](app-state-test.md#track_info_defaults) | [L87](../../tests/check-app-state.c#L87) | — |
| [`file_worker_track`](app-state-test.md#file_worker_track) | [L107](../../tests/check-app-state.c#L107) | — |
| [`main`](app-state-test.md#main) | [L134](../../tests/check-app-state.c#L134) | — |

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
| [`displayStats`](../003-playback-tests.md#displaystats) | [L58](../../tests/ppsspp-navigation.mjs#L58) | — |
| [`capture`](../003-playback-tests.md#capture) | [L78](../../tests/ppsspp-navigation.mjs#L78) | — |
| [`press`](../003-playback-tests.md#press) | [L179](../../tests/ppsspp-navigation.mjs#L179) | — |
| [`log`](../003-playback-tests.md#log) | [L190](../../tests/ppsspp-navigation.mjs#L190) | — |
| [`outputs`](../003-playback-tests.md#outputs) | [L196](../../tests/ppsspp-navigation.mjs#L196) | — |
| [`checkTone`](../003-playback-tests.md#checktone) | [L211](../../tests/ppsspp-navigation.mjs#L211) | — |
| [`releases`](../003-playback-tests.md#releases) | [L235](../../tests/ppsspp-navigation.mjs#L235) | — |
| [`checkDecoder`](../003-playback-tests.md#checkdecoder) | [L355](../../tests/ppsspp-navigation.mjs#L355) | — |
| [`checkFileWorker`](../003-playback-tests.md#checkfileworker) | [L386](../../tests/ppsspp-navigation.mjs#L386) | — |
| [`checkWorker`](../003-playback-tests.md#checkworker) | [L413](../../tests/ppsspp-navigation.mjs#L413) | — |
| [`checkExit`](../003-playback-tests.md#checkexit) | [L447](../../tests/ppsspp-navigation.mjs#L447) | — |
| [`checkAlbum`](../003-playback-tests.md#checkalbum) | [L475](../../tests/ppsspp-navigation.mjs#L475) | — |
| [`checkTabs`](../003-playback-tests.md#checktabs) | [L522](../../tests/ppsspp-navigation.mjs#L522) | — |
| [`checkResume`](../003-playback-tests.md#checkresume) | [L605](../../tests/ppsspp-navigation.mjs#L605) | — |
| [`checkFormats`](../003-playback-tests.md#checkformats) | [L638](../../tests/ppsspp-navigation.mjs#L638) | — |
| [`checkFolders`](../003-playback-tests.md#checkfolders) | [L715](../../tests/ppsspp-navigation.mjs#L715) | — |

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
