# General Plan

This is the historical prototype plan. The Home screen and its source
assets have been retired. See [Classic](specs/theme-design.md) for the
current theme layout and the [roadmap](specs/roadmap.md) for priorities.

For a PSP homebrew multimedia app, it is better to think of the project as a
small game/app engine than like an Android app.

PSP homebrew examples are mixed: simple SDK-style C apps, game/engine projects,
Lua apps, and media players. PSPSDK provides low-level pieces such as threading,
file I/O, display, controller input, libGU graphics, audio helpers, and the
`build.mak` make support, but it does not impose an app framework. The app
architecture is ours to define.

The core shape should look like this:

```text
main()
  init PSP system
  init app services
  while running:
    read input
    update current screen
    update media playback
    render current screen
    wait/sync frame
  shutdown
```

## Screens, Not Android Activities

Scenes or screens make sense for this project, but they should be owned by the
app, not by an operating-system framework.

This should not be modeled like Android activities. Android gives you
OS-managed activities, fragments, lifecycle callbacks, intents, and a back
stack. On PSP, the program owns all of that. If we want a back stack, we build
one.

For `psplayer`, the main concepts can be:

```text
App
  owns global state:
    current mode
    screen stack
    input state
    media player state
    file browser state

Screens
  HomeScreen
  FileBrowserScreen
  AudioPlayerScreen
  ImageViewerScreen
  VideoPlayerScreen later
  SettingsScreen

Services
  AudioPlayer
  FileScanner
  Playlist
  ImageLoader
  VideoPlayer later

Platform layer
  PSP callbacks
  PSP input
  PSP filesystem
  PSP drawing/audio wrappers
```

## Navigation Model

Use a small screen stack, but do not overbuild it early.

Example:

```text
Home
  -> File Browser
      -> Audio Player
          -> Options popup
```

The stack is useful for behavior like "press CIRCLE to go back" or opening a
menu on top of the current screen. Media playback should probably live outside
the screens as a service, so music can continue playing while the user browses
files.

## First Milestones

Start boring and sturdy:

1. App loop
2. Input abstraction
3. Text UI / debug UI
4. File browser
5. Select one audio file
6. Play / pause / stop
7. Playlist and current-track state
8. Replace debug text with nicer drawing
9. Image viewing
10. Video playback last, because PSP video is the hardest part

## To-Do

This checklist records the original prototype plan. Use the
[project checklist](TODO.md) for current priorities and deferred features.

- [x] Create `src/lib/` for reusable app code.
- [x] Move PSP exit callback setup into `init_subsystems/psp_callbacks.*`.
- [x] Move the demo flow into `hello_world.*`.
- [x] Add `init_subsystems/` for pick-and-choose PSP initialization boilerplate.
- [x] Move screens out of `src/lib/` into `src/screens/`.
- [x] Add `src/state/` for shared app state owned by the app.
- [x] Add the first replaceable Home theme, since retired.
- [x] Add the first graphical home screen.
- [x] Replace the temporary blocking loop with a real app loop.
- [x] Add a placeholder graphical file browser screen.
- [x] Add file-based theme loading for the home background.
- [x] Add `src/store/` for future plain text long-term settings.
- [x] Add `store/settings.ini` as the first INI settings file.
- [x] Add startup store initialization for missing runtime settings files.
- [x] Load the active theme name from settings state.
- [x] Auto-prepare missing generated theme images before PPSSPP/PSPLink runs.
- [x] Let screen backgrounds fall back to a general theme background.
- [x] Add RGB565 theme background loading as a lower-memory texture option.
- [ ] Add an input abstraction that tracks pressed, held, and released buttons.
- [ ] Add UI/write-back support for changing the selected theme.
- [ ] Add a simple screen interface for update/render/enter/exit behavior.
- [ ] Add a small screen stack for Home, File Browser, Player, and popups.
- [ ] Build a debug text UI on top of `pspDebugScreenPrintf`.
- [ ] Add a file browser that can list folders and supported media files.
- [ ] Investigate intraFont/PGF for polished PSP-style text rendering.
- [ ] Add basic audio playback for one selected file.
- [ ] Investigate runtime JPEG/PNG decoding for embedded album art.
- [ ] Add play, pause, stop, next, previous, and seek controls.
- [ ] Add playlist/current-track state independent from the current screen.
- [ ] Replace the debug text UI with a nicer PSP-rendered interface.
- [ ] Add image loading and viewing.
- [ ] Investigate video options and PSP format constraints.
- [ ] Add video playback after audio and images feel stable.

## Suggested Initial File Layout

```text
src/main.c
src/screens/
  hello_world.*
  home_screen.*
  file_browser_screen.*
src/state/
  app_state.*
  theme.*
src/lib/
  theme.*
  graphics/
    framebuffer.*
  init_subsystems/
    psp_callbacks.*
    init_debug_screen.*
    init_sampling_analog.*
  psplayer_app.* later, when the real app shell exists
  psplayer_input.*
  psplayer_screen.*
  psplayer_file_browser.*
  psplayer_audio.*
  psplayer_ui.*
```

If the project grows, the structure can become:

```text
src/screens/
src/lib/platform/
src/lib/app/
src/lib/media/
src/lib/ui/
```

For now, keep app screens in `src/screens/` and reusable functions/utilities in
`src/lib/`. Let deeper folders appear as the project earns them.

## References

- PSPSDK: https://github.com/pspdev/pspsdk
- GitHub PSP homebrew topic: https://github.com/topics/psp-homebrew
- CPyMO PSP platform notes: https://github.com/Strrationalism/CPyMO
- UMusic PSP music player: https://github.com/SamueleAmato/UMusic
