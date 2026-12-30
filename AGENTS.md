# Working on YAPMP (Yet Another PSP Media Player)

## Document and review every increment

The user is learning C and PSP development. Follow the
[development and review agreement](specs/conventions.md) on every change.
Keep the scope to one small, testable behavior.

**Teach the reader before checking the format.** The user wants plain
language they can understand while learning C. Start with something a
listener can see, hear or do. Walk through a real example in the code.
Introduce a technical term by explaining what it means here. A reader
should never need another file just to translate the opening sentence.

Before signing off, hide the chat and reread the changed file and its
header separately. Can you predict the result of one normal case and one
failure from the comments alone? Trace both against the implementation,
including the caller. Correct any disagreement. If the explanation just
renames a line of C, replace it with the reason, a worked value or the
consequence of leaving that line out. Use the
[worked example](specs/conventions.md#check-an-explanation-by-hand).

Assume the next reader has only the open file, with no chat history and
little C experience. This applies to every .c and .h, including private
helpers and PSP test code. A short synopsis or a link alone is insufficient.
Start with a named Doxygen @file block explaining purpose, callers, data
flow and resource lifetime. In a header explain how to use the interface.
In the implementation explain how it works and why the choices matter.
Give each function a teaching paragraph as well as its API contract.

Before closing a change, read it from top to bottom. Check every for,
while, if, else, switch, early return, break, continue and cleanup jump
against an adjacent explanation. Say what advances a loop, what stops it,
why the branch exists and what the caller or next iteration observes.
Explain compact C expressions with a concrete example when useful. Include
variables, dimensions, constants, macros, flag masks and pointer lifetimes.
Keep these explanations in the source even when the review repeats them.
Check the requirements in specs/conventions.md after any context reset.
Run `python3 -B tests/check-c-docs.py` from the project root after edits.
This check only verifies structure and excerpts. Its pass count cannot
establish clarity or accuracy. In the review, show one explanation the
reader can try and mention any behavior you could not verify.

1. Before coding, explain the behavior, where it fits, and how to verify it.
2. Document the code as you write it. Give each module a purpose, use
   Doxygen for public APIs, and explain the C and PSP details near the code.
   Cover ownership, lifetime, units, failure behavior and thread boundaries.
   Review the inside of each function too. Explain variables, flags, constants,
   macros, branches, loops and exit paths where they appear. Group related
   statements when one explanation covers the decision and its consequences.
3. Before moving on, update the relevant specification and function review.
   Show each new or changed function in full, one at a time, with its name,
   a source link and a teaching note. Check that each excerpt matches the
   current source. Keep the [function index](specs/functions/README.md)
   current and link the review in the response. Check definitions in the
   actual files, including static helpers, multiline signatures, nested
   functions, scripts and tests. A documented header still needs an
   explanation at the definition.
4. Report what passed and what remains untested. Pause for the user's
   questions before starting another increment. If the user asks for
   documentation only, keep implementation and runtime behavior unchanged.

## Test each change in order

Repeat these steps for every feature, iteration and fix. Verify each
changed behavior before handing the player to the user.

1. **PPSSPP first.** Build and run targeted checks for each changed
   behavior. A full regression suite is optional.
2. **PSPLink second.** Exercise those same behaviors yourself on the
   user's physical PSP. Inspect the actual results, including any
   reported failure case. Launching the app alone proves only startup.
3. **User last.** After your checks, give the user the regular player
   with physical controls and the volume meter for their own verdict.

If a fix changes the build, start again at step 1. Report results for
each stage separately. If a platform cannot exercise a behavior, explain
the limitation and mark that check pending.

## Personal testing on the user's PSP

For personal PSP tests, use English with Cross (×) to confirm or play
and Circle (○) to go back unless the user requests a different setup.
Use private copies for alternative mappings and translation checks.

After every implementation, iteration and fix, give the user a turn with
the changed build on their own PSP. Automated tests, screenshots and USB
button presses establish technical results only. Keep the change pending
until the user has tried it and given their verdict.

Check the connection as described below. Launch the build with physical
controls and give a short suggestion for what to try. Leave the player and
bridge running and wait for the user to finish. Do not send buttons, take
screenshots, reset, reload or close the session during their turn. Give
them as much time as they need. Silence never counts as acceptance.

Between personal tests, the user authorizes opening and closing YAPMP,
moving through screens with USB input and taking screenshots. Verify
saves, restarts and navigation yourself before asking about the look or
feel. Check each reported issue on hardware yourself where possible.
For example, compare both normal and selected badges with the real file
extensions and confirm the playback status before timing a pause.
Keep automated playback checks separate from the listener’s turn.
The user listens for enjoyment. Ask whether the music sounds good or
anything bothered them. Do the technical listening checks yourself before
handing over a new decoder. Where possible, compare decoded music with
a desktop reference for timing, signal level, peaks and channel layout.
Use generated tones for specific frequency or stereo checks. Record which
measurements cover all samples and which use excerpts. Never require the
user to diagnose subtle changes in pitch, treble, clipping or stereo width.
When an exit needs to save a preference, use the player's normal
shutdown path and verify the resulting file before relaunching. Do not
ask the user to drive these checks. Keep the listening session separate.

After the user gives their verdict, check the USB device, bridge,
PSPLink prompt and loaded modules yourself. Normal exit can briefly disconnect
USB. Allow time for reconnection and repeat the checks if needed.
When a new test is ready, the user authorizes closing the previous
player yourself, including a PSPLink reset if needed. Do not ask them
to close the app between tests. Use START → Exit → Exit for a normal save. A reset skips the usual exit bookmark.
If they say they are still listening or testing, keep the debugger idle.

Record their feedback separately from automated checks. If the PSP is
unavailable, mark the hands-on check pending. Offer the next build for
another hands-on check after any fix. Only move on when the user accepts
the result or explicitly asks to defer the check.

## Protect initialization from POWER

Ignore an ordinary POWER flick during **every initialization**, including
application launch, decoder and audio output startup, module loads and
system dialog setup. Apply this to future features too. Discard the flick
so it cannot suspend the PSP as soon as initialization finishes. Keep
overlapping operations protected independently. Continue ignoring ordinary
POWER for **500 ms after each initialization finishes**, on success or
failure. Do not delay playback, drawing or other controls during this time. Keep a bounded escape for a stalled start.
Always honor low battery and genuine firmware sleep or wake notices.
Preserve the song's time and play or pause state in RAM through sleep.
Exercise immediate POWER at startup as well as normal sleep after startup.
Document any interval before YAPMP can control the switch.

## Keep every interface change editable

For every screen, menu, confirmation, warning and status, add the wording to
`src/languages/labels.def` and both `en.ini` and `es.ini`. Read it through
the dictionary. Check both translations for missing keys, accents and fit.
Keep artwork, icons, backgrounds and colors in the theme. Supply separate
normal and selected drawings for selectable icons. Reuse existing theme
assets when appropriate. When adding a theme, compare the actual buttons,
status symbols and both icon states side by side. Let C calculate which
part to show, such as the current width of a progress bar. Let the theme
supply the visible drawing and style, including shadows and overlays.
Verify the packaged languages and theme in both
the development and standalone builds. Keep these requirements in the
feature review, including any checks that remain pending.

## Choose a playback decoder

For each new format or variant, prefer verified PSP hardware decoding.
If it cannot reproduce the recording correctly, try a dedicated on-demand
software decoder, then the shared FFmpeg fallback. Check partial support
at the level of the file's profile and layout. When the existing readers
lack that variant, test it in ffmpeg.prx before investing in a new decoder
or a library extension. Keep known working variants on their existing
paths. Reserve the fallback for verified layouts. A damaged file or a
failed module load alone does not identify one. Track successful fallback
routes for later optimization. Mark the file Unsupported when no usable
route remains. Preserve existing working playback while
testing a better decoder. Keep codec-specific resources in that codec's
on-demand PRX. A larger stack, heap or buffer for one format must not
increase memory use or change playback for other formats. Release private
resources on failure and when leaving that decoder. Add new music samples
to Format Battery and its manifest. Update the [decoder compatibility
table](specs/decoder-compatibility.md) when adding samples or changing a
decoder route. Keep measured results separate from expected support.
Keep private audio out of Git.

### Check playback volume against the source

For every new codec, profile or decoder change, measure playback level
per channel in PPSSPP and on the PSP before the listener's turn. Compare
the same passage with the original encoder input when available. Account
for fades, mono conversion and intentional headroom. Record differences
in dB and check peaks for clipping. Two decoders can share a default
loudness adjustment and agree while both sound much too quiet.
Investigate unexpected gain changes in the affected decoder. Keep player
gain at 100% and leave the PSP system volume to the listener. If a source
or a measurement is unavailable, document the gap. See the
[xHE-AAC example](specs/xhe-aac.md#why-the-initial-tracks-sounded-quiet).

## Keep approved features in the standalone player

PSPLink is a development tool for the installable player. Keep approved
features in both the development player and the installed player. Never
remove or omit a feature from another release without the user's explicit
agreement. Include required modules in the normal build and test the
installed package. A working PSPLink demo alone does not establish that
a feature is ready for release.

## Development environment

Use `git mv` when renaming or moving tracked files. Check the staged
renames with `git diff --cached --name-status -M`. Keep existing content
edits separate so the owner can review them independently of the moves.

Build and test in PPSSPP first. The user normally connects PSPLink during
PSP development. Before each hardware session, check the host with
`lsusb -d 054c:01c9` (Sony PSP Type B) and check for a running USB bridge.
If the device is present, proceed with the requested test without asking
again about the connection. Verify the PSPLink prompt before sending commands.
The user authorizes PSPLink resets whenever needed for development. A
reset unloads other PSPLink modules too. Check for a fresh prompt and confirm
the previous module unloaded before starting the next test.
Ask the user to connect USB and start PSPLink only if needed. When launching a build from host0:/, remind the listener
to keep USB connected. Artwork, settings and modules may still need the
PC while music plays from the Memory Stick. Keep sessions
short and stop only this checkout's host processes when done. Tell the user
when it is safe to disconnect or power off. Ask before changing /etc/nixos.

For PSP listening tests, use the [volume build](specs/003-device-status.md)
with the read-only system volume reader and physical buttons. The USB input
build omits the meter. Keep PSPLink diagnostics and screenshots out of the
listening run from launch until Finished, including on Ready. Use a separate
run for [screen captures](specs/003-playback-tests.md#decoder-retest-on-psp-3000).

Keep VS Code extensions project-local using `scripts/project-code.sh`.
Defer setup and verification on the second laptop until the user returns to it.

Use [the architecture](specs/architecture.md) to guide implementation.
During [MVP alignment](specs/004-mvp-alignment.md), preserve observable
behavior, track verification there and keep new features in the backlog.

Prioritize a working MP3 player and refine it through small, testable changes.
Judge performance by responsive controls, uninterrupted playback, RAM and
VRAM use, and battery life. Keep the code concise and the explanations
clear. Storage space is ample. A smaller EBOOT alone is no reason to change
compiler flags or complicate the application. Compare the same workload on
the PSP before recommending a performance change.
Use the [roadmap](specs/roadmap.md) for priorities and the [C conventions](specs/conventions.md)
for readable code and function reviews. Keep planning brief.
