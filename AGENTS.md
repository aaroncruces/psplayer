# Working on PSPlayer

## Document and review every increment

The user is learning C and PSP development. Follow the
[development and review agreement](specs/conventions.md) on every change.
Keep the scope to one small, testable behavior.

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

## Development environment

Build and test in PPSSPP first. The user normally connects PSPLink during
PSP development. Before each hardware session, check the host with
`lsusb -d 054c:01c9` (Sony PSP Type B) and check for a running USB bridge.
If the device is present, proceed with the requested test without asking
again about the connection. Verify the PSPLink prompt before sending commands.
The user authorizes PSPLink resets whenever needed for development. A
reset unloads other PSPLink modules too. Check for a fresh prompt and confirm
the previous module unloaded before starting the next test.
Ask the user to connect USB and start PSPLink only if needed. Keep sessions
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
Use the [roadmap](specs/roadmap.md) for priorities and the [C conventions](specs/conventions.md)
for readable code and function reviews. Keep planning brief.
