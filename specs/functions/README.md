# Function index

Follow [a Japanese filename from the card to the screen](../japanese.md#function-walkthrough).
Start with the [background library refresh](../library-refresh.md#function-review).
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

Use the [module map](../architecture.md#where-to-find-loadable-modules)
to trace a cover, a song or a HOLD press from its C file to the PRX on the PSP.

| Question | Follow this example |
| --- | --- |
| How does the player choose between Opus, Vorbis, MP3, AAC, FLAC, WMA and WAV? | [Detection](../playback-review.md#audio_probe), [decode and output](../playback-review.md#one-output-path) and [the CPU warning](../003-now-playing.md#song_badges) |
| How does row 61 play AAC-LTP? | [Follow the file](../aac-ltp.md#follow-one-packet) through [profile recognition](../aac-playback.md#aac_profile) and [decoder setup](../aac-main.md#module_start). |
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
| [`service_sleep`](../003-now-playing.md#service_sleep) | [L101](../../src/main.c#L101) | — |
| [`installation_problem`](../integrity.md#installation_problem) | [L421](../../src/main.c#L421) | — |
| [`require_repair`](../integrity.md#require_repair) | [L444](../../src/main.c#L444) | — |
| [`update_current_screen`](../003-now-playing.md#update_current_screen) | [L198](../../src/main.c#L198) | — |
| [`render_current_screen`](../003-now-playing.md#render_current_screen) | [L379](../../src/main.c#L379) | — |
| [`render_art_status`](../003-now-playing.md#render_art_status) | [L344](../../src/main.c#L344) | — |
| [`main`](../003-now-playing.md#main) | [L517](../../src/main.c#L517) | — |

### `src/audio/folder_queue.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`folder_queue_scan_target`](../002-folder-playback.md#folder_queue_scan_target) | [L98](../../src/audio/folder_queue.c#L98) | [L44](../../src/audio/folder_queue.h#L44) |
| [`folder_queue_current`](../playlist.md#folder_queue_current) | [L83](../../src/audio/folder_queue.c#L83) | [L33](../../src/audio/folder_queue.h#L33) |
| [`folder_queue_prepare_demo`](../003-now-playing.md#folder_queue_prepare_demo) | [L120](../../src/audio/folder_queue.c#L120) | [L55](../../src/audio/folder_queue.h#L55) |
| [`folder_queue_path`](../002-folder-playback.md#folder_queue_path) | [L142](../../src/audio/folder_queue.c#L142) | [L73](../../src/audio/folder_queue.h#L73) |
| [`request_details`](../002-folder-playback.md#request_details) | [L166](../../src/audio/folder_queue.c#L166) | — |
| [`play_track`](../002-folder-playback.md#play_track) | [L196](../../src/audio/folder_queue.c#L196) | — |
| [`folder_queue_play`](../003-now-playing.md#folder_queue_play) | [L232](../../src/audio/folder_queue.c#L232) | [L63](../../src/audio/folder_queue.h#L63) |
| [`folder_queue_matches`](../002-folder-playback.md#folder_queue_matches) | [L249](../../src/audio/folder_queue.c#L249) | [L86](../../src/audio/folder_queue.h#L86) |
| [`folder_queue_select`](../002-folder-playback.md#folder_queue_select) | [L286](../../src/audio/folder_queue.c#L286) | [L100](../../src/audio/folder_queue.h#L100) |
| [`folder_queue_start`](../002-folder-playback.md#folder_queue_start) | [L325](../../src/audio/folder_queue.c#L325) | [L115](../../src/audio/folder_queue.h#L115) |
| [`folder_queue_skip`](../002-folder-playback.md#folder_queue_skip) | [L365](../../src/audio/folder_queue.c#L365) | [L135](../../src/audio/folder_queue.h#L135) |
| [`folder_queue_clear`](../playlist.md#folder_queue_clear) | [L442](../../src/audio/folder_queue.c#L442) | [L145](../../src/audio/folder_queue.h#L145) |
| [`private_order`](../playlist-menu.md#private_order) | [L461](../../src/audio/folder_queue.c#L461) | — |
| [`folder_queue_add_local`](../playlist-menu.md#folder_queue_add_local) | [L504](../../src/audio/folder_queue.c#L504) | [L158](../../src/audio/folder_queue.h#L158) |
| [`folder_queue_extend`](../playlist-menu.md#folder_queue_extend) | [L535](../../src/audio/folder_queue.c#L535) | [L169](../../src/audio/folder_queue.h#L169) |
| [`folder_queue_remove`](../playlist-menu.md#folder_queue_remove) | [L574](../../src/audio/folder_queue.c#L574) | [L181](../../src/audio/folder_queue.h#L181) |
| [`swap_songs`](../playlist-menu.md#swap_songs) | [L613](../../src/audio/folder_queue.c#L613) | — |
| [`folder_queue_shuffle`](../playlist-menu.md#folder_queue_shuffle) | [L632](../../src/audio/folder_queue.c#L632) | [L193](../../src/audio/folder_queue.h#L193) |

### `src/audio/mp3_player.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`wait_for_playback`](../playback-review.md#wait_for_playback) | [L100](../../src/audio/mp3_player.c#L100) | — |
| [`output_track`](../playback-review.md#output_track) | [L137](../../src/audio/mp3_player.c#L137) | — |
| [`recover_position`](../playback-review.md#recover_position) | [L220](../../src/audio/mp3_player.c#L220) | — |
| [`audio_thread`](../playback-review.md#audio_thread) | [L262](../../src/audio/mp3_player.c#L262) | — |
| [`collect_worker`](../playback-review.md#collect_worker) | [L329](../../src/audio/mp3_player.c#L329) | — |
| [`start_worker`](../playback-review.md#start_worker) | [L358](../../src/audio/mp3_player.c#L358) | — |
| [`mp3_update`](../playback-review.md#mp3_update) | [L424](../../src/audio/mp3_player.c#L424) | [L77](../../src/audio/mp3_player.h#L77) |
| [`mp3_stop`](../playback-review.md#mp3_stop) | [L481](../../src/audio/mp3_player.c#L481) | [L67](../../src/audio/mp3_player.h#L67) |
| [`mp3_shutdown`](../playback-review.md#mp3_shutdown) | [L523](../../src/audio/mp3_player.c#L523) | [L98](../../src/audio/mp3_player.h#L98) |
| [`mp3_wake`](../playback-review.md#mp3_wake) | [L606](../../src/audio/mp3_player.c#L606) | [L111](../../src/audio/mp3_player.h#L111) |
| [`mp3_prepare_sleep`](../playback-review.md#mp3_prepare_sleep) | [L501](../../src/audio/mp3_player.c#L501) | [L87](../../src/audio/mp3_player.h#L87) |
| [`mp3_play`](../playback-review.md#mp3_play) | [L555](../../src/audio/mp3_player.c#L555) | [L47](../../src/audio/mp3_player.h#L47) |
| [`mp3_toggle_pause`](../playback-review.md#mp3_toggle_pause) | [L633](../../src/audio/mp3_player.c#L633) | [L58](../../src/audio/mp3_player.h#L58) |
| [`mp3_state`](../playback-review.md#mp3_state) | [L663](../../src/audio/mp3_player.c#L663) | [L122](../../src/audio/mp3_player.h#L122) |
| [`mp3_seconds`](../playback-review.md#mp3_seconds) | [L677](../../src/audio/mp3_player.c#L677) | [L134](../../src/audio/mp3_player.h#L134) |
| [`mp3_name`](../playback-review.md#mp3_name) | [L701](../../src/audio/mp3_player.c#L701) | [L146](../../src/audio/mp3_player.h#L146) |

### `src/audio/cover.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`read_cover`](../006-artwork.md#read_cover) | [L351](../../src/audio/cover.c#L351) | — |
| [`make_cover`](../006-artwork.md#make_cover) | [L473](../../src/audio/cover.c#L473) | — |
| [`save_cover`](../006-artwork.md#save_cover) | [L394](../../src/audio/cover.c#L394) | — |
| [`index_covers`](../006-artwork.md#index_covers) | [L278](../../src/audio/cover.c#L278) | — |
| [`remember_cover`](../006-artwork.md#remember_cover) | [L316](../../src/audio/cover.c#L316) | — |
| [`cover_hash`](../006-artwork.md#cover_hash) | [L158](../../src/audio/cover.c#L158) | — |
| [`cover_tile`](../playlist.md#cover_tile) | [L182](../../src/audio/cover.c#L182) | [L146](../../src/audio/cover.h#L146) |
| [`cover_request_tile`](../playlist.md#cover_request_tile) | [L198](../../src/audio/cover.c#L198) | [L155](../../src/audio/cover.h#L155) |
| [`cover_read_tile`](../playlist.md#cover_read_tile) | [L221](../../src/audio/cover.c#L221) | [L163](../../src/audio/cover.h#L163) |
| [`cover_accept_tile`](../playlist.md#cover_accept_tile) | [L255](../../src/audio/cover.c#L255) | [L171](../../src/audio/cover.h#L171) |
| [`cover_step`](../006-artwork.md#cover_step) | [L793](../../src/audio/cover.c#L793) | [L101](../../src/audio/cover.h#L101) |
| [`next_picture_song`](../006-artwork.md#next_picture_song) | [L750](../../src/audio/cover.c#L750) | — |
| [`cover_has_room`](../006-artwork.md#cover_has_room) | [L450](../../src/audio/cover.c#L450) | — |
| [`fetch_cover`](../006-artwork.md#fetch_cover) | [L547](../../src/audio/cover.c#L547) | — |
| [`cover_scan_close`](../006-artwork.md#cover_scan_close) | [L713](../../src/audio/cover.c#L713) | [L120](../../src/audio/cover.h#L120) |
| [`cover_rebuild`](../cache-rebuild.md#cover_rebuild) | [L728](../../src/audio/cover.c#L728) | [L111](../../src/audio/cover.h#L111) |
| [`cover_spinner`](../006-artwork.md#cover_spinner) | [L889](../../src/audio/cover.c#L889) | [L130](../../src/audio/cover.h#L130) |
| [`cover_load`](../006-artwork.md#cover_load) | [L632](../../src/audio/cover.c#L632) | [L72](../../src/audio/cover.h#L72) |
| [`cover_publish`](../006-artwork.md#cover_publish) | [L676](../../src/audio/cover.c#L676) | [L83](../../src/audio/cover.h#L83) |

### `src/modules/graphics/artwork.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`module_start`](../006-artwork.md#module_start) | [L655](../../src/modules/graphics/artwork.c#L655) | — |
| [`read_artwork`](../006-artwork.md#read_artwork) | [L589](../../src/modules/graphics/artwork.c#L589) | — |
| [`read_picture_bytes`](../006-artwork.md#read_picture_bytes) | [L564](../../src/modules/graphics/artwork.c#L564) | — |
| [`make_album_tile`](../playlist.md#make_album_tile) | [L520](../../src/modules/graphics/artwork.c#L520) | — |
| [`module_stop`](../006-artwork.md#module_stop) | [L677](../../src/modules/graphics/artwork.c#L677) | — |
| [`prepare_crop`](../006-artwork.md#prepare_crop) | [L82](../../src/modules/graphics/artwork.c#L82) | — |
| [`sample_row`](../006-artwork.md#sample_row) | [L167](../../src/modules/graphics/artwork.c#L167) | — |
| [`cover_pixel`](../006-artwork.md#cover_pixel) | [L127](../../src/modules/graphics/artwork.c#L127) | — |
| [`decode_jpeg`](../006-artwork.md#decode_jpeg) | [L294](../../src/modules/graphics/artwork.c#L294) | — |
| [`jpeg_error`](../006-artwork.md#jpeg_error) | [L215](../../src/modules/graphics/artwork.c#L215) | — |
| [`jpeg_progress`](../006-artwork.md#jpeg_progress) | [L234](../../src/modules/graphics/artwork.c#L234) | — |
| [`cmyk_to_rgb`](../006-artwork.md#cmyk_to_rgb) | [L259](../../src/modules/graphics/artwork.c#L259) | — |
| [`decode_png`](../006-artwork.md#decode_png) | [L429](../../src/modules/graphics/artwork.c#L429) | — |

### `src/audio/flac_format.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`flac_format_supported`](../playback-review.md#flac_format_supported) | [L26](../../src/audio/flac_format.c#L26) | [L31](../../src/audio/flac_format.h#L31) |

### `src/audio/audio_format.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`audio_badge_rate`](../opus-playback.md#audio_badge_rate) | [L42](../../src/audio/audio_format.c#L42) | [L75](../../src/audio/audio_format.h#L75) |
| [`audio_uses_ffmpeg`](../ffmpeg-08.md#audio_uses_ffmpeg) | [L57](../../src/audio/audio_format.c#L57) | [L54](../../src/audio/audio_format.h#L54) |
| [`audio_format`](../playback-review.md#audio_format) | [L74](../../src/audio/audio_format.c#L74) | [L176](../../src/audio/audio_format.h#L176) |
| [`audio_little_word`](../playback-review.md#audio_little_word) | [L144](../../src/audio/audio_format.c#L144) | [L231](../../src/audio/audio_format.h#L231) |
| [`wave_frame_bytes`](../playback-review.md#wave_frame_bytes) | [L306](../../src/audio/audio_format.c#L306) | — |
| [`audio_wave`](../playback-review.md#audio_wave) | [L349](../../src/audio/audio_format.c#L349) | [L90](../../src/audio/audio_format.h#L90) |
| [`little_short`](../playback-review.md#little_short) | [L289](../../src/audio/audio_format.c#L289) | — |
| [`asf_text`](../playback-review.md#asf_text) | [L416](../../src/audio/audio_format.c#L416) | — |
| [`asf_credits`](../playback-review.md#asf_credits) | [L448](../../src/audio/audio_format.c#L448) | — |
| [`audio_wma`](../playback-review.md#audio_wma) | [L534](../../src/audio/audio_format.c#L534) | [L164](../../src/audio/audio_format.h#L164) |
| [`adts_rate`](../playback-review.md#adts_rate) | [L630](../../src/audio/audio_format.c#L630) | — |
| [`adts_packet`](../playback-review.md#adts_packet) | [L663](../../src/audio/audio_format.c#L663) | [L133](../../src/audio/audio_format.h#L133) |
| [`audio_atrac`](../playback-review.md#audio_atrac) | [L167](../../src/audio/audio_format.c#L167) | [L112](../../src/audio/audio_format.h#L112) |
| [`audio_ogg`](../vorbis-playback.md#audio_ogg) | [L701](../../src/audio/audio_format.c#L701) | [L199](../../src/audio/audio_format.h#L199) |
| [`audio_probe`](../playback-review.md#audio_probe) | [L787](../../src/audio/audio_format.c#L787) | [L220](../../src/audio/audio_format.h#L220) |

### `src/audio/matroska.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`matroska_candidate`](../matroska.md#matroska_candidate) | [L33](../../src/audio/matroska.c#L33) | [L53](../../src/audio/matroska.h#L53) |
| [`vint`](../matroska.md#vint) | [L53](../../src/audio/matroska.c#L53) | — |
| [`element`](../matroska.md#element) | [L93](../../src/audio/matroska.c#L93) | — |
| [`number`](../matroska.md#number) | [L130](../../src/audio/matroska.c#L130) | — |
| [`label`](../matroska.md#label) | [L155](../../src/audio/matroska.c#L155) | — |
| [`credits`](../matroska.md#credits) | [L175](../../src/audio/matroska.c#L175) | — |
| [`setup_packets`](../matroska.md#setup_packets) | [L255](../../src/audio/matroska.c#L255) | — |
| [`opus_setup`](../opus-playback.md#opus_setup) | [L312](../../src/audio/matroska.c#L312) | — |
| [`music_track`](../matroska.md#music_track) | [L352](../../src/audio/matroska.c#L352) | — |
| [`matroska_header`](../matroska.md#matroska_header) | [L419](../../src/audio/matroska.c#L419) | [L68](../../src/audio/matroska.h#L68) |
| [`split_block`](../matroska.md#split_block) | [L518](../../src/audio/matroska.c#L518) | — |
| [`matroska_packet`](../matroska.md#matroska_packet) | [L587](../../src/audio/matroska.c#L587) | [L82](../../src/audio/matroska.h#L82) |

### `src/audio/m4a.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`big_word`](../aac-playback.md#big_word) | [L44](../../src/audio/m4a.c#L44) | — |
| [`child`](../aac-playback.md#child) | [L61](../../src/audio/m4a.c#L61) | — |
| [`prefix`](../aac-playback.md#prefix) | [L94](../../src/audio/m4a.c#L94) | — |
| [`aac_profile`](../aac-playback.md#aac_profile) | [L128](../../src/audio/m4a.c#L128) | — |
| [`aac_rate`](../aac-playback.md#aac_rate) | [L214](../../src/audio/m4a.c#L214) | — |
| [`credit`](../aac-playback.md#credit) | [L276](../../src/audio/m4a.c#L276) | — |
| [`m4a_header`](../aac-playback.md#m4a_header) | [L313](../../src/audio/m4a.c#L313) | [L46](../../src/audio/m4a.h#L46) |
| [`packet_size`](../aac-playback.md#packet_size) | [L441](../../src/audio/m4a.c#L441) | — |
| [`m4a_position`](../aac-playback.md#m4a_position) | [L493](../../src/audio/m4a.c#L493) | [L60](../../src/audio/m4a.h#L60) |
| [`m4a_packet`](../aac-playback.md#m4a_packet) | [L521](../../src/audio/m4a.c#L521) | [L74](../../src/audio/m4a.h#L74) |

### `src/modules/codecs/aac.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`aac_decode`](../aac-playback.md#aac_decode) | [L55](../../src/modules/codecs/aac.c#L55) | — |
| [`module_start`](../aac-playback.md#module_start) | [L99](../../src/modules/codecs/aac.c#L99) | — |
| [`module_stop`](../aac-playback.md#module_stop) | [L157](../../src/modules/codecs/aac.c#L157) | — |

### `src/modules/codecs/he2.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`decode_packet`](../he-aac-stereo.md#decode_packet) | [L54](../../src/modules/codecs/he2.c#L54) | — |
| [`module_start`](../he-aac-stereo.md#module_start) | [L85](../../src/modules/codecs/he2.c#L85) | — |
| [`module_stop`](../he-aac-stereo.md#module_stop) | [L139](../../src/modules/codecs/he2.c#L139) | — |

### `src/modules/codecs/aac_main.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`main_packet`](../aac-main.md#main_packet) | [L55](../../src/modules/codecs/aac_main.c#L55) | — |
| [`module_start`](../aac-main.md#module_start) | [L98](../../src/modules/codecs/aac_main.c#L98) | — |
| [`module_stop`](../aac-main.md#module_stop) | [L144](../../src/modules/codecs/aac_main.c#L144) | — |

### `src/modules/codecs/aac_worker.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`decode_thread`](../aac-main.md#decode_thread) | [L36](../../src/modules/codecs/aac_worker.c#L36) | — |
| [`submit_packet`](../aac-main.md#submit_packet) | [L62](../../src/modules/codecs/aac_worker.c#L62) | — |
| [`aac_worker_start`](../aac-main.md#aac_worker_start) | [L89](../../src/modules/codecs/aac_worker.c#L89) | [L25](../../src/modules/codecs/aac_worker.h#L25) |
| [`aac_worker_stop`](../aac-main.md#aac_worker_stop) | [L116](../../src/modules/codecs/aac_worker.c#L116) | [L33](../../src/modules/codecs/aac_worker.h#L33) |

### `src/modules/codecs/at3.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`atrac_decode`](../atrac-playback.md#atrac_decode) | [L74](../../src/modules/codecs/at3.c#L74) | — |
| [`module_start`](../atrac-playback.md#module_start) | [L112](../../src/modules/codecs/at3.c#L112) | — |
| [`module_stop`](../atrac-playback.md#module_stop) | [L145](../../src/modules/codecs/at3.c#L145) | — |

### `src/modules/codecs/at1.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`prepare`](../minidisc.md#prepare) | [L73](../../src/modules/codecs/at1.c#L73) | — |
| [`rotate`](../minidisc.md#rotate) | [L120](../../src/modules/codecs/at1.c#L120) | — |
| [`synthesize`](../minidisc.md#synthesize) | [L138](../../src/modules/codecs/at1.c#L138) | — |
| [`join_bands`](../minidisc.md#join_bands) | [L208](../../src/modules/codecs/at1.c#L208) | — |
| [`bits`](../minidisc.md#bits) | [L243](../../src/modules/codecs/at1.c#L243) | — |
| [`unpack`](../minidisc.md#unpack) | [L264](../../src/modules/codecs/at1.c#L264) | — |
| [`render`](../minidisc.md#render) | [L331](../../src/modules/codecs/at1.c#L331) | — |
| [`at1_decode`](../minidisc.md#at1_decode) | [L370](../../src/modules/codecs/at1.c#L370) | — |
| [`module_start`](../minidisc.md#module_start) | [L390](../../src/modules/codecs/at1.c#L390) | — |
| [`module_stop`](../minidisc.md#module_stop) | [L413](../../src/modules/codecs/at1.c#L413) | — |

### `tests/check-atrac1.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`main`](../minidisc.md#main) | [L28](../../tests/check-atrac1.c#L28) | — |

### `src/modules/system/wml.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`module_start`](../wma-startup.md#module_start) | [L37](../../src/modules/system/wml.c#L37) | — |
| [`module_stop`](../wma-startup.md#module_stop) | [L60](../../src/modules/system/wml.c#L60) | — |

### `src/modules/codecs/wma.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`wma_bytes`](../wma-playback.md#wma_bytes) | [L65](../../src/modules/codecs/wma.c#L65) | — |
| [`wma_seek`](../wma-playback.md#wma_seek) | [L83](../../src/modules/codecs/wma.c#L83) | — |
| [`wma_close`](../wma-playback.md#wma_close) | [L99](../../src/modules/codecs/wma.c#L99) | — |
| [`wma_fill`](../wma-playback.md#wma_fill) | [L120](../../src/modules/codecs/wma.c#L120) | — |
| [`wma_read`](../wma-playback.md#wma_read) | [L168](../../src/modules/codecs/wma.c#L168) | — |
| [`wma_open`](../wma-playback.md#wma_open) | [L201](../../src/modules/codecs/wma.c#L201) | — |
| [`module_start`](../wma-playback.md#module_start) | [L252](../../src/modules/codecs/wma.c#L252) | — |
| [`module_stop`](../wma-playback.md#module_stop) | [L277](../../src/modules/codecs/wma.c#L277) | — |

### `src/modules/codecs/opus.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`opus_close_song`](../opus-playback.md#opus_close_song) | [L61](../../src/modules/codecs/opus.c#L61) | — |
| [`opus_open_song`](../opus-playback.md#opus_open_song) | [L85](../../src/modules/codecs/opus.c#L85) | — |
| [`opus_next_packet`](../opus-playback.md#opus_next_packet) | [L136](../../src/modules/codecs/opus.c#L136) | — |
| [`opus_read_song`](../opus-playback.md#opus_read_song) | [L185](../../src/modules/codecs/opus.c#L185) | — |
| [`opus_command`](../opus-playback.md#opus_command) | [L227](../../src/modules/codecs/opus.c#L227) | — |
| [`module_start`](../opus-playback.md#module_start) | [L259](../../src/modules/codecs/opus.c#L259) | — |
| [`module_stop`](../opus-playback.md#module_stop) | [L279](../../src/modules/codecs/opus.c#L279) | — |

### `src/modules/codecs/ogg.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`movie_close`](../matroska.md#movie_close) | [L67](../../src/modules/codecs/ogg.c#L67) | — |
| [`movie_packet`](../matroska.md#movie_packet) | [L92](../../src/modules/codecs/ogg.c#L92) | — |
| [`movie_open`](../matroska.md#movie_open) | [L113](../../src/modules/codecs/ogg.c#L113) | — |
| [`movie_decode`](../matroska.md#movie_decode) | [L157](../../src/modules/codecs/ogg.c#L157) | — |
| [`movie_read`](../matroska.md#movie_read) | [L197](../../src/modules/codecs/ogg.c#L197) | — |
| [`vorbis_open`](../vorbis-playback.md#vorbis_open) | [L250](../../src/modules/codecs/ogg.c#L250) | — |
| [`vorbis_read`](../vorbis-playback.md#vorbis_read) | [L299](../../src/modules/codecs/ogg.c#L299) | — |
| [`vorbis_command`](../vorbis-playback.md#vorbis_command) | [L333](../../src/modules/codecs/ogg.c#L333) | — |
| [`module_start`](../vorbis-playback.md#module_start) | [L367](../../src/modules/codecs/ogg.c#L367) | — |
| [`module_stop`](../vorbis-playback.md#module_stop) | [L387](../../src/modules/codecs/ogg.c#L387) | — |

### `src/modules/codecs/ffmpeg.c`

| Function | Source | Declaration |
| --- | --- | --- |
| [`module_start`](../ffmpeg-08.md#module_start) | [L273](../../src/modules/codecs/ffmpeg.c#L273) | — |
| [`ffmpeg_command`](../ffmpeg-08.md#ffmpeg_command) | [L237](../../src/modules/codecs/ffmpeg.c#L237) | — |
| [`ffmpeg_open`](../ffmpeg-08.md#ffmpeg_open) | [L123](../../src/modules/codecs/ffmpeg.c#L123) | — |
| [`ffmpeg_next`](../ffmpeg-08.md#ffmpeg_next) | [L61](../../src/modules/codecs/ffmpeg.c#L61) | — |
| [`ffmpeg_sample`](../ffmpeg-08.md#ffmpeg_sample) | [L165](../../src/modules/codecs/ffmpeg.c#L165) | — |
| [`ffmpeg_read`](../ffmpeg-08.md#ffmpeg_read) | [L189](../../src/modules/codecs/ffmpeg.c#L189) | — |
| [`module_stop`](../ffmpeg-08.md#module_stop) | [L295](../../src/modules/codecs/ffmpeg.c#L295) | — |

### `src/modules/codecs/flac.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`flac_header`](../playback-review.md#flac_header) | [L58](../../src/modules/codecs/flac.c#L58) | — |
| [`flac_frame`](../playback-review.md#flac_frame) | [L92](../../src/modules/codecs/flac.c#L92) | — |
| [`flac_open`](../playback-review.md#flac_open) | [L155](../../src/modules/codecs/flac.c#L155) | — |
| [`flac_read`](../playback-review.md#flac_read) | [L190](../../src/modules/codecs/flac.c#L190) | — |
| [`flac_command`](../playback-review.md#flac_command) | [L240](../../src/modules/codecs/flac.c#L240) | — |
| [`module_start`](../playback-review.md#module_start) | [L274](../../src/modules/codecs/flac.c#L274) | — |
| [`module_stop`](../playback-review.md#module_stop) | [L296](../../src/modules/codecs/flac.c#L296) | — |
| [`flac_error`](../playback-review.md#flac_error) | [L136](../../src/modules/codecs/flac.c#L136) | — |

### `src/audio/pcm_reader.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`pcm_init`](../playback-review.md#pcm_init) | [L88](../../src/audio/pcm_reader.c#L88) | [L28](../../src/audio/pcm_reader.h#L28) |
| [`pcm_release`](../playback-review.md#pcm_release) | [L115](../../src/audio/pcm_reader.c#L115) | [L38](../../src/audio/pcm_reader.h#L38) |
| [`pcm_load_mp3`](../playback-review.md#pcm_load_mp3) | [L163](../../src/audio/pcm_reader.c#L163) | [L51](../../src/audio/pcm_reader.h#L51) |
| [`load_software`](../playback-review.md#load_software) | [L202](../../src/audio/pcm_reader.c#L202) | — |
| [`prepare_wma`](../playback-review.md#prepare_wma) | [L245](../../src/audio/pcm_reader.c#L245) | — |
| [`pcm_shutdown`](../playback-review.md#pcm_shutdown) | [L282](../../src/audio/pcm_reader.c#L282) | [L61](../../src/audio/pcm_reader.h#L61) |
| [`open_wma`](../playback-review.md#open_wma) | [L306](../../src/audio/pcm_reader.c#L306) | — |
| [`open_atrac`](../playback-review.md#open_atrac) | [L356](../../src/audio/pcm_reader.c#L356) | — |
| [`open_aac`](../playback-review.md#open_aac) | [L416](../../src/audio/pcm_reader.c#L416) | — |
| [`read_aac`](../playback-review.md#read_aac) | [L496](../../src/audio/pcm_reader.c#L496) | — |
| [`pcm_close`](../playback-review.md#pcm_close) | [L521](../../src/audio/pcm_reader.c#L521) | [L99](../../src/audio/pcm_reader.h#L99) |
| [`pcm_open`](../playback-review.md#pcm_open) | [L552](../../src/audio/pcm_reader.c#L552) | [L75](../../src/audio/pcm_reader.h#L75) |
| [`read_wave`](../playback-review.md#read_wave) | [L609](../../src/audio/pcm_reader.c#L609) | — |
| [`pcm_read`](../playback-review.md#pcm_read) | [L657](../../src/audio/pcm_reader.c#L657) | [L90](../../src/audio/pcm_reader.h#L90) |

### `src/modules/codecs/mp3.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`stream_start`](../playback-review.md#stream_start) | [L84](../../src/modules/codecs/mp3.c#L84) | — |
| [`packet_size`](../playback-review.md#packet_size) | [L134](../../src/modules/codecs/mp3.c#L134) | — |
| [`info_start`](../playback-review.md#info_start) | [L172](../../src/modules/codecs/mp3.c#L172) | — |
| [`prime_history`](../playback-review.md#prime_history) | [L256](../../src/modules/codecs/mp3.c#L256) | — |
| [`resume_start`](../playback-review.md#resume_start) | [L318](../../src/modules/codecs/mp3.c#L318) | — |
| [`refill`](../playback-review.md#refill) | [L384](../../src/modules/codecs/mp3.c#L384) | — |
| [`mp3_close`](../playback-review.md#mp3_close) | [L434](../../src/modules/codecs/mp3.c#L434) | — |
| [`mp3_read`](../playback-review.md#mp3_read) | [L467](../../src/modules/codecs/mp3.c#L467) | — |
| [`mp3_open`](../playback-review.md#mp3_open) | [L527](../../src/modules/codecs/mp3.c#L527) | — |
| [`module_start`](../mp3-module.md#module_start) | [L656](../../src/modules/codecs/mp3.c#L656) | — |
| [`module_stop`](../mp3-module.md#module_stop) | [L676](../../src/modules/codecs/mp3.c#L676) | — |

### `src/audio/decoder.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`decoder_close`](../playback-review.md#decoder_close) | [L30](../../src/audio/decoder.c#L30) | [L85](../../src/audio/decoder.h#L85) |
| [`decoder_open`](../playback-review.md#decoder_open) | [L58](../../src/audio/decoder.c#L58) | [L49](../../src/audio/decoder.h#L49) |
| [`decoder_read`](../playback-review.md#decoder_read) | [L126](../../src/audio/decoder.c#L126) | [L73](../../src/audio/decoder.h#L73) |

### `src/audio/audio_output.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`audio_output_close`](../playback-review.md#audio_output_close) | [L32](../../src/audio/audio_output.c#L32) | [L55](../../src/audio/audio_output.h#L55) |
| [`audio_output_write`](../playback-review.md#audio_output_write) | [L69](../../src/audio/audio_output.c#L69) | [L40](../../src/audio/audio_output.h#L40) |

### `src/audio/track_info.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`read_size`](../003-now-playing.md#read_size) | [L48](../../src/audio/track_info.c#L48) | — |
| [`picture_range`](../006-artwork.md#picture_range) | [L148](../../src/audio/track_info.c#L148) | — |
| [`mp3_front_cover`](../006-artwork.md#mp3_front_cover) | [L197](../../src/audio/track_info.c#L197) | [L53](../../src/audio/artwork.h#L53) |
| [`decode_label`](../003-now-playing.md#decode_label) | [L79](../../src/audio/track_info.c#L79) | — |
| [`find_letter`](../japanese.md#find_letter) | [L255](../../src/lib/music_text.c#L255) | — |
| [`read_music_font`](../japanese.md#read_music_font) | [L164](../../src/lib/music_text.c#L164) | — |
| [`check_tables`](../integrity.md#check_tables) | [L44](../../src/lib/music_text.c#L44) | — |
| [`music_font_check`](../integrity.md#music_font_check) | [L113](../../src/lib/music_text.c#L113) | [L33](../../src/lib/music_text.h#L33) |
| [`music_font_prepare`](../japanese.md#music_font_prepare) | [L191](../../src/lib/music_text.c#L191) | [L45](../../src/lib/music_text.h#L45) |
| [`music_font_publish`](../japanese.md#music_font_publish) | [L236](../../src/lib/music_text.c#L236) | [L54](../../src/lib/music_text.h#L54) |
| [`music_put`](../japanese.md#music_put) | [L302](../../src/lib/music_text.c#L302) | [L67](../../src/lib/music_text.h#L67) |
| [`music_next`](../japanese.md#music_next) | [L332](../../src/lib/music_text.c#L332) | [L80](../../src/lib/music_text.h#L80) |
| [`music_filename`](../japanese.md#music_filename) | [L369](../../src/lib/music_text.c#L369) | [L93](../../src/lib/music_text.h#L93) |
| [`music_prefix`](../japanese.md#music_prefix) | [L428](../../src/lib/music_text.c#L428) | [L106](../../src/lib/music_text.h#L106) |
| [`music_bitmap`](../japanese.md#music_bitmap) | [L283](../../src/lib/music_text.c#L283) | [L117](../../src/lib/music_text.h#L117) |
| [`read_tags`](../003-now-playing.md#read_tags) | [L251](../../src/audio/track_info.c#L251) | — |
| [`track_info_defaults`](../003-now-playing.md#track_info_defaults) | [L596](../../src/audio/track_info.c#L596) | [L63](../../src/audio/track_info.h#L63) |
| [`read_credits`](../003-now-playing.md#read_credits) | [L372](../../src/audio/track_info.c#L372) | — |
| [`ogg_length`](../vorbis-playback.md#ogg_length) | [L466](../../src/audio/track_info.c#L466) | — |
| [`ogg_details`](../vorbis-playback.md#ogg_details) | [L525](../../src/audio/track_info.c#L525) | — |
| [`find_credits`](../003-now-playing.md#find_credits) | [L555](../../src/audio/track_info.c#L555) | — |
| [`mp3_properties`](../song-information.md#mp3_properties) | [L631](../../src/audio/track_info.c#L631) | — |
| [`read_properties`](../song-information.md#read_properties) | [L715](../../src/audio/track_info.c#L715) | — |
| [`track_info_load`](../003-now-playing.md#track_info_load) | [L781](../../src/audio/track_info.c#L781) | [L87](../../src/audio/track_info.h#L87) |

### `src/files/file_worker.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`compare_entries`](../005-file-worker.md#compare_entries) | [L170](../../src/files/file_worker.c#L170) | — |
| [`read_badges`](../005-file-worker.md#read_badges) | [L329](../../src/files/file_worker.c#L329) | — |
| [`scan_folder`](../005-file-worker.md#scan_folder) | [L200](../../src/files/file_worker.c#L200) | — |
| [`file_thread`](../005-file-worker.md#file_thread) | [L466](../../src/files/file_worker.c#L466) | — |
| [`file_worker_start`](../005-file-worker.md#file_worker_start) | [L682](../../src/files/file_worker.c#L682) | [L90](../../src/files/file_worker.h#L90) |
| [`file_worker_cancel_scan`](../005-file-worker.md#file_worker_cancel_scan) | [L723](../../src/files/file_worker.c#L723) | [L114](../../src/files/file_worker.h#L114) |
| [`file_worker_scan`](../005-file-worker.md#file_worker_scan) | [L746](../../src/files/file_worker.c#L746) | [L105](../../src/files/file_worker.h#L105) |
| [`file_worker_track`](../005-file-worker.md#file_worker_track) | [L788](../../src/files/file_worker.c#L788) | [L130](../../src/files/file_worker.h#L130) |
| [`file_worker_inspect`](../song-information.md#file_worker_inspect) | [L820](../../src/files/file_worker.c#L820) | [L149](../../src/files/file_worker.h#L149) |
| [`file_worker_information`](../song-information.md#file_worker_information) | [L840](../../src/files/file_worker.c#L840) | [L160](../../src/files/file_worker.h#L160) |
| [`file_worker_publish`](../library-refresh.md#file_worker_publish) | [L854](../../src/files/file_worker.c#L854) | [L208](../../src/files/file_worker.h#L208) |
| [`file_worker_indexing`](../library-refresh.md#file_worker_indexing) | [L873](../../src/files/file_worker.c#L873) | [L217](../../src/files/file_worker.h#L217) |
| [`file_worker_rebuild`](../cache-rebuild.md#file_worker_rebuild) | [L903](../../src/files/file_worker.c#L903) | [L235](../../src/files/file_worker.h#L235) |
| [`file_worker_theme`](../theme-design.md#file_worker_theme) | [L887](../../src/files/file_worker.c#L887) | [L68](../../src/files/file_worker.h#L68) |
| [`file_worker_cache_status`](../cache-rebuild.md#file_worker_cache_status) | [L917](../../src/files/file_worker.c#L917) | [L244](../../src/files/file_worker.h#L244) |
| [`file_worker_problem`](../integrity.md#file_worker_problem) | [L930](../../src/files/file_worker.c#L930) | [L253](../../src/files/file_worker.h#L253) |
| [`file_worker_poll`](../005-file-worker.md#file_worker_poll) | [L951](../../src/files/file_worker.c#L951) | [L177](../../src/files/file_worker.h#L177) |
| [`write_playlist`](../playlist-menu.md#write_playlist) | [L389](../../src/files/file_worker.c#L389) | — |
| [`file_worker_edit`](../playlist-menu.md#file_worker_edit) | [L652](../../src/files/file_worker.c#L652) | [L79](../../src/files/file_worker.h#L79) |
| [`file_worker_shutdown`](../005-file-worker.md#file_worker_shutdown) | [L1246](../../src/files/file_worker.c#L1246) | [L197](../../src/files/file_worker.h#L197) |
| [`file_worker_prepare_sleep`](../005-file-worker.md#file_worker_prepare_sleep) | [L1214](../../src/files/file_worker.c#L1214) | [L187](../../src/files/file_worker.h#L187) |

### `src/files/collections.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`collections_add`](../playlist.md#collections_add) | [L101](../../src/files/collections.c#L101) | — |
| [`clear_index`](../library-refresh.md#clear_index) | [L150](../../src/files/collections.c#L150) | — |
| [`collections_discard`](../library-refresh.md#collections_discard) | [L166](../../src/files/collections.c#L166) | [L127](../../src/files/collections.h#L127) |
| [`sort_index`](../library-refresh.md#sort_index) | [L185](../../src/files/collections.c#L185) | — |
| [`read_index`](../library-refresh.md#read_index) | [L252](../../src/files/collections.c#L252) | — |
| [`cache_rename`](../library-refresh.md#cache_rename) | [L338](../../src/files/collections.c#L338) | [L108](../../src/files/collections.h#L108) |
| [`collections_save`](../library-refresh.md#collections_save) | [L364](../../src/files/collections.c#L364) | [L118](../../src/files/collections.h#L118) |
| [`collections_scan`](../library-refresh.md#collections_scan) | [L438](../../src/files/collections.c#L438) | [L86](../../src/files/collections.h#L86) |
| [`compare_collection`](../playlist.md#compare_collection) | [L85](../../src/files/collections.c#L85) | — |
| [`collections_publish`](../playlist.md#collections_publish) | [L201](../../src/files/collections.c#L201) | [L96](../../src/files/collections.h#L96) |
| [`collections_ready`](../playlist.md#collections_ready) | [L563](../../src/files/collections.c#L563) | [L136](../../src/files/collections.h#L136) |
| [`collections_path`](../playlist-menu.md#collections_path) | [L576](../../src/files/collections.c#L576) | [L147](../../src/files/collections.h#L147) |
| [`collections_reserve`](../playlist-menu.md#collections_reserve) | [L591](../../src/files/collections.c#L591) | [L157](../../src/files/collections.h#L157) |
| [`collections_commit`](../playlist-menu.md#collections_commit) | [L617](../../src/files/collections.c#L617) | [L169](../../src/files/collections.h#L169) |
| [`resolve_song`](../playlist.md#resolve_song) | [L659](../../src/files/collections.c#L659) | — |
| [`next_mix_song`](../playlist-menu.md#next_mix_song) | [L718](../../src/files/collections.c#L718) | — |
| [`format_mix_line`](../playlist-menu.md#format_mix_line) | [L786](../../src/files/collections.c#L786) | — |
| [`collections_append`](../playlist-menu.md#collections_append) | [L826](../../src/files/collections.c#L826) | [L194](../../src/files/collections.h#L194) |
| [`collections_export`](../playlist-menu.md#collections_export) | [L1115](../../src/files/collections.c#L1115) | [L207](../../src/files/collections.h#L207) |
| [`copy_prefix`](../playlist-menu.md#copy_prefix) | [L922](../../src/files/collections.c#L922) | — |
| [`copy_range`](../playlist-menu.md#copy_range) | [L991](../../src/files/collections.c#L991) | — |
| [`shuffle_mix`](../playlist-menu.md#shuffle_mix) | [L1022](../../src/files/collections.c#L1022) | — |
| [`collections_read_mix`](../playlist.md#collections_read_mix) | [L870](../../src/files/collections.c#L870) | [L182](../../src/files/collections.h#L182) |

### `src/input/controls.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`controls_hold_phase`](controls.md#controls_hold_phase) | [L450](../../src/input/controls.c#L450) | [L165](../../src/input/controls.h#L165) |
| [`write_controls`](controls.md#write_controls) | [L129](../../src/input/controls.c#L129) | — |
| [`controls_save`](controls.md#controls_save) | [L157](../../src/input/controls.c#L157) | [L116](../../src/input/controls.h#L116) |
| [`controls_listen`](controls.md#controls_listen) | [L194](../../src/input/controls.c#L194) | [L98](../../src/input/controls.h#L98) |
| [`controls_listening`](controls.md#controls_listening) | [L205](../../src/input/controls.c#L205) | [L107](../../src/input/controls.h#L107) |
| [`capture_button`](controls.md#capture_button) | [L219](../../src/input/controls.c#L219) | — |
| [`validate_controls`](controls.md#validate_controls) | [L264](../../src/input/controls.c#L264) | — |
| [`read_controls`](../integrity.md#read_controls) | [L291](../../src/input/controls.c#L291) | — |
| [`controls_check`](../integrity.md#controls_check) | [L396](../../src/input/controls.c#L396) | [L78](../../src/input/controls.h#L78) |
| [`controls_load`](controls.md#controls_load) | [L407](../../src/input/controls.c#L407) | [L68](../../src/input/controls.h#L68) |
| [`controls_button`](controls.md#controls_button) | [L421](../../src/input/controls.c#L421) | [L88](../../src/input/controls.h#L88) |
| [`key_mask`](controls.md#key_mask) | [L433](../../src/input/controls.c#L433) | — |
| [`controls_read`](controls.md#controls_read) | [L479](../../src/input/controls.c#L479) | [L183](../../src/input/controls.h#L183) |

### `src/lib/graphics/framebuffer.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`prepare_font`](framebuffer.md#prepare_font) | [L320](../../src/lib/graphics/framebuffer.c#L320) | — |
| [`finish_list`](framebuffer.md#finish_list) | [L367](../../src/lib/graphics/framebuffer.c#L367) | — |
| [`read_atlas`](framebuffer.md#read_atlas) | [L388](../../src/lib/graphics/framebuffer.c#L388) | — |
| [`upload_page`](framebuffer.md#upload_page) | [L439](../../src/lib/graphics/framebuffer.c#L439) | — |
| [`load_theme`](framebuffer.md#load_theme) | [L482](../../src/lib/graphics/framebuffer.c#L482) | — |
| [`framebuffer_install_theme`](../cache-rebuild.md#framebuffer_install_theme) | [L538](../../src/lib/graphics/framebuffer.c#L538) | [L374](../../src/lib/graphics/framebuffer.h#L374) |
| [`reserve_draw`](framebuffer.md#reserve_draw) | [L579](../../src/lib/graphics/framebuffer.c#L579) | — |
| [`framebuffer_rgb`](framebuffer.md#framebuffer_rgb) | [L603](../../src/lib/graphics/framebuffer.c#L603) | [L211](../../src/lib/graphics/framebuffer.h#L211) |
| [`framebuffer_begin_frame`](framebuffer.md#framebuffer_begin_frame) | [L618](../../src/lib/graphics/framebuffer.c#L618) | [L236](../../src/lib/graphics/framebuffer.h#L236) |
| [`framebuffer_init`](framebuffer.md#framebuffer_init) | [L645](../../src/lib/graphics/framebuffer.c#L645) | [L227](../../src/lib/graphics/framebuffer.h#L227) |
| [`framebuffer_swap_buffers`](framebuffer.md#framebuffer_swap_buffers) | [L720](../../src/lib/graphics/framebuffer.c#L720) | [L267](../../src/lib/graphics/framebuffer.h#L267) |
| [`framebuffer_shutdown`](framebuffer.md#framebuffer_shutdown) | [L750](../../src/lib/graphics/framebuffer.c#L750) | [L246](../../src/lib/graphics/framebuffer.h#L246) |
| [`framebuffer_clear`](framebuffer.md#framebuffer_clear) | [L779](../../src/lib/graphics/framebuffer.c#L779) | [L277](../../src/lib/graphics/framebuffer.h#L277) |
| [`framebuffer_fill_rect`](framebuffer.md#framebuffer_fill_rect) | [L808](../../src/lib/graphics/framebuffer.c#L808) | [L293](../../src/lib/graphics/framebuffer.h#L293) |
| [`bind_page`](framebuffer.md#bind_page) | [L860](../../src/lib/graphics/framebuffer.c#L860) | — |
| [`write_sprite`](framebuffer.md#write_sprite) | [L921](../../src/lib/graphics/framebuffer.c#L921) | — |
| [`framebuffer_draw_region`](framebuffer.md#framebuffer_draw_region) | [L954](../../src/lib/graphics/framebuffer.c#L954) | [L316](../../src/lib/graphics/framebuffer.h#L316) |
| [`select_backgrounds`](framebuffer.md#select_backgrounds) | [L1021](../../src/lib/graphics/framebuffer.c#L1021) | — |
| [`framebuffer_background`](framebuffer.md#framebuffer_background) | [L1081](../../src/lib/graphics/framebuffer.c#L1081) | [L115](../../src/lib/graphics/framebuffer.h#L115) |
| [`framebuffer_strip`](../theme-design.md#framebuffer_strip) | [L1110](../../src/lib/graphics/framebuffer.c#L1110) | [L133](../../src/lib/graphics/framebuffer.h#L133) |
| [`framebuffer_icon`](framebuffer.md#framebuffer_icon) | [L1158](../../src/lib/graphics/framebuffer.c#L1158) | [L196](../../src/lib/graphics/framebuffer.h#L196) |
| [`framebuffer_button`](framebuffer.md#framebuffer_button) | [L1235](../../src/lib/graphics/framebuffer.c#L1235) | [L145](../../src/lib/graphics/framebuffer.h#L145) |
| [`framebuffer_binding`](framebuffer.md#framebuffer_binding) | [L1211](../../src/lib/graphics/framebuffer.c#L1211) | [L158](../../src/lib/graphics/framebuffer.h#L158) |
| [`framebuffer_text`](framebuffer.md#framebuffer_text) | [L1271](../../src/lib/graphics/framebuffer.c#L1271) | [L331](../../src/lib/graphics/framebuffer.h#L331) |
| [`music_region`](../japanese.md#music_region) | [L1347](../../src/lib/graphics/framebuffer.c#L1347) | — |
| [`framebuffer_music`](../japanese.md#framebuffer_music) | [L1391](../../src/lib/graphics/framebuffer.c#L1391) | [L346](../../src/lib/graphics/framebuffer.h#L346) |
| [`framebuffer_tab_header`](framebuffer.md#framebuffer_tab_header) | [L1473](../../src/lib/graphics/framebuffer.c#L1473) | [L363](../../src/lib/graphics/framebuffer.h#L363) |

### `src/lib/graphics/theme_cache.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`checksum`](../cache-rebuild.md#checksum) | [L104](../../src/lib/graphics/theme_cache.c#L104) | — |
| [`read_exact`](../cache-rebuild.md#read_exact) | [L122](../../src/lib/graphics/theme_cache.c#L122) | — |
| [`theme_cache_load`](../cache-rebuild.md#theme_cache_load) | [L145](../../src/lib/graphics/theme_cache.c#L145) | [L90](../../src/lib/graphics/theme_cache.h#L90) |
| [`theme_cache_select`](../theme-design.md#theme_cache_select) | [L361](../../src/lib/graphics/theme_cache.c#L361) | [L65](../../src/lib/graphics/theme_cache.h#L65) |
| [`select_design`](../theme-design.md#select_design) | [L321](../../src/lib/graphics/theme_cache.c#L321) | — |
| [`theme_cache_stage`](../theme-design.md#theme_cache_stage) | [L379](../../src/lib/graphics/theme_cache.c#L379) | [L77](../../src/lib/graphics/theme_cache.h#L77) |
| [`install_file`](../cache-rebuild.md#install_file) | [L181](../../src/lib/graphics/theme_cache.c#L181) | — |
| [`read_colors`](../cache-rebuild.md#read_colors) | [L221](../../src/lib/graphics/theme_cache.c#L221) | — |
| [`source_path`](../integrity.md#source_path) | [L266](../../src/lib/graphics/theme_cache.c#L266) | — |
| [`theme_sources_present`](../integrity.md#theme_sources_present) | [L288](../../src/lib/graphics/theme_cache.c#L288) | [L119](../../src/lib/graphics/theme_cache.h#L119) |
| [`describe_sheet`](../cache-rebuild.md#describe_sheet) | [L425](../../src/lib/graphics/theme_cache.c#L425) | — |
| [`convert_sheet`](../cache-rebuild.md#convert_sheet) | [L479](../../src/lib/graphics/theme_cache.c#L479) | — |
| [`theme_cache_step`](../cache-rebuild.md#theme_cache_step) | [L530](../../src/lib/graphics/theme_cache.c#L530) | [L106](../../src/lib/graphics/theme_cache.h#L106) |

### `src/modules/graphics/theme.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`place_pixels`](../cache-rebuild.md#place_pixels) | [L38](../../src/modules/graphics/theme.c#L38) | — |
| [`decode_piece`](../cache-rebuild.md#decode_piece) | [L83](../../src/modules/graphics/theme.c#L83) | — |
| [`build_sheet`](../cache-rebuild.md#build_sheet) | [L115](../../src/modules/graphics/theme.c#L115) | — |
| [`module_start`](../cache-rebuild.md#module_start) | [L140](../../src/modules/graphics/theme.c#L140) | — |
| [`module_stop`](../cache-rebuild.md#module_stop) | [L159](../../src/modules/graphics/theme.c#L159) | — |

### `src/lib/init_subsystems/psp_callbacks.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`exit_callback`](../playback-review.md#exit_callback) | [L261](../../src/lib/init_subsystems/psp_callbacks.c#L261) | — |
| [`psp_request_exit`](../playback-review.md#psp_request_exit) | [L244](../../src/lib/init_subsystems/psp_callbacks.c#L244) | [L81](../../src/lib/init_subsystems/psp_callbacks.h#L81) |
| [`power_callback`](../playback-review.md#power_callback) | [L75](../../src/lib/init_subsystems/psp_callbacks.c#L75) | — |
| [`psp_take_power_events`](../playback-review.md#psp_take_power_events) | [L189](../../src/lib/init_subsystems/psp_callbacks.c#L189) | [L38](../../src/lib/init_subsystems/psp_callbacks.h#L38) |
| [`psp_sleep_prepared`](../playback-review.md#psp_sleep_prepared) | [L204](../../src/lib/init_subsystems/psp_callbacks.c#L204) | [L50](../../src/lib/init_subsystems/psp_callbacks.h#L50) |
| [`psp_sleep_finished`](../playback-review.md#psp_sleep_finished) | [L227](../../src/lib/init_subsystems/psp_callbacks.c#L227) | [L60](../../src/lib/init_subsystems/psp_callbacks.h#L60) |
| [`callback_thread`](../playback-review.md#callback_thread) | [L286](../../src/lib/init_subsystems/psp_callbacks.c#L286) | — |
| [`psp_setup_callbacks`](../playback-review.md#psp_setup_callbacks) | [L323](../../src/lib/init_subsystems/psp_callbacks.c#L323) | [L72](../../src/lib/init_subsystems/psp_callbacks.h#L72) |
| [`psp_exit_requested`](../playback-review.md#psp_exit_requested) | [L347](../../src/lib/init_subsystems/psp_callbacks.c#L347) | [L92](../../src/lib/init_subsystems/psp_callbacks.h#L92) |

### `src/lib/psp_service.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`psp_service_start`](../volume-startup.md#psp_service_start) | [L58](../../src/lib/psp_service.c#L58) | [L47](../../src/lib/psp_service.h#L47) |
| [`psp_service_release`](../volume-startup.md#psp_service_release) | [L26](../../src/lib/psp_service.c#L26) | [L58](../../src/lib/psp_service.h#L58) |
### `src/lib/package.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`include_byte`](../integrity.md#include_byte) | [L100](../../src/lib/package.c#L100) | — |
| [`package_begin`](../integrity.md#package_begin) | [L63](../../src/lib/package.c#L63) | [L30](../../src/lib/package.h#L30) |
| [`matches_file`](../integrity.md#matches_file) | [L128](../../src/lib/package.c#L128) | — |
| [`verify_file`](../integrity.md#verify_file) | [L174](../../src/lib/package.c#L174) | — |
| [`package_step`](../integrity.md#package_step) | [L208](../../src/lib/package.c#L208) | [L45](../../src/lib/package.h#L45) |
| [`package_load`](../integrity.md#package_load) | [L265](../../src/lib/package.c#L265) | [L61](../../src/lib/package.h#L61) |
| [`package_required`](../integrity.md#package_required) | [L308](../../src/lib/package.c#L308) | [L72](../../src/lib/package.h#L72) |
| [`__wrap_fopen`](../integrity.md#__wrap_fopen) | [L46](../../tests/psplink/package_probe.c#L46) | — |
| [`accept_module`](../integrity.md#accept_module) | [L62](../../tests/psplink/package_probe.c#L62) | — |
| [`main`](../integrity.md#main) | [L77](../../tests/psplink/package_probe.c#L77) | — |

### `src/modules/system/volume.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`module_start`](../volume-startup.md#module_start) | [L32](../../src/modules/system/volume.c#L32) | — |
| [`module_stop`](../volume-startup.md#module_stop) | [L54](../../src/modules/system/volume.c#L54) | — |

### `src/lib/psp_status.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`psp_status_init`](../volume-startup.md#psp_status_init) | [L130](../../src/lib/psp_status.c#L130) | [L78](../../src/lib/psp_status.h#L78) |
| [`psp_status_shutdown`](../volume-startup.md#psp_status_shutdown) | [L87](../../src/lib/psp_status.c#L87) | [L87](../../src/lib/psp_status.h#L87) |
| [`psp_status_read`](../003-device-status.md#psp_status_read) | [L212](../../src/lib/psp_status.c#L212) | [L48](../../src/lib/psp_status.h#L48) |
| [`psp_status_guard`](../hold-guard.md#psp_status_guard) | [L67](../../src/lib/psp_status.c#L67) | [L68](../../src/lib/psp_status.h#L68) |
| [`psp_status_hold_sound`](../hold-guard.md#psp_status_hold_sound) | [L233](../../src/lib/psp_status.c#L233) | [L99](../../src/lib/psp_status.h#L99) |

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
| [`file_browser_resume`](../002-folder-playback.md#file_browser_resume) | [L116](../../src/screens/file_browser_screen.c#L116) | [L89](../../src/screens/file_browser_screen.h#L89) |
| [`file_browser_open`](../002-folder-playback.md#file_browser_open) | [L130](../../src/screens/file_browser_screen.c#L130) | [L43](../../src/screens/file_browser_screen.h#L43) |
| [`remembered_row`](../002-folder-playback.md#remembered_row) | [L154](../../src/screens/file_browser_screen.c#L154) | — |
| [`file_browser_accept`](../002-folder-playback.md#file_browser_accept) | [L192](../../src/screens/file_browser_screen.c#L192) | [L57](../../src/screens/file_browser_screen.h#L57) |
| [`file_browser_ready`](../002-folder-playback.md#file_browser_ready) | [L222](../../src/screens/file_browser_screen.c#L222) | [L69](../../src/screens/file_browser_screen.h#L69) |
| [`file_browser_idle_allowed`](../playlist-menu.md#file_browser_idle_allowed) | [L242](../../src/screens/file_browser_screen.c#L242) | [L80](../../src/screens/file_browser_screen.h#L80) |
| [`can_toggle_selected`](../002-folder-playback.md#can_toggle_selected) | [L266](../../src/screens/file_browser_screen.c#L266) | — |
| [`file_browser_screen_update`](../002-folder-playback.md#file_browser_screen_update) | [L422](../../src/screens/file_browser_screen.c#L422) | [L105](../../src/screens/file_browser_screen.h#L105) |
| [`file_browser_edit_done`](../playlist-menu.md#file_browser_edit_done) | [L973](../../src/screens/file_browser_screen.c#L973) | [L125](../../src/screens/file_browser_screen.h#L125) |
| [`file_browser_queue_ended`](../playlist.md#file_browser_queue_ended) | [L990](../../src/screens/file_browser_screen.c#L990) | [L135](../../src/screens/file_browser_screen.h#L135) |
| [`file_browser_sync_queue`](../playlist-menu.md#file_browser_sync_queue) | [L1011](../../src/screens/file_browser_screen.c#L1011) | [L144](../../src/screens/file_browser_screen.h#L144) |
| [`file_browser_refresh_mix`](../playlist-menu.md#file_browser_refresh_mix) | [L1031](../../src/screens/file_browser_screen.c#L1031) | [L153](../../src/screens/file_browser_screen.h#L153) |
| [`update_collections`](../playlist.md#update_collections) | [L331](../../src/screens/file_browser_screen.c#L331) | — |
| [`file_browser_refresh`](../library-refresh.md#file_browser_refresh) | [L386](../../src/screens/file_browser_screen.c#L386) | [L163](../../src/screens/file_browser_screen.h#L163) |
| [`collection_layout`](../playlist.md#collection_layout) | [L295](../../src/screens/file_browser_screen.c#L295) | — |
| [`collection_line`](../playlist.md#collection_line) | [L315](../../src/screens/file_browser_screen.c#L315) | — |
| [`queued_album`](../playlist.md#queued_album) | [L572](../../src/screens/file_browser_screen.c#L572) | — |
| [`draw_collection`](../playlist.md#draw_collection) | [L602](../../src/screens/file_browser_screen.c#L602) | — |
| [`file_browser_screen_render`](../002-folder-playback.md#file_browser_screen_render) | [L708](../../src/screens/file_browser_screen.c#L708) | [L116](../../src/screens/file_browser_screen.h#L116) |

### `src/screens/playlist_menu.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`suggest_name`](../playlist-menu.md#suggest_name) | [L102](../../src/screens/playlist_menu.c#L102) | — |
| [`open_keyboard`](../playlist-menu.md#open_keyboard) | [L128](../../src/screens/playlist_menu.c#L128) | — |
| [`submit_edit`](../playlist-menu.md#submit_edit) | [L177](../../src/screens/playlist_menu.c#L177) | — |
| [`accept_name`](../playlist-menu.md#accept_name) | [L227](../../src/screens/playlist_menu.c#L227) | — |
| [`playlist_menu_overlay`](../playlist-menu.md#playlist_menu_overlay) | [L281](../../src/screens/playlist_menu.c#L281) | [L117](../../src/screens/playlist_menu.h#L117) |
| [`playlist_menu_song`](../playlist-menu.md#playlist_menu_song) | [L310](../../src/screens/playlist_menu.c#L310) | [L57](../../src/screens/playlist_menu.h#L57) |
| [`playlist_menu_active`](../playlist-menu.md#playlist_menu_active) | [L341](../../src/screens/playlist_menu.c#L341) | [L65](../../src/screens/playlist_menu.h#L65) |
| [`playlist_menu_typing`](../playlist-menu.md#playlist_menu_typing) | [L354](../../src/screens/playlist_menu.c#L354) | [L76](../../src/screens/playlist_menu.h#L76) |
| [`playlist_menu_update`](../playlist-menu.md#playlist_menu_update) | [L640](../../src/screens/playlist_menu.c#L640) | [L90](../../src/screens/playlist_menu.h#L90) |
| [`context_rows`](../playlist-menu.md#context_rows) | [L578](../../src/screens/playlist_menu.c#L578) | — |
| [`playlist_menu_exit`](../playlist-menu.md#playlist_menu_exit) | [L621](../../src/screens/playlist_menu.c#L621) | [L41](../../src/screens/playlist_menu.h#L41) |
| [`destination_index`](../playlist-menu.md#destination_index) | [L367](../../src/screens/playlist_menu.c#L367) | — |
| [`add_line`](../song-information.md#add_line) | [L400](../../src/screens/playlist_menu.c#L400) | — |
| [`prepare_info`](../song-information.md#prepare_info) | [L443](../../src/screens/playlist_menu.c#L443) | — |
| [`playlist_menu_finish`](../playlist-menu.md#playlist_menu_finish) | [L975](../../src/screens/playlist_menu.c#L975) | [L101](../../src/screens/playlist_menu.h#L101) |
| [`playlist_menu_render`](../playlist-menu.md#playlist_menu_render) | [L1036](../../src/screens/playlist_menu.c#L1036) | [L109](../../src/screens/playlist_menu.h#L109) |

### `src/screens/settings_screen.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`settings_screen_update`](settings.md#settings_screen_update) | [L211](../../src/screens/settings_screen.c#L211) | [L46](../../src/screens/settings_screen.h#L46) |
| [`settings_screen_reset_feedback`](settings.md#settings_screen_reset_feedback) | [L188](../../src/screens/settings_screen.c#L188) | [L65](../../src/screens/settings_screen.h#L65) |
| [`row_count`](../theme-design.md#row_count) | [L129](../../src/screens/settings_screen.c#L129) | — |
| [`theme_label`](../theme-design.md#theme_label) | [L147](../../src/screens/settings_screen.c#L147) | — |
| [`settings_screen_theme_done`](../theme-design.md#settings_screen_theme_done) | [L174](../../src/screens/settings_screen.c#L174) | [L75](../../src/screens/settings_screen.h#L75) |
| [`draw_button_prompt`](settings.md#draw_button_prompt) | [L357](../../src/screens/settings_screen.c#L357) | — |
| [`settings_screen_render`](settings.md#settings_screen_render) | [L400](../../src/screens/settings_screen.c#L400) | [L56](../../src/screens/settings_screen.h#L56) |

### `src/screens/tab_bar.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`tab_bar_render`](../003-now-playing.md#tab_bar_render) | [L40](../../src/screens/tab_bar.c#L40) | [L24](../../src/screens/tab_bar.h#L24) |

### `src/screens/song_badges.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`song_uses_cpu`](../003-now-playing.md#song_uses_cpu) | [L30](../../src/screens/song_badges.c#L30) | [L27](../../src/screens/song_badges.h#L27) |
| [`song_badges`](../003-now-playing.md#song_badges) | [L52](../../src/screens/song_badges.c#L52) | [L45](../../src/screens/song_badges.h#L45) |

### `src/screens/now_playing.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`now_playing_poll`](../003-device-status.md#now_playing_poll) | [L68](../../src/screens/now_playing.c#L68) | [L30](../../src/screens/now_playing.h#L30) |
| [`now_playing_update`](../003-now-playing.md#now_playing_update) | [L112](../../src/screens/now_playing.c#L112) | [L44](../../src/screens/now_playing.h#L44) |
| [`draw_cover`](../003-now-playing.md#draw_cover) | [L173](../../src/screens/now_playing.c#L173) | — |
| [`draw_progress`](../003-now-playing.md#draw_progress) | [L213](../../src/screens/now_playing.c#L213) | — |
| [`draw_device_status`](../003-device-status.md#draw_device_status) | [L263](../../src/screens/now_playing.c#L263) | — |
| [`now_playing_render`](../003-now-playing.md#now_playing_render) | [L340](../../src/screens/now_playing.c#L340) | [L57](../../src/screens/now_playing.h#L57) |

### `src/state/app_state.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`app_state_idle`](../003-now-playing.md#app_state_idle) | [L49](../../src/state/app_state.c#L49) | [L105](../../src/state/app_state.h#L105) |

### `src/state/language.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`language_init`](language.md#language_init) | [L253](../../src/state/language.c#L253) | [L59](../../src/state/language.h#L59) |
| [`language_apply`](language.md#language_apply) | [L231](../../src/state/language.c#L231) | [L70](../../src/state/language.h#L70) |
| [`read_dictionary`](language.md#read_dictionary) | [L123](../../src/state/language.c#L123) | — |
| [`installed_dictionary`](../integrity.md#installed_dictionary) | [L197](../../src/state/language.c#L197) | — |
| [`language_check`](../integrity.md#language_check) | [L217](../../src/state/language.c#L217) | [L27](../../src/state/language.h#L27) |
| [`copy_phrase`](language.md#copy_phrase) | [L65](../../src/state/language.c#L65) | — |
| [`language_save`](language.md#language_save) | [L283](../../src/state/language.c#L283) | [L81](../../src/state/language.h#L81) |

### `src/state/session.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`session_scan`](../003-now-playing.md#session_scan) | [L139](../../src/state/session.c#L139) | [L53](../../src/state/session.h#L53) |
| [`read_session_ini`](../003-now-playing.md#read_session_ini) | [L69](../../src/state/session.c#L69) | — |
| [`session_music_path`](../playlist-menu.md#session_music_path) | [L107](../../src/state/session.c#L107) | [L41](../../src/state/session.h#L41) |
| [`read_old_session`](../003-now-playing.md#read_old_session) | [L85](../../src/state/session.c#L85) | — |
| [`session_restore`](../003-now-playing.md#session_restore) | [L229](../../src/state/session.c#L229) | [L65](../../src/state/session.h#L65) |
| [`session_remember`](../003-now-playing.md#session_remember) | [L297](../../src/state/session.c#L297) | [L75](../../src/state/session.h#L75) |
| [`session_save`](../003-now-playing.md#session_save) | [L324](../../src/state/session.c#L324) | [L85](../../src/state/session.h#L85) |

### `src/state/settings.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`isSafeThemeName`](settings.md#issafethemename) | [L271](../../src/state/settings.c#L271) | — |
| [`read_delay`](settings.md#read_delay) | [L121](../../src/state/settings.c#L121) | — |
| [`read_startup`](settings.md#read_startup) | [L73](../../src/state/settings.c#L73) | — |
| [`initSettingsState`](settings.md#initsettingsstate) | [L389](../../src/state/settings.c#L389) | [L73](../../src/state/settings.h#L73) |
| [`getActiveThemeName`](settings.md#getactivethemename) | [L460](../../src/state/settings.c#L460) | [L85](../../src/state/settings.h#L85) |
| [`settings_save_display`](settings.md#settings_save_display) | [L153](../../src/state/settings.c#L153) | [L97](../../src/state/settings.h#L97) |
| [`settings_save_playback`](settings.md#settings_save_playback) | [L97](../../src/state/settings.c#L97) | [L107](../../src/state/settings.h#L107) |
| [`read_hold`](settings.md#read_hold) | [L188](../../src/state/settings.c#L188) | — |
| [`valid_preference`](../integrity.md#valid_preference) | [L486](../../src/state/settings.c#L486) | — |
| [`check_preferences`](../integrity.md#check_preferences) | [L542](../../src/state/settings.c#L542) | — |
| [`settings_check`](../integrity.md#settings_check) | [L628](../../src/state/settings.c#L628) | [L135](../../src/state/settings.h#L135) |
| [`settings_save_hold`](settings.md#settings_save_hold) | [L228](../../src/state/settings.c#L228) | [L123](../../src/state/settings.h#L123) |
| [`settings_list_themes`](../theme-design.md#settings_list_themes) | [L319](../../src/state/settings.c#L319) | [L50](../../src/state/settings.h#L50) |
| [`settings_save_theme`](../theme-design.md#settings_save_theme) | [L367](../../src/state/settings.c#L367) | [L59](../../src/state/settings.h#L59) |

### `tests/psplink/he_aac.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`observe`](../he-aac.md#observe) | [L54](../../tests/psplink/he_aac.c#L54) | — |
| [`main`](../he-aac.md#main) | [L130](../../tests/psplink/he_aac.c#L130) | — |

### `src/modules/system/wma_helper.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`module_start`](../wma-probe.md#module_start) | [L38](../../src/modules/system/wma_helper.c#L38) | — |
| [`psplayer_wma_boot_result`](../wma-probe.md#psplayer_wma_boot_result) | [L56](../../src/modules/system/wma_helper.c#L56) | [L20](../../src/modules/system/wma_helper.h#L20) |
| [`module_stop`](../wma-probe.md#module_stop) | [L71](../../src/modules/system/wma_helper.c#L71) | — |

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

### `src/modules/system/power_guard.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`module_start`](../hold-guard.md#module_start) | [L213](../../src/modules/system/power_guard.c#L213) | — |
| [`psplayer_guard_switch`](../hold-guard.md#psplayer_guard_switch) | [L268](../../src/modules/system/power_guard.c#L268) | [L67](../../src/modules/system/power_guard.h#L67) |
| [`psplayer_guard_sound`](../hold-guard.md#psplayer_guard_sound) | [L441](../../src/modules/system/power_guard.c#L441) | [L78](../../src/modules/system/power_guard.h#L78) |
| [`guard_query`](../hold-guard.md#guard_query) | [L144](../../src/modules/system/power_guard.c#L144) | — |
| [`module_stop`](../hold-guard.md#module_stop) | [L230](../../src/modules/system/power_guard.c#L230) | — |

### `src/modules/system/volume_reader.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`module_start`](../003-device-status.md#module_start) | [L35](../../src/modules/system/volume_reader.c#L35) | — |
| [`module_stop`](../003-device-status.md#module_stop) | [L53](../../src/modules/system/volume_reader.c#L53) | — |
| [`psplayer_system_volume`](../003-device-status.md#psplayer_system_volume) | [L70](../../src/modules/system/volume_reader.c#L70) | [L23](../../src/modules/system/volume_reader.h#L23) |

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

### `scripts/prepare-mixed.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`pcm_codec`](../format-battery.md#pcm_codec) | [L22](../../scripts/prepare-mixed.py#L22) | — |
| [`encode`](../format-battery.md#encode) | [L36](../../scripts/prepare-mixed.py#L36) | — |
| [`prediction_count`](../format-battery.md#prediction_count) | [L107](../../scripts/prepare-mixed.py#L107) | — |
| [`inspect`](../format-battery.md#inspect) | [L156](../../scripts/prepare-mixed.py#L156) | — |

### `scripts/inspect-library.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`read_library`](inspect-library.md#read_library) | [L52](../../scripts/inspect-library.py#L52) | — |
| [`read_collections`](inspect-library.md#read_collections) | [L21](../../scripts/inspect-library.py#L21) | — |
| [`rows`](inspect-library.md#rows) | [L74](../../scripts/inspect-library.py#L74) | — |
| [`text`](inspect-library.md#text) | [L94](../../scripts/inspect-library.py#L94) | — |
| [`groups`](inspect-library.md#groups) | [L109](../../scripts/inspect-library.py#L109) | — |
| [`main`](inspect-library.md#main) | [L137](../../scripts/inspect-library.py#L137) | — |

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
| [`run`](../001-development-tools/session-review.md#run) | [L137](../../scripts/psplink-session.py#L137) | — |
| [`main`](../001-development-tools/session-review.md#main) | [L168](../../scripts/psplink-session.py#L168) | — |

### `scripts/runtime_assets.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`digest`](asset-tools.md#digest) | [L24](../../scripts/runtime_assets.py#L24) | — |
| [`texture`](asset-tools.md#texture) | [L28](../../scripts/runtime_assets.py#L28) | — |
| [`backgrounds`](asset-tools.md#backgrounds) | [L65](../../scripts/runtime_assets.py#L65) | — |
| [`pack_background`](asset-tools.md#pack_background) | [L119](../../scripts/runtime_assets.py#L119) | — |
| [`colors`](asset-tools.md#colors) | [L156](../../scripts/runtime_assets.py#L156) | — |
| [`prepare`](asset-tools.md#prepare) | [L182](../../scripts/runtime_assets.py#L182) | — |
| [`install`](asset-tools.md#install) | [L286](../../scripts/runtime_assets.py#L286) | — |
| [`build`](asset-tools.md#build) | [L318](../../scripts/runtime_assets.py#L318) | — |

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
| [`mp3_play`](app-state-test.md#mp3_play) | [L51](../../tests/check-app-state.c#L51) | — |
| [`mp3_stop`](app-state-test.md#mp3_stop) | [L67](../../tests/check-app-state.c#L67) | — |
| [`mp3_state`](app-state-test.md#mp3_state) | [L83](../../tests/check-app-state.c#L83) | — |
| [`track_info_defaults`](app-state-test.md#track_info_defaults) | [L101](../../tests/check-app-state.c#L101) | — |
| [`file_worker_track`](app-state-test.md#file_worker_track) | [L121](../../tests/check-app-state.c#L121) | — |
| [`main`](app-state-test.md#main) | [L157](../../tests/check-app-state.c#L157) | — |

### `tests/check-controls.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`sceCtrlReadBufferPositive`](controls.md#scectrlreadbufferpositive) | [L82](../../tests/check-controls.c#L82) | — |
| [`sceKernelGetSystemTimeLow`](controls.md#scekernelgetsystemtimelow) | [L66](../../tests/check-controls.c#L66) | — |
| [`__wrap_sceCtrlReadBufferPositive`](controls.md#__wrap_scectrlreadbufferpositive) | [L46](../../tests/psplink/hold_probe.c#L46) | — |
| [`expect_input`](controls.md#expect_input) | [L102](../../tests/check-controls.c#L102) | — |
| [`cache_rename`](controls.md#cache_rename) | [L51](../../tests/check-controls.c#L51) | — |
| [`main`](controls.md#main) | [L127](../../tests/check-controls.c#L127) | — |

### `tests/check-build.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`make`](check-build.md#make) | [L14](../../tests/check-build.py#L14) | — |
| [`files`](check-build.md#files) | [L24](../../tests/check-build.py#L24) | — |

### `tests/ppsspp-navigation.mjs`

| Function review | Source | Header |
| --- | --- | --- |
| [`mono`](../aac-main.md#mono) | [L569](../../tests/ppsspp-navigation.mjs#L569) | — |
| [`crossing`](../aac-main.md#crossing) | [L566](../../tests/ppsspp-navigation.mjs#L566) | — |
| [`sample`](../aac-main.md#sample) | [L565](../../tests/ppsspp-navigation.mjs#L565) | — |
| [`request`](../003-playback-tests.md#request) | [L20](../../tests/ppsspp-navigation.mjs#L20) | — |
| [`displayStats`](../003-playback-tests.md#displaystats) | [L69](../../tests/ppsspp-navigation.mjs#L69) | — |
| [`capture`](../003-playback-tests.md#capture) | [L89](../../tests/ppsspp-navigation.mjs#L89) | — |
| [`press`](../003-playback-tests.md#press) | [L193](../../tests/ppsspp-navigation.mjs#L193) | — |
| [`log`](../003-playback-tests.md#log) | [L198](../../tests/ppsspp-navigation.mjs#L198) | — |
| [`outputs`](../003-playback-tests.md#outputs) | [L210](../../tests/ppsspp-navigation.mjs#L210) | — |
| [`checkTone`](../003-playback-tests.md#checktone) | [L225](../../tests/ppsspp-navigation.mjs#L225) | — |
| [`releases`](../003-playback-tests.md#releases) | [L243](../../tests/ppsspp-navigation.mjs#L243) | — |
| [`checkDecoder`](../003-playback-tests.md#checkdecoder) | [L858](../../tests/ppsspp-navigation.mjs#L858) | — |
| [`checkFileWorker`](../003-playback-tests.md#checkfileworker) | [L889](../../tests/ppsspp-navigation.mjs#L889) | — |
| [`checkWorker`](../003-playback-tests.md#checkworker) | [L922](../../tests/ppsspp-navigation.mjs#L922) | — |
| [`checkExit`](../003-playback-tests.md#checkexit) | [L970](../../tests/ppsspp-navigation.mjs#L970) | — |
| [`exitFromMenu`](../003-playback-tests.md#exitfrommenu) | [L959](../../tests/ppsspp-navigation.mjs#L959) | — |
| [`checkAlbum`](../003-playback-tests.md#checkalbum) | [L1014](../../tests/ppsspp-navigation.mjs#L1014) | — |
| [`checkEmbedded`](../006-artwork.md#checkembedded) | [L2391](../../tests/ppsspp-navigation.mjs#L2391) | — |
| [`checkJapanese`](../japanese.md#checkjapanese) | [L2441](../../tests/ppsspp-navigation.mjs#L2441) | — |
| [`checkTabs`](../003-playback-tests.md#checktabs) | [L1077](../../tests/ppsspp-navigation.mjs#L1077) | — |
| [`checkPlaylists`](../playlist.md#checkplaylists) | [L1896](../../tests/ppsspp-navigation.mjs#L1896) | — |
| [`checkDetails`](../song-information.md#checkdetails) | [L2259](../../tests/ppsspp-navigation.mjs#L2259) | — |
| [`checkLibrary`](../library-refresh.md#checklibrary) | [L2308](../../tests/ppsspp-navigation.mjs#L2308) | — |
| [`checkControls`](../controls.md#checkcontrols) | [L2348](../../tests/ppsspp-navigation.mjs#L2348) | — |
| [`checkRemap`](../controls.md#checkremap) | [L2526](../../tests/ppsspp-navigation.mjs#L2526) | — |
| [`checkShuffle`](../playlist-menu.md#checkshuffle) | [L2177](../../tests/ppsspp-navigation.mjs#L2177) | — |
| [`checkResume`](../003-playback-tests.md#checkresume) | [L1234](../../tests/ppsspp-navigation.mjs#L1234) | — |
| [`checkFormats`](../003-playback-tests.md#checkformats) | [L1320](../../tests/ppsspp-navigation.mjs#L1320) | — |
| [`checkFolders`](../003-playback-tests.md#checkfolders) | [L1400](../../tests/ppsspp-navigation.mjs#L1400) | — |
| [`checkFallbackFile`](../ffmpeg-08.md#checkfallbackfile) | [L1564](../../tests/ppsspp-navigation.mjs#L1564) | — |
| [`openPlayerFromBrowse`](../003-playback-tests.md#openplayerfrombrowse) | [L1622](../../tests/ppsspp-navigation.mjs#L1622) | — |
| [`waitForIdleReturn`](../003-playback-tests.md#waitforidlereturn) | [L1635](../../tests/ppsspp-navigation.mjs#L1635) | — |
| [`checkSettings`](../003-playback-tests.md#checksettings) | [L1656](../../tests/ppsspp-navigation.mjs#L1656) | — |
| [`checkCache`](../cache-rebuild.md#checkcache) | [L2598](../../tests/ppsspp-navigation.mjs#L2598) | — |
| [`checkInstallation`](../integrity.md#checkinstallation) | [L2685](../../tests/ppsspp-navigation.mjs#L2685) | — |
| [`checkRequired`](../integrity.md#checkrequired) | [L2756](../../tests/ppsspp-navigation.mjs#L2756) | — |
| [`checkDarkMode`](../theme-design.md#checkdarkmode) | [L2795](../../tests/ppsspp-navigation.mjs#L2795) | — |
| [`checkThemePicker`](../theme-design.md#checkthemepicker) | [L2876](../../tests/ppsspp-navigation.mjs#L2876) | — |
| [`checkStartup`](settings.md#checkstartup) | [L2137](../../tests/ppsspp-navigation.mjs#L2137) | — |
| [`checkLanguage`](../003-playback-tests.md#checklanguage) | [L1745](../../tests/ppsspp-navigation.mjs#L1745) | — |

### `tests/test_library_inspector.py`

| Function review | Source | Header |
| --- | --- | --- |
| [`sample`](test-library-inspector.md#sample) | [L17](../../tests/test_library_inspector.py#L17) | — |
| [`string`](test-library-inspector.md#string) | [L22](../../tests/test_library_inspector.py#L22) | — |
| [`inspect`](test-library-inspector.md#inspect) | [L44](../../tests/test_library_inspector.py#L44) | — |
| [`test_album_and_artist_indexes`](test-library-inspector.md#test_album_and_artist_indexes) | [L54](../../tests/test_library_inspector.py#L54) | — |
| [`test_empty_library`](test-library-inspector.md#test_empty_library) | [L65](../../tests/test_library_inspector.py#L65) | — |
| [`test_saved_collections`](test-library-inspector.md#test_saved_collections) | [L72](../../tests/test_library_inspector.py#L72) | — |
| [`test_invalid_data`](test-library-inspector.md#test_invalid_data) | [L86](../../tests/test_library_inspector.py#L86) | — |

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

### `src/modules/system/guard.c`

| Function review | Source | Header |
| --- | --- | --- |
| [`module_start`](../guard-adapter.md#module_start) | [L27](../../src/modules/system/guard.c#L27) | — |
| [`module_stop`](../guard-adapter.md#module_stop) | [L47](../../src/modules/system/guard.c#L47) | — |
