# PSPlayer development conventions

## Incremental development and review

Work on one small, testable part of a subsystem at a time.

1. Before coding, explain the behavior, how it fits into the subsystem,
   and how we will verify it.
2. Implement the change and run the relevant checks.
3. In the review, show each new or changed function in full, one at a
   time, with its name and a source link. Use the actual implementation.
   Explain how the functions call each other and point out any important
   C or PSP details.
4. Summarize what passed, what remains untested, and what to look for on
   the PSP. Leave room for questions about individual functions before
   moving to the next increment.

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

- Begin each module with a short description of its purpose, the resources
  it owns, and how it interacts with other modules.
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

### Example of explaining texture stride

The texture loader in `src/lib/theme.c` calculates the bytes to read from
the stored row length. A useful comment explains the padding and shows how
it affects the calculation.

```c
/*
 * Stride counts stored pixels per row, including padding. For example,
 * a 480-pixel image with a stride of 512 has 32 padding pixels per row.
 * At two bytes per pixel, the next row starts 1,024 bytes later.
 * Advancing by the visible width would start it 64 bytes too early.
 */
```
