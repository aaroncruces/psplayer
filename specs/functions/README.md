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
   Browse stays open. Press R twice to reach Now Playing.
3. On the demo's **Ready** screen there is already a song selected.
   [Now Playing](../003-now-playing.md#now_playing_update) asks the queue
   to [play that selection](../003-now-playing.md#folder_queue_play).
4. Both ways of starting a song reach [mp3_play](../playback-review.md#mp3_play).
   It saves the filename. The PSP starts a separate
   [audio thread](../playback-review.md#audio_thread) so you can keep
   using the buttons while the song plays.

See [how two .ogg songs reach different decoders](../opus-playback.md#from-cross-to-sound).

### Where do I look next?

| Question | Follow this example |
| --- | --- |
| How does the player choose between Opus, Vorbis, MP3, AAC, FLAC, WMA and WAV? | [Detection](../playback-review.md#audio_probe), [decode and output](../playback-review.md#one-output-path) and [the CPU warning](../003-now-playing.md#song_badges) |
| Which file feeds each VRAM page? | [Startup files](framebuffer.md#load_theme) and [tab changes](framebuffer.md#select_backgrounds) |
| How do the folder, note and MP3 badge change on selection? | [Packing the variant](asset-tools.md#prepare) and [choosing the row](../002-folder-playback.md#file_browser_screen_render) |
| How does Settings become Ajustes? | [Read the dictionary](language.md#read_dictionary) and [apply a language](language.md#language_apply) |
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
| [`service_sleep`](../003-now-playing.md#service_sleep) | [L77](../../src/main.c#L77) | — |
| [`update_current_screen`](../003-now-playing.md#update_current_screen) | [L140](../../src/main.c#L140) | — |
| [`render_current_screen`](../003-now-playing.md#render_current_screen) | [L284](../../src/main.c#L284) | — |
| [`render_art_status`](../003-now-playing.md#render_art_status) | [L243](../../src/main.c#L243) | — |
| [`main`](../003-now-playing.md#main) | [L321](../../src/main.c#L321) | — |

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
| [`read_cover`](../006-artwork.md#read_cover) | [L212](../../src/audio/cover.c#L212) | — |
| [`make_cover`](../006-artwork.md#make_cover) | [L304](../../src/audio/cover.c#L304) | — |
| [`save_cover`](../006-artwork.md#save_cover) | [L240](../../src/audio/cover.c#L240) | — |
| [`index_covers`](../006-artwork.md#index_covers) | [L139](../../src/audio/cover.c#L139) | — |
| [`remember_cover`](../006-artwork.md#remember_cover) | [L177](../../src/audio/cover.c#L177) | — |
| [`cover_hash`](../006-artwork.md#cover_hash) | [L117](../../src/audio/cover.c#L117) | — |
| [`cover_step`](../006-artwork.md#cover_step) | [L499](../../src/audio/cover.c#L499) | [L83](../../src/audio/cover.h#L83) |
| [`cover_has_room`](../006-artwork.md#cover_has_room) | [L283](../../src/audio/cover.c#L283) | — |
| [`fetch_cover`](../006-artwork.md#fetch_cover) | [L366](../../src/audio/cover.c#L366) | — |
| [`cover_scan_close`](../006-artwork.md#cover_scan_close) | [L478](../../src/audio/cover.c#L478) | [L91](../../src/audio/cover.h#L91) |
| [`cover_spinner`](../006-artwork.md#cover_spinner) | [L613](../../src/audio/cover.c#L613) | [L101](../../src/audio/cover.h#L101) |
| [`cover_load`](../006-artwork.md#cover_load) | [L438](../../src/audio/cover.c#L438) | [L65](../../src/audio/cover.h#L65) |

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

### `src/audio/flac_format.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`flac_format_supported`](../playback-review.md#flac_format_supported) | [L26](../../src/audio/flac_format.c#L26) | [L31](../../src/audio/flac_format.h#L31) |

### `src/audio/audio_format.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`audio_badge_rate`](../opus-playback.md#audio_badge_rate) | [L39](../../src/audio/audio_format.c#L39) | [L68](../../src/audio/audio_format.h#L68) |
| [`audio_uses_ffmpeg`](../ffmpeg-08.md#audio_uses_ffmpeg) | [L54](../../src/audio/audio_format.c#L54) | [L47](../../src/audio/audio_format.h#L47) |
| [`audio_format`](../playback-review.md#audio_format) | [L70](../../src/audio/audio_format.c#L70) | [L155](../../src/audio/audio_format.h#L155) |
| [`audio_little_word`](../playback-review.md#audio_little_word) | [L128](../../src/audio/audio_format.c#L128) | [L208](../../src/audio/audio_format.h#L208) |
| [`wave_frame_bytes`](../playback-review.md#wave_frame_bytes) | [L290](../../src/audio/audio_format.c#L290) | — |
| [`audio_wave`](../playback-review.md#audio_wave) | [L332](../../src/audio/audio_format.c#L332) | [L82](../../src/audio/audio_format.h#L82) |
| [`little_short`](../playback-review.md#little_short) | [L273](../../src/audio/audio_format.c#L273) | — |
| [`asf_text`](../playback-review.md#asf_text) | [L396](../../src/audio/audio_format.c#L396) | — |
| [`asf_credits`](../playback-review.md#asf_credits) | [L428](../../src/audio/audio_format.c#L428) | — |
| [`audio_wma`](../playback-review.md#audio_wma) | [L496](../../src/audio/audio_format.c#L496) | [L144](../../src/audio/audio_format.h#L144) |
| [`adts_rate`](../playback-review.md#adts_rate) | [L592](../../src/audio/audio_format.c#L592) | — |
| [`adts_packet`](../playback-review.md#adts_packet) | [L625](../../src/audio/audio_format.c#L625) | [L125](../../src/audio/audio_format.h#L125) |
| [`audio_atrac`](../playback-review.md#audio_atrac) | [L151](../../src/audio/audio_format.c#L151) | [L104](../../src/audio/audio_format.h#L104) |
| [`audio_ogg`](../vorbis-playback.md#audio_ogg) | [L663](../../src/audio/audio_format.c#L663) | [L178](../../src/audio/audio_format.h#L178) |
| [`audio_probe`](../playback-review.md#audio_probe) | [L748](../../src/audio/audio_format.c#L748) | [L197](../../src/audio/audio_format.h#L197) |

### `src/audio/matroska.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`matroska_candidate`](../matroska.md#matroska_candidate) | [L33](../../src/audio/matroska.c#L33) | [L53](../../src/audio/matroska.h#L53) |
| [`vint`](../matroska.md#vint) | [L53](../../src/audio/matroska.c#L53) | — |
| [`element`](../matroska.md#element) | [L93](../../src/audio/matroska.c#L93) | — |
| [`number`](../matroska.md#number) | [L130](../../src/audio/matroska.c#L130) | — |
| [`label`](../matroska.md#label) | [L155](../../src/audio/matroska.c#L155) | — |
| [`credits`](../matroska.md#credits) | [L175](../../src/audio/matroska.c#L175) | — |
| [`setup_packets`](../matroska.md#setup_packets) | [L233](../../src/audio/matroska.c#L233) | — |
| [`opus_setup`](../opus-playback.md#opus_setup) | [L290](../../src/audio/matroska.c#L290) | — |
| [`music_track`](../matroska.md#music_track) | [L330](../../src/audio/matroska.c#L330) | — |
| [`matroska_header`](../matroska.md#matroska_header) | [L396](../../src/audio/matroska.c#L396) | [L67](../../src/audio/matroska.h#L67) |
| [`split_block`](../matroska.md#split_block) | [L495](../../src/audio/matroska.c#L495) | — |
| [`matroska_packet`](../matroska.md#matroska_packet) | [L564](../../src/audio/matroska.c#L564) | [L81](../../src/audio/matroska.h#L81) |

### `src/audio/m4a.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`big_word`](../aac-playback.md#big_word) | [L42](../../src/audio/m4a.c#L42) | — |
| [`child`](../aac-playback.md#child) | [L59](../../src/audio/m4a.c#L59) | — |
| [`prefix`](../aac-playback.md#prefix) | [L92](../../src/audio/m4a.c#L92) | — |
| [`aac_profile`](../aac-playback.md#aac_profile) | [L123](../../src/audio/m4a.c#L123) | — |
| [`aac_rate`](../aac-playback.md#aac_rate) | [L189](../../src/audio/m4a.c#L189) | — |
| [`credit`](../aac-playback.md#credit) | [L248](../../src/audio/m4a.c#L248) | — |
| [`m4a_header`](../aac-playback.md#m4a_header) | [L284](../../src/audio/m4a.c#L284) | [L45](../../src/audio/m4a.h#L45) |
| [`packet_size`](../aac-playback.md#packet_size) | [L385](../../src/audio/m4a.c#L385) | — |
| [`m4a_position`](../aac-playback.md#m4a_position) | [L437](../../src/audio/m4a.c#L437) | [L59](../../src/audio/m4a.h#L59) |
| [`m4a_packet`](../aac-playback.md#m4a_packet) | [L465](../../src/audio/m4a.c#L465) | [L73](../../src/audio/m4a.h#L73) |

### `src/codecs/aac.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`aac_decode`](../aac-playback.md#aac_decode) | [L54](../../src/codecs/aac.c#L54) | — |
| [`module_start`](../aac-playback.md#module_start) | [L96](../../src/codecs/aac.c#L96) | — |
| [`module_stop`](../aac-playback.md#module_stop) | [L151](../../src/codecs/aac.c#L151) | — |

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
| [`module_start`](../wma-startup.md#module_start) | [L37](../../src/codecs/wml.c#L37) | — |
| [`module_stop`](../wma-startup.md#module_stop) | [L60](../../src/codecs/wml.c#L60) | — |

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

### `src/codecs/opus.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`opus_close_song`](../opus-playback.md#opus_close_song) | [L61](../../src/codecs/opus.c#L61) | — |
| [`opus_open_song`](../opus-playback.md#opus_open_song) | [L85](../../src/codecs/opus.c#L85) | — |
| [`opus_next_packet`](../opus-playback.md#opus_next_packet) | [L136](../../src/codecs/opus.c#L136) | — |
| [`opus_read_song`](../opus-playback.md#opus_read_song) | [L185](../../src/codecs/opus.c#L185) | — |
| [`opus_command`](../opus-playback.md#opus_command) | [L227](../../src/codecs/opus.c#L227) | — |
| [`module_start`](../opus-playback.md#module_start) | [L259](../../src/codecs/opus.c#L259) | — |
| [`module_stop`](../opus-playback.md#module_stop) | [L279](../../src/codecs/opus.c#L279) | — |

### `src/codecs/ogg.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`movie_close`](../matroska.md#movie_close) | [L67](../../src/codecs/ogg.c#L67) | — |
| [`movie_packet`](../matroska.md#movie_packet) | [L92](../../src/codecs/ogg.c#L92) | — |
| [`movie_open`](../matroska.md#movie_open) | [L113](../../src/codecs/ogg.c#L113) | — |
| [`movie_decode`](../matroska.md#movie_decode) | [L157](../../src/codecs/ogg.c#L157) | — |
| [`movie_read`](../matroska.md#movie_read) | [L197](../../src/codecs/ogg.c#L197) | — |
| [`vorbis_open`](../vorbis-playback.md#vorbis_open) | [L250](../../src/codecs/ogg.c#L250) | — |
| [`vorbis_read`](../vorbis-playback.md#vorbis_read) | [L299](../../src/codecs/ogg.c#L299) | — |
| [`vorbis_command`](../vorbis-playback.md#vorbis_command) | [L333](../../src/codecs/ogg.c#L333) | — |
| [`module_start`](../vorbis-playback.md#module_start) | [L367](../../src/codecs/ogg.c#L367) | — |
| [`module_stop`](../vorbis-playback.md#module_stop) | [L387](../../src/codecs/ogg.c#L387) | — |

### `src/codecs/ffmpeg.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`module_start`](../ffmpeg-08.md#module_start) | [L273](../../src/codecs/ffmpeg.c#L273) | — |
| [`ffmpeg_command`](../ffmpeg-08.md#ffmpeg_command) | [L237](../../src/codecs/ffmpeg.c#L237) | — |
| [`ffmpeg_open`](../ffmpeg-08.md#ffmpeg_open) | [L123](../../src/codecs/ffmpeg.c#L123) | — |
| [`ffmpeg_next`](../ffmpeg-08.md#ffmpeg_next) | [L61](../../src/codecs/ffmpeg.c#L61) | — |
| [`ffmpeg_sample`](../ffmpeg-08.md#ffmpeg_sample) | [L165](../../src/codecs/ffmpeg.c#L165) | — |
| [`ffmpeg_read`](../ffmpeg-08.md#ffmpeg_read) | [L189](../../src/codecs/ffmpeg.c#L189) | — |
| [`module_stop`](../ffmpeg-08.md#module_stop) | [L295](../../src/codecs/ffmpeg.c#L295) | — |

### `src/codecs/flac.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`flac_header`](../playback-review.md#flac_header) | [L58](../../src/codecs/flac.c#L58) | — |
| [`flac_frame`](../playback-review.md#flac_frame) | [L92](../../src/codecs/flac.c#L92) | — |
| [`flac_open`](../playback-review.md#flac_open) | [L155](../../src/codecs/flac.c#L155) | — |
| [`flac_read`](../playback-review.md#flac_read) | [L190](../../src/codecs/flac.c#L190) | — |
| [`flac_command`](../playback-review.md#flac_command) | [L240](../../src/codecs/flac.c#L240) | — |
| [`module_start`](../playback-review.md#module_start) | [L274](../../src/codecs/flac.c#L274) | — |
| [`module_stop`](../playback-review.md#module_stop) | [L296](../../src/codecs/flac.c#L296) | — |
| [`flac_error`](../playback-review.md#flac_error) | [L136](../../src/codecs/flac.c#L136) | — |

### `src/audio/pcm_reader.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`pcm_init`](../playback-review.md#pcm_init) | [L85](../../src/audio/pcm_reader.c#L85) | [L27](../../src/audio/pcm_reader.h#L27) |
| [`pcm_release`](../playback-review.md#pcm_release) | [L111](../../src/audio/pcm_reader.c#L111) | [L36](../../src/audio/pcm_reader.h#L36) |
| [`load_software`](../playback-review.md#load_software) | [L151](../../src/audio/pcm_reader.c#L151) | — |
| [`prepare_wma`](../playback-review.md#prepare_wma) | [L194](../../src/audio/pcm_reader.c#L194) | — |
| [`pcm_shutdown`](../playback-review.md#pcm_shutdown) | [L230](../../src/audio/pcm_reader.c#L230) | [L45](../../src/audio/pcm_reader.h#L45) |
| [`open_wma`](../playback-review.md#open_wma) | [L252](../../src/audio/pcm_reader.c#L252) | — |
| [`open_atrac`](../playback-review.md#open_atrac) | [L302](../../src/audio/pcm_reader.c#L302) | — |
| [`open_aac`](../playback-review.md#open_aac) | [L358](../../src/audio/pcm_reader.c#L358) | — |
| [`read_aac`](../playback-review.md#read_aac) | [L424](../../src/audio/pcm_reader.c#L424) | — |
| [`pcm_close`](../playback-review.md#pcm_close) | [L449](../../src/audio/pcm_reader.c#L449) | [L83](../../src/audio/pcm_reader.h#L83) |
| [`pcm_open`](../playback-review.md#pcm_open) | [L480](../../src/audio/pcm_reader.c#L480) | [L59](../../src/audio/pcm_reader.h#L59) |
| [`read_wave`](../playback-review.md#read_wave) | [L537](../../src/audio/pcm_reader.c#L537) | — |
| [`pcm_read`](../playback-review.md#pcm_read) | [L585](../../src/audio/pcm_reader.c#L585) | [L74](../../src/audio/pcm_reader.h#L74) |

### `src/audio/decoder.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`stream_start`](../playback-review.md#stream_start) | [L83](../../src/audio/decoder.c#L83) | — |
| [`resume_start`](../playback-review.md#resume_start) | [L143](../../src/audio/decoder.c#L143) | — |
| [`refill`](../playback-review.md#refill) | [L216](../../src/audio/decoder.c#L216) | — |
| [`decoder_close`](../playback-review.md#decoder_close) | [L259](../../src/audio/decoder.c#L259) | [L76](../../src/audio/decoder.h#L76) |
| [`decoder_open`](../playback-review.md#decoder_open) | [L302](../../src/audio/decoder.c#L302) | [L43](../../src/audio/decoder.h#L43) |
| [`decoder_read`](../playback-review.md#decoder_read) | [L475](../../src/audio/decoder.c#L475) | [L67](../../src/audio/decoder.h#L67) |

### `src/audio/audio_output.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`audio_output_close`](../playback-review.md#audio_output_close) | [L32](../../src/audio/audio_output.c#L32) | [L55](../../src/audio/audio_output.h#L55) |
| [`audio_output_write`](../playback-review.md#audio_output_write) | [L69](../../src/audio/audio_output.c#L69) | [L40](../../src/audio/audio_output.h#L40) |

### `src/audio/track_info.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`read_size`](../003-now-playing.md#read_size) | [L39](../../src/audio/track_info.c#L39) | — |
| [`decode_label`](../003-now-playing.md#decode_label) | [L70](../../src/audio/track_info.c#L70) | — |
| [`read_tags`](../003-now-playing.md#read_tags) | [L133](../../src/audio/track_info.c#L133) | — |
| [`track_info_defaults`](../003-now-playing.md#track_info_defaults) | [L416](../../src/audio/track_info.c#L416) | [L43](../../src/audio/track_info.h#L43) |
| [`read_credits`](../003-now-playing.md#read_credits) | [L208](../../src/audio/track_info.c#L208) | — |
| [`ogg_length`](../vorbis-playback.md#ogg_length) | [L288](../../src/audio/track_info.c#L288) | — |
| [`ogg_details`](../vorbis-playback.md#ogg_details) | [L346](../../src/audio/track_info.c#L346) | — |
| [`find_credits`](../003-now-playing.md#find_credits) | [L375](../../src/audio/track_info.c#L375) | — |
| [`track_info_load`](../003-now-playing.md#track_info_load) | [L446](../../src/audio/track_info.c#L446) | [L65](../../src/audio/track_info.h#L65) |

### `src/files/file_worker.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`compare_entries`](../005-file-worker.md#compare_entries) | [L100](../../src/files/file_worker.c#L100) | — |
| [`read_badges`](../005-file-worker.md#read_badges) | [L244](../../src/files/file_worker.c#L244) | — |
| [`scan_folder`](../005-file-worker.md#scan_folder) | [L129](../../src/files/file_worker.c#L129) | — |
| [`file_thread`](../005-file-worker.md#file_thread) | [L301](../../src/files/file_worker.c#L301) | — |
| [`file_worker_start`](../005-file-worker.md#file_worker_start) | [L365](../../src/files/file_worker.c#L365) | [L42](../../src/files/file_worker.h#L42) |
| [`file_worker_cancel_scan`](../005-file-worker.md#file_worker_cancel_scan) | [L402](../../src/files/file_worker.c#L402) | [L65](../../src/files/file_worker.h#L65) |
| [`file_worker_scan`](../005-file-worker.md#file_worker_scan) | [L424](../../src/files/file_worker.c#L424) | [L56](../../src/files/file_worker.h#L56) |
| [`file_worker_track`](../005-file-worker.md#file_worker_track) | [L451](../../src/files/file_worker.c#L451) | [L81](../../src/files/file_worker.h#L81) |
| [`file_worker_poll`](../005-file-worker.md#file_worker_poll) | [L490](../../src/files/file_worker.c#L490) | [L98](../../src/files/file_worker.h#L98) |
| [`file_worker_shutdown`](../005-file-worker.md#file_worker_shutdown) | [L615](../../src/files/file_worker.c#L615) | [L108](../../src/files/file_worker.h#L108) |

### `src/input/controls.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`controls_hold_phase`](controls.md#controls_hold_phase) | [L38](../../src/input/controls.c#L38) | [L66](../../src/input/controls.h#L66) |
| [`controls_read`](controls.md#controls_read) | [L63](../../src/input/controls.c#L63) | [L81](../../src/input/controls.h#L81) |

### `src/lib/graphics/framebuffer.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`prepare_font`](framebuffer.md#prepare_font) | [L298](../../src/lib/graphics/framebuffer.c#L298) | — |
| [`finish_list`](framebuffer.md#finish_list) | [L345](../../src/lib/graphics/framebuffer.c#L345) | — |
| [`read_atlas`](framebuffer.md#read_atlas) | [L364](../../src/lib/graphics/framebuffer.c#L364) | — |
| [`upload_page`](framebuffer.md#upload_page) | [L408](../../src/lib/graphics/framebuffer.c#L408) | — |
| [`load_theme`](framebuffer.md#load_theme) | [L448](../../src/lib/graphics/framebuffer.c#L448) | — |
| [`reserve_draw`](framebuffer.md#reserve_draw) | [L494](../../src/lib/graphics/framebuffer.c#L494) | — |
| [`framebuffer_rgb`](framebuffer.md#framebuffer_rgb) | [L518](../../src/lib/graphics/framebuffer.c#L518) | [L150](../../src/lib/graphics/framebuffer.h#L150) |
| [`framebuffer_begin_frame`](framebuffer.md#framebuffer_begin_frame) | [L533](../../src/lib/graphics/framebuffer.c#L533) | [L175](../../src/lib/graphics/framebuffer.h#L175) |
| [`framebuffer_init`](framebuffer.md#framebuffer_init) | [L560](../../src/lib/graphics/framebuffer.c#L560) | [L166](../../src/lib/graphics/framebuffer.h#L166) |
| [`framebuffer_swap_buffers`](framebuffer.md#framebuffer_swap_buffers) | [L632](../../src/lib/graphics/framebuffer.c#L632) | [L201](../../src/lib/graphics/framebuffer.h#L201) |
| [`framebuffer_shutdown`](framebuffer.md#framebuffer_shutdown) | [L659](../../src/lib/graphics/framebuffer.c#L659) | [L185](../../src/lib/graphics/framebuffer.h#L185) |
| [`framebuffer_clear`](framebuffer.md#framebuffer_clear) | [L688](../../src/lib/graphics/framebuffer.c#L688) | [L211](../../src/lib/graphics/framebuffer.h#L211) |
| [`framebuffer_fill_rect`](framebuffer.md#framebuffer_fill_rect) | [L717](../../src/lib/graphics/framebuffer.c#L717) | [L227](../../src/lib/graphics/framebuffer.h#L227) |
| [`bind_page`](framebuffer.md#bind_page) | [L769](../../src/lib/graphics/framebuffer.c#L769) | — |
| [`write_sprite`](framebuffer.md#write_sprite) | [L830](../../src/lib/graphics/framebuffer.c#L830) | — |
| [`framebuffer_draw_region`](framebuffer.md#framebuffer_draw_region) | [L863](../../src/lib/graphics/framebuffer.c#L863) | [L250](../../src/lib/graphics/framebuffer.h#L250) |
| [`select_backgrounds`](framebuffer.md#select_backgrounds) | [L930](../../src/lib/graphics/framebuffer.c#L930) | — |
| [`framebuffer_background`](framebuffer.md#framebuffer_background) | [L989](../../src/lib/graphics/framebuffer.c#L989) | [L98](../../src/lib/graphics/framebuffer.h#L98) |
| [`framebuffer_icon`](framebuffer.md#framebuffer_icon) | [L1015](../../src/lib/graphics/framebuffer.c#L1015) | [L135](../../src/lib/graphics/framebuffer.h#L135) |
| [`framebuffer_text`](framebuffer.md#framebuffer_text) | [L1062](../../src/lib/graphics/framebuffer.c#L1062) | [L265](../../src/lib/graphics/framebuffer.h#L265) |
| [`framebuffer_tab_header`](framebuffer.md#framebuffer_tab_header) | [L1132](../../src/lib/graphics/framebuffer.c#L1132) | [L281](../../src/lib/graphics/framebuffer.h#L281) |

### `src/lib/init_subsystems/psp_callbacks.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`exit_callback`](../playback-review.md#exit_callback) | [L110](../../src/lib/init_subsystems/psp_callbacks.c#L110) | — |
| [`power_callback`](../playback-review.md#power_callback) | [L44](../../src/lib/init_subsystems/psp_callbacks.c#L44) | — |
| [`psp_take_power_events`](../playback-review.md#psp_take_power_events) | [L87](../../src/lib/init_subsystems/psp_callbacks.c#L87) | [L29](../../src/lib/init_subsystems/psp_callbacks.h#L29) |
| [`callback_thread`](../playback-review.md#callback_thread) | [L135](../../src/lib/init_subsystems/psp_callbacks.c#L135) | — |
| [`psp_setup_callbacks`](../playback-review.md#psp_setup_callbacks) | [L172](../../src/lib/init_subsystems/psp_callbacks.c#L172) | [L41](../../src/lib/init_subsystems/psp_callbacks.h#L41) |
| [`psp_exit_requested`](../playback-review.md#psp_exit_requested) | [L196](../../src/lib/init_subsystems/psp_callbacks.c#L196) | [L52](../../src/lib/init_subsystems/psp_callbacks.h#L52) |

### `src/lib/psp_service.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`psp_service_start`](../volume-startup.md#psp_service_start) | [L57](../../src/lib/psp_service.c#L57) | [L47](../../src/lib/psp_service.h#L47) |
| [`psp_service_release`](../volume-startup.md#psp_service_release) | [L25](../../src/lib/psp_service.c#L25) | [L58](../../src/lib/psp_service.h#L58) |

### `src/codecs/volume.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`module_start`](../volume-startup.md#module_start) | [L32](../../src/codecs/volume.c#L32) | — |
| [`module_stop`](../volume-startup.md#module_stop) | [L54](../../src/codecs/volume.c#L54) | — |

### `src/lib/psp_status.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`psp_status_init`](../volume-startup.md#psp_status_init) | [L67](../../src/lib/psp_status.c#L67) | [L52](../../src/lib/psp_status.h#L52) |
| [`psp_status_shutdown`](../volume-startup.md#psp_status_shutdown) | [L41](../../src/lib/psp_status.c#L41) | [L61](../../src/lib/psp_status.h#L61) |
| [`psp_status_read`](../003-device-status.md#psp_status_read) | [L117](../../src/lib/psp_status.c#L117) | [L43](../../src/lib/psp_status.h#L43) |

### `src/lib/store.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`skipWhitespace`](settings.md#skipwhitespace) | [L34](../../src/lib/store.c#L34) | — |
| [`trimRight`](settings.md#trimright) | [L56](../../src/lib/store.c#L56) | — |
| [`trim`](settings.md#trim) | [L92](../../src/lib/store.c#L92) | — |
| [`storeReadString`](settings.md#storereadstring) | [L124](../../src/lib/store.c#L124) | [L42](../../src/lib/store.h#L42) |

### `src/screens/file_browser_screen.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`file_browser_resume`](../002-folder-playback.md#file_browser_resume) | [L81](../../src/screens/file_browser_screen.c#L81) | [L63](../../src/screens/file_browser_screen.h#L63) |
| [`file_browser_open`](../002-folder-playback.md#file_browser_open) | [L95](../../src/screens/file_browser_screen.c#L95) | [L29](../../src/screens/file_browser_screen.h#L29) |
| [`remembered_row`](../002-folder-playback.md#remembered_row) | [L116](../../src/screens/file_browser_screen.c#L116) | — |
| [`file_browser_accept`](../002-folder-playback.md#file_browser_accept) | [L154](../../src/screens/file_browser_screen.c#L154) | [L43](../../src/screens/file_browser_screen.h#L43) |
| [`file_browser_ready`](../002-folder-playback.md#file_browser_ready) | [L176](../../src/screens/file_browser_screen.c#L176) | [L54](../../src/screens/file_browser_screen.h#L54) |
| [`can_toggle_selected`](../002-folder-playback.md#can_toggle_selected) | [L193](../../src/screens/file_browser_screen.c#L193) | — |
| [`file_browser_screen_update`](../002-folder-playback.md#file_browser_screen_update) | [L215](../../src/screens/file_browser_screen.c#L215) | [L77](../../src/screens/file_browser_screen.h#L77) |
| [`file_browser_screen_render`](../002-folder-playback.md#file_browser_screen_render) | [L336](../../src/screens/file_browser_screen.c#L336) | [L88](../../src/screens/file_browser_screen.h#L88) |

### `src/screens/settings_screen.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`settings_screen_update`](settings.md#settings_screen_update) | [L43](../../src/screens/settings_screen.c#L43) | [L26](../../src/screens/settings_screen.h#L26) |
| [`settings_screen_render`](settings.md#settings_screen_render) | [L107](../../src/screens/settings_screen.c#L107) | [L36](../../src/screens/settings_screen.h#L36) |

### `src/screens/tab_bar.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`tab_bar_render`](../003-now-playing.md#tab_bar_render) | [L38](../../src/screens/tab_bar.c#L38) | [L24](../../src/screens/tab_bar.h#L24) |

### `src/screens/song_badges.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`song_uses_cpu`](../003-now-playing.md#song_uses_cpu) | [L27](../../src/screens/song_badges.c#L27) | [L27](../../src/screens/song_badges.h#L27) |
| [`song_badges`](../003-now-playing.md#song_badges) | [L48](../../src/screens/song_badges.c#L48) | [L44](../../src/screens/song_badges.h#L44) |

### `src/screens/now_playing.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`now_playing_poll`](../003-device-status.md#now_playing_poll) | [L62](../../src/screens/now_playing.c#L62) | [L29](../../src/screens/now_playing.h#L29) |
| [`now_playing_update`](../003-now-playing.md#now_playing_update) | [L105](../../src/screens/now_playing.c#L105) | [L41](../../src/screens/now_playing.h#L41) |
| [`draw_cover`](../003-now-playing.md#draw_cover) | [L166](../../src/screens/now_playing.c#L166) | — |
| [`draw_progress`](../003-now-playing.md#draw_progress) | [L206](../../src/screens/now_playing.c#L206) | — |
| [`draw_device_status`](../003-device-status.md#draw_device_status) | [L253](../../src/screens/now_playing.c#L253) | — |
| [`now_playing_render`](../003-now-playing.md#now_playing_render) | [L325](../../src/screens/now_playing.c#L325) | [L54](../../src/screens/now_playing.h#L54) |

### `src/state/app_state.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`app_state_idle`](../003-now-playing.md#app_state_idle) | [L45](../../src/state/app_state.c#L45) | [L74](../../src/state/app_state.h#L74) |

### `src/state/language.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`language_init`](language.md#language_init) | [L190](../../src/state/language.c#L190) | [L46](../../src/state/language.h#L46) |
| [`language_apply`](language.md#language_apply) | [L158](../../src/state/language.c#L158) | [L57](../../src/state/language.h#L57) |
| [`read_dictionary`](language.md#read_dictionary) | [L107](../../src/state/language.c#L107) | — |
| [`copy_phrase`](language.md#copy_phrase) | [L62](../../src/state/language.c#L62) | — |
| [`language_save`](language.md#language_save) | [L220](../../src/state/language.c#L220) | [L68](../../src/state/language.h#L68) |

### `src/state/session.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`session_scan`](../003-now-playing.md#session_scan) | [L117](../../src/state/session.c#L117) | [L32](../../src/state/session.h#L32) |
| [`read_session_ini`](../003-now-playing.md#read_session_ini) | [L60](../../src/state/session.c#L60) | — |
| [`read_old_session`](../003-now-playing.md#read_old_session) | [L91](../../src/state/session.c#L91) | — |
| [`session_restore`](../003-now-playing.md#session_restore) | [L170](../../src/state/session.c#L170) | [L43](../../src/state/session.h#L43) |
| [`session_remember`](../003-now-playing.md#session_remember) | [L205](../../src/state/session.c#L205) | [L51](../../src/state/session.h#L51) |
| [`session_save`](../003-now-playing.md#session_save) | [L221](../../src/state/session.c#L221) | [L60](../../src/state/session.h#L60) |

### `src/state/settings.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`isSafeThemeName`](settings.md#issafethemename) | [L113](../../src/state/settings.c#L113) | — |
| [`read_delay`](settings.md#read_delay) | [L43](../../src/state/settings.c#L43) | — |
| [`initSettingsState`](settings.md#initsettingsstate) | [L160](../../src/state/settings.c#L160) | [L38](../../src/state/settings.h#L38) |
| [`getActiveThemeName`](settings.md#getactivethemename) | [L228](../../src/state/settings.c#L228) | [L50](../../src/state/settings.h#L50) |
| [`settings_save_display`](settings.md#settings_save_display) | [L75](../../src/state/settings.c#L75) | [L62](../../src/state/settings.h#L62) |

### `tests/psplink/he_aac.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`observe`](../he-aac.md#observe) | [L54](../../tests/psplink/he_aac.c#L54) | — |
| [`main`](../he-aac.md#main) | [L130](../../tests/psplink/he_aac.c#L130) | — |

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
| [`module_start`](../003-device-status.md#module_start) | [L35](../../tests/psplink/volume_reader.c#L35) | — |
| [`module_stop`](../003-device-status.md#module_stop) | [L53](../../tests/psplink/volume_reader.c#L53) | — |
| [`psplayer_system_volume`](../003-device-status.md#psplayer_system_volume) | [L70](../../tests/psplink/volume_reader.c#L70) | [L23](../../tests/psplink/volume_reader.h#L23) |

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
| [`main`](controls.md#main) | [L76](../../tests/check-controls.c#L76) | — |

### `tests/check-build.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`make`](check-build.md#make) | [L14](../../tests/check-build.py#L14) | — |
| [`files`](check-build.md#files) | [L24](../../tests/check-build.py#L24) | — |

### `tests/ppsspp-navigation.mjs`

| Function review | Source | Header |
| --- | --- | --- |
| [`request`](../003-playback-tests.md#request) | [L20](../../tests/ppsspp-navigation.mjs#L20) | — |
| [`displayStats`](../003-playback-tests.md#displaystats) | [L58](../../tests/ppsspp-navigation.mjs#L58) | — |
| [`capture`](../003-playback-tests.md#capture) | [L78](../../tests/ppsspp-navigation.mjs#L78) | — |
| [`press`](../003-playback-tests.md#press) | [L182](../../tests/ppsspp-navigation.mjs#L182) | — |
| [`log`](../003-playback-tests.md#log) | [L190](../../tests/ppsspp-navigation.mjs#L190) | — |
| [`outputs`](../003-playback-tests.md#outputs) | [L199](../../tests/ppsspp-navigation.mjs#L199) | — |
| [`checkTone`](../003-playback-tests.md#checktone) | [L214](../../tests/ppsspp-navigation.mjs#L214) | — |
| [`releases`](../003-playback-tests.md#releases) | [L235](../../tests/ppsspp-navigation.mjs#L235) | — |
| [`checkDecoder`](../003-playback-tests.md#checkdecoder) | [L717](../../tests/ppsspp-navigation.mjs#L717) | — |
| [`checkFileWorker`](../003-playback-tests.md#checkfileworker) | [L748](../../tests/ppsspp-navigation.mjs#L748) | — |
| [`checkWorker`](../003-playback-tests.md#checkworker) | [L779](../../tests/ppsspp-navigation.mjs#L779) | — |
| [`checkExit`](../003-playback-tests.md#checkexit) | [L813](../../tests/ppsspp-navigation.mjs#L813) | — |
| [`checkAlbum`](../003-playback-tests.md#checkalbum) | [L841](../../tests/ppsspp-navigation.mjs#L841) | — |
| [`checkTabs`](../003-playback-tests.md#checktabs) | [L896](../../tests/ppsspp-navigation.mjs#L896) | — |
| [`checkResume`](../003-playback-tests.md#checkresume) | [L1013](../../tests/ppsspp-navigation.mjs#L1013) | — |
| [`checkFormats`](../003-playback-tests.md#checkformats) | [L1069](../../tests/ppsspp-navigation.mjs#L1069) | — |
| [`checkFolders`](../003-playback-tests.md#checkfolders) | [L1146](../../tests/ppsspp-navigation.mjs#L1146) | — |
| [`checkFallbackFile`](../ffmpeg-08.md#checkfallbackfile) | [L1278](../../tests/ppsspp-navigation.mjs#L1278) | — |
| [`openPlayerFromBrowse`](../003-playback-tests.md#openplayerfrombrowse) | [L1336](../../tests/ppsspp-navigation.mjs#L1336) | — |
| [`waitForIdleReturn`](../003-playback-tests.md#waitforidlereturn) | [L1349](../../tests/ppsspp-navigation.mjs#L1349) | — |
| [`checkSettings`](../003-playback-tests.md#checksettings) | [L1369](../../tests/ppsspp-navigation.mjs#L1369) | — |
| [`checkLanguage`](../003-playback-tests.md#checklanguage) | [L1437](../../tests/ppsspp-navigation.mjs#L1437) | — |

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
