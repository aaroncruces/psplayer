# YAPMP development conventions

## Incremental development and review

Work on one small, testable part of a subsystem at a time.

1. Before coding, explain the behavior, how it fits into the subsystem,
   and how we will verify it.
2. Implement the change. For every feature, iteration and fix, first
   test each changed behavior in PPSSPP. Then verify it yourself on the
   physical PSP through PSPLink before the user's turn. Targeted tests
   are sufficient. Follow the [testing order](../AGENTS.md#test-each-change-in-order).
3. In the review, show each new or changed function in full, one at a
   time, with its name and a source link. Use the actual implementation.
   Explain how the functions call each other and point out any important
   C or PSP details.
4. Report PPSSPP and PSPLink results separately. After every implementation,
   iteration and fix, let the user try the build on their own PSP. Leave
   the session open and undisturbed until they finish. Ask how it looked,
   sounded or felt to use. Keep acceptance pending until they give their
   verdict. Record any requested changes and repeat the hands-on check
   after a fix. The user can explicitly defer a check.

## C naming

| Element | Convention | Example |
| --- | --- | --- |
| Source and header files | `snake_case` | `audio_player.c`, `audio_player.h` |
| Functions | `snake_case` with a module prefix for public functions | `audio_player_pause` |
| Variables, parameters, and fields | `snake_case` | `current_track_index` |
| Struct, union, and enum tags | `snake_case` | `struct audio_player` |
| Typedef names | `PascalCase` | `AudioPlayer`, `TextureRegion` |
| Macros and enum constants | `UPPER_SNAKE_CASE` | `AUDIO_BUFFER_SIZE`, `AUDIO_PAUSED` |

Keep names defined by the PSP SDK and other libraries exactly as provided,
such as `sceKernelCreateThread` and `SceUID`. Use these conventions for new
code and bring existing modules into line during their planned redesign.

## Educational documentation

Write for a reader learning C and PSP development. Give them enough context
to explain why a design works, what can go wrong, and how to change it
safely. Use a consistent Doxygen structure so readers can find details quickly.

- Begin each C file and header with a named Doxygen `@file`, a summary
  and a teaching paragraph. Imagine opening just this file six months
  later. Explain where execution starts, who calls it, what moves through
  it and who keeps each resource. In a header, show how a caller uses the
  interface. In a source file, show how the implementation works.
- Give **each declaration and definition** a teaching paragraph beyond
  the contract. A developer reading a hover should understand when to use
  it. Someone reading the body should understand why it works. Use concrete
  numbers and trace one example where a formula or C idiom is unfamiliar.
- Document public functions in the header with `@brief`, `@param`, and
  `@return` where applicable. Include units, ownership, lifetimes, and
  failure behavior. Describe thread requirements when they matter.
- Document every C definition directly above its signature, including
  `static` helpers and test wrappers. Give the purpose, name each parameter
  and explain non-void results. Use the implementation comment to explain
  how the function works and the header to explain how to call it.
- On a second pass through each changed function, check its data and control
  flow. Explain local and shared variables, constants, macros and flag bits.
  Give units, valid ranges, initial values and lifetimes where relevant.
  Identify what each pointer borrows and what invalidates it.
- Explain why a branch takes one path or another, how a loop progresses and
  stops, and what the caller learns from a return. Cover the effects of
  `break`, `continue`, cleanup jumps and early exits. Keep the explanation
  next to the code. One comment can cover a related group such as a switch
  whose cases all dispatch a single letter.
- Put the reason for each `if`, `else`, `switch`, `for`, `while` and
  `do` immediately above it or at the start of its block. For a loop, say
  what changes on every pass and why it stops. For an early exit, identify
  which state the caller receives and which cleanup still happens.
- Keep the [function index](functions/README.md) in sync with the source.
  Compare each affected file's definitions with its entries, including
  multiline signatures, script helpers, nested functions and test methods.
  Check that the links still reach the signatures and the full excerpts
  match after edits shift line numbers.
- In the implementation, explain non-obvious steps near the relevant code.
  Describe the PSP hardware constraint, the choice it motivated, and the
  consequence of getting it wrong. Explain unfamiliar SDK calls on first use.
- Use small examples for concepts such as texture stride, buffer ownership,
  and thread coordination. Keep comments about straightforward code short.
- Update explanations when behavior changes. Link to the relevant specification
  for design decisions that span multiple modules.

### Draw sizes and regions where they are used

For a new buffer, texture, screen region or handoff, include a small
diagram beside the declaration or call where the reader needs it.
Use a fixed-width text drawing in C. Wrap diagrams inside Doxygen
comments in `@verbatim` and `@endverbatim` so spaces survive formatting.
Keep the units and the first excluded edge clear. For example, drawing
32 columns from x = 480 ends at column 511. A stride of 512 counts
pixels between rows. At two bytes per color that is 1,024 bytes.

Use Mermaid in the linked Markdown walkthrough for a sequence or a
decision that crosses functions. Follow the [Circle key](functions/framebuffer.md#where-circle-lives)
for an example. Keep the explanation readable when only plain text is
available. When a size changes, check the diagrams, comments, worked
arithmetic and full source excerpts together.

### Check an explanation by hand

Start with one action the reader knows. For instance, hold Cross on an album
until its list opens. Why does the first song stay silent?

The expression in [controls_read](functions/controls.md#controls_read)
is `pad.Buttons & ~previous`. Saying “detect rising edges” leaves the
reader to look up a second term. Instead, follow just the bit for Cross.
Its value is 1 while the button is down and 0 after release.

| What the listener does | Down now | Down last time | New press | What happens |
| --- | ---: | ---: | ---: | --- |
| Press Cross on an album | 1 | 0 | 1 | The album opens. |
| Keep holding Cross | 1 | 1 | 0 | The album stays open. No row is chosen. |
| Release Cross | 0 | 1 | 0 | The next press can count again. |
| Press Cross on a song after the list loads | 1 | 0 | 1 | Playback is requested. The album stays open. |

`~` flips the previous bits. For Cross, that gives us a 1 only if the
button **was up** last time. The `&` keeps a 1 only if Cross **is down**
now as well. Saving the current reading makes it the old reading next
time. Without that last assignment, a held button could act like a new
press every turn.

Before finishing an edit, read the file introduction, one function and
its hardest block without the surrounding discussion. Predict an ordinary
result and an exception. Check those predictions by following the caller
and the code it runs. For example, follow the early return on a failed
controller read. It preserves the last good reading, so a failed read
cannot make a held button appear to have been released. Fix the prose
if it makes a different prediction. Keep this explanation beside the code
where a reader will need it.

### Check the documentation

Run `python3 -B tests/check-c-docs.py` from the repository root.
The [check](../tests/check-c-docs.py) scans the project's current C style,
including file-local functions and multiline declarations. It checks
named introductions, teaching paragraphs, nearby control flow comments,
indexed source lines and complete function excerpts. It cannot judge
accuracy, catch every C syntax variation or explain a variable for you.
Review the code with the surrounding chat closed. Follow both the normal
path and a failure through each changed function.

### Example of explaining a loop

In [sample_row](006-artwork.md#sample_row), a two-row cover needs 84
copies of each source row to fill 168 output rows. The loop keeps going
while the next destination row wants the source row we already have.
The post-increment in `crop->next++` uses the current index for the
write and advances it even when an interlace pass skips that row.
Without that advance a skipped row could trap the worker in the loop.

### Example of explaining texture stride

A texture loader calculates row addresses from the stored row length. A useful comment explains the padding and shows how
it affects the calculation.

```c
/*
 * Stride counts stored pixels per row, including padding. For example,
 * our 480-pixel display with a stride of 512 has 32 hidden pixels per row.
 * At two bytes per pixel, the next row starts 1,024 bytes later.
 * Advancing by the visible width would start it 64 bytes too early,
 * right at the first pixel of a Classic icon row.
 */
```
