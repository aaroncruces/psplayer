# Function index

Try [opening an album or mix](../playlist.md#function-review) in Playlist.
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
| [`service_sleep`](../003-now-playing.md#service_sleep) | [L82](../../src/main.c#L82) | — |
| [`update_current_screen`](../003-now-playing.md#update_current_screen) | [L145](../../src/main.c#L145) | — |
| [`render_current_screen`](../003-now-playing.md#render_current_screen) | [L316](../../src/main.c#L316) | — |
| [`render_art_status`](../003-now-playing.md#render_art_status) | [L275](../../src/main.c#L275) | — |
| [`main`](../003-now-playing.md#main) | [L362](../../src/main.c#L362) | — |

### `src/audio/folder_queue.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`folder_queue_scan_target`](../002-folder-playback.md#folder_queue_scan_target) | [L91](../../src/audio/folder_queue.c#L91) | [L42](../../src/audio/folder_queue.h#L42) |
| [`folder_queue_current`](../playlist.md#folder_queue_current) | [L76](../../src/audio/folder_queue.c#L76) | [L31](../../src/audio/folder_queue.h#L31) |
| [`folder_queue_prepare_demo`](../003-now-playing.md#folder_queue_prepare_demo) | [L113](../../src/audio/folder_queue.c#L113) | [L53](../../src/audio/folder_queue.h#L53) |
| [`folder_queue_path`](../002-folder-playback.md#folder_queue_path) | [L135](../../src/audio/folder_queue.c#L135) | [L71](../../src/audio/folder_queue.h#L71) |
| [`play_track`](../002-folder-playback.md#play_track) | [L164](../../src/audio/folder_queue.c#L164) | — |
| [`folder_queue_play`](../003-now-playing.md#folder_queue_play) | [L211](../../src/audio/folder_queue.c#L211) | [L61](../../src/audio/folder_queue.h#L61) |
| [`folder_queue_matches`](../002-folder-playback.md#folder_queue_matches) | [L228](../../src/audio/folder_queue.c#L228) | [L84](../../src/audio/folder_queue.h#L84) |
| [`folder_queue_select`](../002-folder-playback.md#folder_queue_select) | [L265](../../src/audio/folder_queue.c#L265) | [L97](../../src/audio/folder_queue.h#L97) |
| [`folder_queue_start`](../002-folder-playback.md#folder_queue_start) | [L306](../../src/audio/folder_queue.c#L306) | [L112](../../src/audio/folder_queue.h#L112) |
| [`folder_queue_skip`](../002-folder-playback.md#folder_queue_skip) | [L343](../../src/audio/folder_queue.c#L343) | [L130](../../src/audio/folder_queue.h#L130) |
| [`folder_queue_clear`](../playlist.md#folder_queue_clear) | [L395](../../src/audio/folder_queue.c#L395) | [L140](../../src/audio/folder_queue.h#L140) |
| [`private_order`](../playlist-menu.md#private_order) | [L415](../../src/audio/folder_queue.c#L415) | — |
| [`folder_queue_add_local`](../playlist-menu.md#folder_queue_add_local) | [L458](../../src/audio/folder_queue.c#L458) | [L153](../../src/audio/folder_queue.h#L153) |
| [`folder_queue_extend`](../playlist-menu.md#folder_queue_extend) | [L489](../../src/audio/folder_queue.c#L489) | [L164](../../src/audio/folder_queue.h#L164) |
| [`folder_queue_remove`](../playlist-menu.md#folder_queue_remove) | [L528](../../src/audio/folder_queue.c#L528) | [L176](../../src/audio/folder_queue.h#L176) |
| [`swap_songs`](../playlist-menu.md#swap_songs) | [L568](../../src/audio/folder_queue.c#L568) | — |
| [`folder_queue_shuffle`](../playlist-menu.md#folder_queue_shuffle) | [L587](../../src/audio/folder_queue.c#L587) | [L188](../../src/audio/folder_queue.h#L188) |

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
| [`read_cover`](../006-artwork.md#read_cover) | [L318](../../src/audio/cover.c#L318) | — |
| [`make_cover`](../006-artwork.md#make_cover) | [L410](../../src/audio/cover.c#L410) | — |
| [`save_cover`](../006-artwork.md#save_cover) | [L346](../../src/audio/cover.c#L346) | — |
| [`index_covers`](../006-artwork.md#index_covers) | [L245](../../src/audio/cover.c#L245) | — |
| [`remember_cover`](../006-artwork.md#remember_cover) | [L283](../../src/audio/cover.c#L283) | — |
| [`cover_hash`](../006-artwork.md#cover_hash) | [L132](../../src/audio/cover.c#L132) | — |
| [`cover_tile`](../playlist.md#cover_tile) | [L156](../../src/audio/cover.c#L156) | [L118](../../src/audio/cover.h#L118) |
| [`cover_request_tile`](../playlist.md#cover_request_tile) | [L172](../../src/audio/cover.c#L172) | [L127](../../src/audio/cover.h#L127) |
| [`cover_read_tile`](../playlist.md#cover_read_tile) | [L195](../../src/audio/cover.c#L195) | [L135](../../src/audio/cover.h#L135) |
| [`cover_accept_tile`](../playlist.md#cover_accept_tile) | [L222](../../src/audio/cover.c#L222) | [L143](../../src/audio/cover.h#L143) |
| [`cover_step`](../006-artwork.md#cover_step) | [L606](../../src/audio/cover.c#L606) | [L84](../../src/audio/cover.h#L84) |
| [`cover_has_room`](../006-artwork.md#cover_has_room) | [L389](../../src/audio/cover.c#L389) | — |
| [`fetch_cover`](../006-artwork.md#fetch_cover) | [L472](../../src/audio/cover.c#L472) | — |
| [`cover_scan_close`](../006-artwork.md#cover_scan_close) | [L585](../../src/audio/cover.c#L585) | [L92](../../src/audio/cover.h#L92) |
| [`cover_spinner`](../006-artwork.md#cover_spinner) | [L739](../../src/audio/cover.c#L739) | [L102](../../src/audio/cover.h#L102) |
| [`cover_load`](../006-artwork.md#cover_load) | [L544](../../src/audio/cover.c#L544) | [L66](../../src/audio/cover.h#L66) |

### `src/codecs/artwork.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`module_start`](../006-artwork.md#module_start) | [L603](../../src/codecs/artwork.c#L603) | — |
| [`read_artwork`](../006-artwork.md#read_artwork) | [L553](../../src/codecs/artwork.c#L553) | — |
| [`make_album_tile`](../playlist.md#make_album_tile) | [L516](../../src/codecs/artwork.c#L516) | — |
| [`module_stop`](../006-artwork.md#module_stop) | [L625](../../src/codecs/artwork.c#L625) | — |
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
| [`stream_start`](../playback-review.md#stream_start) | [L88](../../src/audio/decoder.c#L88) | — |
| [`packet_size`](../playback-review.md#packet_size) | [L138](../../src/audio/decoder.c#L138) | — |
| [`info_start`](../playback-review.md#info_start) | [L176](../../src/audio/decoder.c#L176) | — |
| [`prime_history`](../playback-review.md#prime_history) | [L260](../../src/audio/decoder.c#L260) | — |
| [`resume_start`](../playback-review.md#resume_start) | [L322](../../src/audio/decoder.c#L322) | — |
| [`refill`](../playback-review.md#refill) | [L388](../../src/audio/decoder.c#L388) | — |
| [`decoder_close`](../playback-review.md#decoder_close) | [L434](../../src/audio/decoder.c#L434) | [L76](../../src/audio/decoder.h#L76) |
| [`decoder_open`](../playback-review.md#decoder_open) | [L477](../../src/audio/decoder.c#L477) | [L43](../../src/audio/decoder.h#L43) |
| [`decoder_read`](../playback-review.md#decoder_read) | [L650](../../src/audio/decoder.c#L650) | [L67](../../src/audio/decoder.h#L67) |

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
| [`compare_entries`](../005-file-worker.md#compare_entries) | [L113](../../src/files/file_worker.c#L113) | — |
| [`read_badges`](../005-file-worker.md#read_badges) | [L272](../../src/files/file_worker.c#L272) | — |
| [`scan_folder`](../005-file-worker.md#scan_folder) | [L143](../../src/files/file_worker.c#L143) | — |
| [`file_thread`](../005-file-worker.md#file_thread) | [L409](../../src/files/file_worker.c#L409) | — |
| [`file_worker_start`](../005-file-worker.md#file_worker_start) | [L509](../../src/files/file_worker.c#L509) | [L56](../../src/files/file_worker.h#L56) |
| [`file_worker_cancel_scan`](../005-file-worker.md#file_worker_cancel_scan) | [L546](../../src/files/file_worker.c#L546) | [L80](../../src/files/file_worker.h#L80) |
| [`file_worker_scan`](../005-file-worker.md#file_worker_scan) | [L569](../../src/files/file_worker.c#L569) | [L71](../../src/files/file_worker.h#L71) |
| [`file_worker_track`](../005-file-worker.md#file_worker_track) | [L611](../../src/files/file_worker.c#L611) | [L96](../../src/files/file_worker.h#L96) |
| [`file_worker_poll`](../005-file-worker.md#file_worker_poll) | [L650](../../src/files/file_worker.c#L650) | [L113](../../src/files/file_worker.h#L113) |
| [`write_playlist`](../playlist-menu.md#write_playlist) | [L332](../../src/files/file_worker.c#L332) | — |
| [`file_worker_edit`](../playlist-menu.md#file_worker_edit) | [L479](../../src/files/file_worker.c#L479) | [L45](../../src/files/file_worker.h#L45) |
| [`file_worker_shutdown`](../005-file-worker.md#file_worker_shutdown) | [L803](../../src/files/file_worker.c#L803) | [L123](../../src/files/file_worker.h#L123) |

### `src/files/collections.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`collections_add`](../playlist.md#collections_add) | [L68](../../src/files/collections.c#L68) | [L73](../../src/files/collections.h#L73) |
| [`compare_collection`](../playlist.md#compare_collection) | [L52](../../src/files/collections.c#L52) | — |
| [`collections_publish`](../playlist.md#collections_publish) | [L118](../../src/files/collections.c#L118) | [L81](../../src/files/collections.h#L81) |
| [`collections_ready`](../playlist.md#collections_ready) | [L136](../../src/files/collections.c#L136) | [L90](../../src/files/collections.h#L90) |
| [`collections_path`](../playlist-menu.md#collections_path) | [L149](../../src/files/collections.c#L149) | [L101](../../src/files/collections.h#L101) |
| [`collections_reserve`](../playlist-menu.md#collections_reserve) | [L164](../../src/files/collections.c#L164) | [L111](../../src/files/collections.h#L111) |
| [`collections_commit`](../playlist-menu.md#collections_commit) | [L190](../../src/files/collections.c#L190) | [L123](../../src/files/collections.h#L123) |
| [`resolve_song`](../playlist.md#resolve_song) | [L232](../../src/files/collections.c#L232) | — |
| [`next_mix_song`](../playlist-menu.md#next_mix_song) | [L291](../../src/files/collections.c#L291) | — |
| [`format_mix_line`](../playlist-menu.md#format_mix_line) | [L359](../../src/files/collections.c#L359) | — |
| [`collections_append`](../playlist-menu.md#collections_append) | [L399](../../src/files/collections.c#L399) | [L148](../../src/files/collections.h#L148) |
| [`collections_export`](../playlist-menu.md#collections_export) | [L688](../../src/files/collections.c#L688) | [L161](../../src/files/collections.h#L161) |
| [`copy_prefix`](../playlist-menu.md#copy_prefix) | [L495](../../src/files/collections.c#L495) | — |
| [`copy_range`](../playlist-menu.md#copy_range) | [L564](../../src/files/collections.c#L564) | — |
| [`shuffle_mix`](../playlist-menu.md#shuffle_mix) | [L595](../../src/files/collections.c#L595) | — |
| [`collections_read_mix`](../playlist.md#collections_read_mix) | [L443](../../src/files/collections.c#L443) | [L136](../../src/files/collections.h#L136) |

### `src/input/controls.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`controls_hold_phase`](controls.md#controls_hold_phase) | [L40](../../src/input/controls.c#L40) | [L69](../../src/input/controls.h#L69) |
| [`controls_read`](controls.md#controls_read) | [L66](../../src/input/controls.c#L66) | [L85](../../src/input/controls.h#L85) |

### `src/lib/graphics/framebuffer.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`prepare_font`](framebuffer.md#prepare_font) | [L309](../../src/lib/graphics/framebuffer.c#L309) | — |
| [`finish_list`](framebuffer.md#finish_list) | [L356](../../src/lib/graphics/framebuffer.c#L356) | — |
| [`read_atlas`](framebuffer.md#read_atlas) | [L375](../../src/lib/graphics/framebuffer.c#L375) | — |
| [`upload_page`](framebuffer.md#upload_page) | [L419](../../src/lib/graphics/framebuffer.c#L419) | — |
| [`load_theme`](framebuffer.md#load_theme) | [L460](../../src/lib/graphics/framebuffer.c#L460) | — |
| [`reserve_draw`](framebuffer.md#reserve_draw) | [L514](../../src/lib/graphics/framebuffer.c#L514) | — |
| [`framebuffer_rgb`](framebuffer.md#framebuffer_rgb) | [L538](../../src/lib/graphics/framebuffer.c#L538) | [L152](../../src/lib/graphics/framebuffer.h#L152) |
| [`framebuffer_begin_frame`](framebuffer.md#framebuffer_begin_frame) | [L553](../../src/lib/graphics/framebuffer.c#L553) | [L177](../../src/lib/graphics/framebuffer.h#L177) |
| [`framebuffer_init`](framebuffer.md#framebuffer_init) | [L580](../../src/lib/graphics/framebuffer.c#L580) | [L168](../../src/lib/graphics/framebuffer.h#L168) |
| [`framebuffer_swap_buffers`](framebuffer.md#framebuffer_swap_buffers) | [L655](../../src/lib/graphics/framebuffer.c#L655) | [L208](../../src/lib/graphics/framebuffer.h#L208) |
| [`framebuffer_shutdown`](framebuffer.md#framebuffer_shutdown) | [L685](../../src/lib/graphics/framebuffer.c#L685) | [L187](../../src/lib/graphics/framebuffer.h#L187) |
| [`framebuffer_clear`](framebuffer.md#framebuffer_clear) | [L714](../../src/lib/graphics/framebuffer.c#L714) | [L218](../../src/lib/graphics/framebuffer.h#L218) |
| [`framebuffer_fill_rect`](framebuffer.md#framebuffer_fill_rect) | [L743](../../src/lib/graphics/framebuffer.c#L743) | [L234](../../src/lib/graphics/framebuffer.h#L234) |
| [`bind_page`](framebuffer.md#bind_page) | [L795](../../src/lib/graphics/framebuffer.c#L795) | — |
| [`write_sprite`](framebuffer.md#write_sprite) | [L856](../../src/lib/graphics/framebuffer.c#L856) | — |
| [`framebuffer_draw_region`](framebuffer.md#framebuffer_draw_region) | [L889](../../src/lib/graphics/framebuffer.c#L889) | [L257](../../src/lib/graphics/framebuffer.h#L257) |
| [`select_backgrounds`](framebuffer.md#select_backgrounds) | [L956](../../src/lib/graphics/framebuffer.c#L956) | — |
| [`framebuffer_background`](framebuffer.md#framebuffer_background) | [L1016](../../src/lib/graphics/framebuffer.c#L1016) | [L100](../../src/lib/graphics/framebuffer.h#L100) |
| [`framebuffer_icon`](framebuffer.md#framebuffer_icon) | [L1052](../../src/lib/graphics/framebuffer.c#L1052) | [L137](../../src/lib/graphics/framebuffer.h#L137) |
| [`framebuffer_text`](framebuffer.md#framebuffer_text) | [L1099](../../src/lib/graphics/framebuffer.c#L1099) | [L272](../../src/lib/graphics/framebuffer.h#L272) |
| [`framebuffer_tab_header`](framebuffer.md#framebuffer_tab_header) | [L1169](../../src/lib/graphics/framebuffer.c#L1169) | [L288](../../src/lib/graphics/framebuffer.h#L288) |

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
| [`file_browser_resume`](../002-folder-playback.md#file_browser_resume) | [L104](../../src/screens/file_browser_screen.c#L104) | [L86](../../src/screens/file_browser_screen.h#L86) |
| [`file_browser_open`](../002-folder-playback.md#file_browser_open) | [L118](../../src/screens/file_browser_screen.c#L118) | [L40](../../src/screens/file_browser_screen.h#L40) |
| [`remembered_row`](../002-folder-playback.md#remembered_row) | [L142](../../src/screens/file_browser_screen.c#L142) | — |
| [`file_browser_accept`](../002-folder-playback.md#file_browser_accept) | [L180](../../src/screens/file_browser_screen.c#L180) | [L54](../../src/screens/file_browser_screen.h#L54) |
| [`file_browser_ready`](../002-folder-playback.md#file_browser_ready) | [L210](../../src/screens/file_browser_screen.c#L210) | [L66](../../src/screens/file_browser_screen.h#L66) |
| [`file_browser_idle_allowed`](../playlist-menu.md#file_browser_idle_allowed) | [L230](../../src/screens/file_browser_screen.c#L230) | [L77](../../src/screens/file_browser_screen.h#L77) |
| [`can_toggle_selected`](../002-folder-playback.md#can_toggle_selected) | [L254](../../src/screens/file_browser_screen.c#L254) | — |
| [`file_browser_screen_update`](../002-folder-playback.md#file_browser_screen_update) | [L381](../../src/screens/file_browser_screen.c#L381) | [L102](../../src/screens/file_browser_screen.h#L102) |
| [`file_browser_edit_done`](../playlist-menu.md#file_browser_edit_done) | [L909](../../src/screens/file_browser_screen.c#L909) | [L122](../../src/screens/file_browser_screen.h#L122) |
| [`file_browser_queue_ended`](../playlist.md#file_browser_queue_ended) | [L926](../../src/screens/file_browser_screen.c#L926) | [L132](../../src/screens/file_browser_screen.h#L132) |
| [`file_browser_sync_queue`](../playlist-menu.md#file_browser_sync_queue) | [L947](../../src/screens/file_browser_screen.c#L947) | [L141](../../src/screens/file_browser_screen.h#L141) |
| [`file_browser_refresh_mix`](../playlist-menu.md#file_browser_refresh_mix) | [L967](../../src/screens/file_browser_screen.c#L967) | [L150](../../src/screens/file_browser_screen.h#L150) |
| [`update_collections`](../playlist.md#update_collections) | [L319](../../src/screens/file_browser_screen.c#L319) | — |
| [`collection_layout`](../playlist.md#collection_layout) | [L283](../../src/screens/file_browser_screen.c#L283) | — |
| [`collection_line`](../playlist.md#collection_line) | [L303](../../src/screens/file_browser_screen.c#L303) | — |
| [`queued_album`](../playlist.md#queued_album) | [L527](../../src/screens/file_browser_screen.c#L527) | — |
| [`draw_collection`](../playlist.md#draw_collection) | [L557](../../src/screens/file_browser_screen.c#L557) | — |
| [`file_browser_screen_render`](../002-folder-playback.md#file_browser_screen_render) | [L655](../../src/screens/file_browser_screen.c#L655) | [L113](../../src/screens/file_browser_screen.h#L113) |

### `src/screens/playlist_menu.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`suggest_name`](../playlist-menu.md#suggest_name) | [L87](../../src/screens/playlist_menu.c#L87) | — |
| [`open_keyboard`](../playlist-menu.md#open_keyboard) | [L113](../../src/screens/playlist_menu.c#L113) | — |
| [`submit_edit`](../playlist-menu.md#submit_edit) | [L157](../../src/screens/playlist_menu.c#L157) | — |
| [`accept_name`](../playlist-menu.md#accept_name) | [L207](../../src/screens/playlist_menu.c#L207) | — |
| [`playlist_menu_overlay`](../playlist-menu.md#playlist_menu_overlay) | [L261](../../src/screens/playlist_menu.c#L261) | [L101](../../src/screens/playlist_menu.h#L101) |
| [`playlist_menu_song`](../playlist-menu.md#playlist_menu_song) | [L284](../../src/screens/playlist_menu.c#L284) | [L41](../../src/screens/playlist_menu.h#L41) |
| [`playlist_menu_active`](../playlist-menu.md#playlist_menu_active) | [L315](../../src/screens/playlist_menu.c#L315) | [L49](../../src/screens/playlist_menu.h#L49) |
| [`playlist_menu_typing`](../playlist-menu.md#playlist_menu_typing) | [L328](../../src/screens/playlist_menu.c#L328) | [L60](../../src/screens/playlist_menu.h#L60) |
| [`playlist_menu_update`](../playlist-menu.md#playlist_menu_update) | [L368](../../src/screens/playlist_menu.c#L368) | [L74](../../src/screens/playlist_menu.h#L74) |
| [`destination_index`](../playlist-menu.md#destination_index) | [L341](../../src/screens/playlist_menu.c#L341) | — |
| [`playlist_menu_finish`](../playlist-menu.md#playlist_menu_finish) | [L639](../../src/screens/playlist_menu.c#L639) | [L85](../../src/screens/playlist_menu.h#L85) |
| [`playlist_menu_render`](../playlist-menu.md#playlist_menu_render) | [L700](../../src/screens/playlist_menu.c#L700) | [L93](../../src/screens/playlist_menu.h#L93) |

### `src/screens/settings_screen.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`settings_screen_update`](settings.md#settings_screen_update) | [L58](../../src/screens/settings_screen.c#L58) | [L30](../../src/screens/settings_screen.h#L30) |
| [`settings_screen_render`](settings.md#settings_screen_render) | [L129](../../src/screens/settings_screen.c#L129) | [L40](../../src/screens/settings_screen.h#L40) |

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
| [`now_playing_poll`](../003-device-status.md#now_playing_poll) | [L62](../../src/screens/now_playing.c#L62) | [L30](../../src/screens/now_playing.h#L30) |
| [`now_playing_update`](../003-now-playing.md#now_playing_update) | [L105](../../src/screens/now_playing.c#L105) | [L42](../../src/screens/now_playing.h#L42) |
| [`draw_cover`](../003-now-playing.md#draw_cover) | [L166](../../src/screens/now_playing.c#L166) | — |
| [`draw_progress`](../003-now-playing.md#draw_progress) | [L206](../../src/screens/now_playing.c#L206) | — |
| [`draw_device_status`](../003-device-status.md#draw_device_status) | [L253](../../src/screens/now_playing.c#L253) | — |
| [`now_playing_render`](../003-now-playing.md#now_playing_render) | [L325](../../src/screens/now_playing.c#L325) | [L55](../../src/screens/now_playing.h#L55) |

### `src/state/app_state.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`app_state_idle`](../003-now-playing.md#app_state_idle) | [L47](../../src/state/app_state.c#L47) | [L101](../../src/state/app_state.h#L101) |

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
| [`session_scan`](../003-now-playing.md#session_scan) | [L161](../../src/state/session.c#L161) | [L52](../../src/state/session.h#L52) |
| [`read_session_ini`](../003-now-playing.md#read_session_ini) | [L74](../../src/state/session.c#L74) | — |
| [`session_music_path`](../playlist-menu.md#session_music_path) | [L129](../../src/state/session.c#L129) | [L40](../../src/state/session.h#L40) |
| [`read_old_session`](../003-now-playing.md#read_old_session) | [L105](../../src/state/session.c#L105) | — |
| [`session_restore`](../003-now-playing.md#session_restore) | [L251](../../src/state/session.c#L251) | [L64](../../src/state/session.h#L64) |
| [`session_remember`](../003-now-playing.md#session_remember) | [L325](../../src/state/session.c#L325) | [L73](../../src/state/session.h#L73) |
| [`session_save`](../003-now-playing.md#session_save) | [L352](../../src/state/session.c#L352) | [L83](../../src/state/session.h#L83) |

### `src/state/settings.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`isSafeThemeName`](settings.md#issafethemename) | [L176](../../src/state/settings.c#L176) | — |
| [`read_delay`](settings.md#read_delay) | [L106](../../src/state/settings.c#L106) | — |
| [`read_startup`](settings.md#read_startup) | [L58](../../src/state/settings.c#L58) | — |
| [`initSettingsState`](settings.md#initsettingsstate) | [L223](../../src/state/settings.c#L223) | [L40](../../src/state/settings.h#L40) |
| [`getActiveThemeName`](settings.md#getactivethemename) | [L292](../../src/state/settings.c#L292) | [L52](../../src/state/settings.h#L52) |
| [`settings_save_display`](settings.md#settings_save_display) | [L138](../../src/state/settings.c#L138) | [L64](../../src/state/settings.h#L64) |
| [`settings_save_playback`](settings.md#settings_save_playback) | [L82](../../src/state/settings.c#L82) | [L74](../../src/state/settings.h#L74) |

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
| [`mp3_play`](app-state-test.md#mp3_play) | [L50](../../tests/check-app-state.c#L50) | — |
| [`mp3_state`](app-state-test.md#mp3_state) | [L70](../../tests/check-app-state.c#L70) | — |
| [`track_info_defaults`](app-state-test.md#track_info_defaults) | [L88](../../tests/check-app-state.c#L88) | — |
| [`file_worker_track`](app-state-test.md#file_worker_track) | [L108](../../tests/check-app-state.c#L108) | — |
| [`main`](app-state-test.md#main) | [L135](../../tests/check-app-state.c#L135) | — |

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
| [`displayStats`](../003-playback-tests.md#displaystats) | [L61](../../tests/ppsspp-navigation.mjs#L61) | — |
| [`capture`](../003-playback-tests.md#capture) | [L81](../../tests/ppsspp-navigation.mjs#L81) | — |
| [`press`](../003-playback-tests.md#press) | [L185](../../tests/ppsspp-navigation.mjs#L185) | — |
| [`log`](../003-playback-tests.md#log) | [L190](../../tests/ppsspp-navigation.mjs#L190) | — |
| [`outputs`](../003-playback-tests.md#outputs) | [L202](../../tests/ppsspp-navigation.mjs#L202) | — |
| [`checkTone`](../003-playback-tests.md#checktone) | [L217](../../tests/ppsspp-navigation.mjs#L217) | — |
| [`releases`](../003-playback-tests.md#releases) | [L235](../../tests/ppsspp-navigation.mjs#L235) | — |
| [`checkDecoder`](../003-playback-tests.md#checkdecoder) | [L729](../../tests/ppsspp-navigation.mjs#L729) | — |
| [`checkFileWorker`](../003-playback-tests.md#checkfileworker) | [L760](../../tests/ppsspp-navigation.mjs#L760) | — |
| [`checkWorker`](../003-playback-tests.md#checkworker) | [L791](../../tests/ppsspp-navigation.mjs#L791) | — |
| [`checkExit`](../003-playback-tests.md#checkexit) | [L825](../../tests/ppsspp-navigation.mjs#L825) | — |
| [`checkAlbum`](../003-playback-tests.md#checkalbum) | [L855](../../tests/ppsspp-navigation.mjs#L855) | — |
| [`checkTabs`](../003-playback-tests.md#checktabs) | [L910](../../tests/ppsspp-navigation.mjs#L910) | — |
| [`checkPlaylists`](../playlist.md#checkplaylists) | [L1617](../../tests/ppsspp-navigation.mjs#L1617) | — |
| [`checkShuffle`](../playlist-menu.md#checkshuffle) | [L1901](../../tests/ppsspp-navigation.mjs#L1901) | — |
| [`checkResume`](../003-playback-tests.md#checkresume) | [L1063](../../tests/ppsspp-navigation.mjs#L1063) | — |
| [`checkFormats`](../003-playback-tests.md#checkformats) | [L1156](../../tests/ppsspp-navigation.mjs#L1156) | — |
| [`checkFolders`](../003-playback-tests.md#checkfolders) | [L1233](../../tests/ppsspp-navigation.mjs#L1233) | — |
| [`checkFallbackFile`](../ffmpeg-08.md#checkfallbackfile) | [L1371](../../tests/ppsspp-navigation.mjs#L1371) | — |
| [`openPlayerFromBrowse`](../003-playback-tests.md#openplayerfrombrowse) | [L1429](../../tests/ppsspp-navigation.mjs#L1429) | — |
| [`waitForIdleReturn`](../003-playback-tests.md#waitforidlereturn) | [L1442](../../tests/ppsspp-navigation.mjs#L1442) | — |
| [`checkSettings`](../003-playback-tests.md#checksettings) | [L1462](../../tests/ppsspp-navigation.mjs#L1462) | — |
| [`checkStartup`](settings.md#checkstartup) | [L1859](../../tests/ppsspp-navigation.mjs#L1859) | — |
| [`checkLanguage`](../003-playback-tests.md#checklanguage) | [L1534](../../tests/ppsspp-navigation.mjs#L1534) | — |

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
