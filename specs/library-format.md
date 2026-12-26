# PSPlayer library index v1

The desktop inspector implements this format. The PSP scanner and reader
are planned. Use the same format for the Memory Stick and PSPLink builds.

## Storage and recovery

Keep `cache/library.dat` relative to the directory containing the running
EBOOT or PRX. This works with custom installation names and maps to
`tmp/cache/library.dat` in the project's PSPLink workflow. Store persistent
preferences and playback history in `store/`. Rebuilding the index must
leave those files and the original music untouched.

The [PSPSDK savedata utility](https://pspdev.github.io/pspsdk/psputility__savedata_8h_source.html)
supports named game saves. For a rebuildable index, direct file access
lets us seek to individual records and copy the file to a PC for inspection.
There is precedent for keeping data beside the EBOOT in PSP homebrew.
For example, [2TUFF.wav](https://github.com/ZaidRaed4/2TUFF.wav) keeps
favorites and settings there.

On refresh, build `library.new` in the same directory, close it, then
validate it. Retain the previous valid index as `library.bak` until the
new file is installed and reopened successfully. On startup, prefer a valid
`library.dat`, then a valid backup. If neither works, rebuild from music.
Keep Files available if storage is full or read-only.

## Binary layout

Use little-endian unsigned integers and no implicit padding. Write fields
explicitly in C so compiler alignment and pointer sizes cannot affect the file.
All offsets and IDs are zero-based. IDs belong to one snapshot only.
Save the track path for resume across refreshes.

The 24-byte header consists of four ASCII bytes `PSPL`, a 16-bit version
of 1, 16 bits of reserved flags set to zero, then four 32-bit counts in
order for tracks (T), albums (A), artists (R), and string pool bytes (S).
The sections below follow immediately in table order. Each numeric field
is 32 bits. Text fields are byte offsets relative to the string pool.

| Section | Count | Bytes each | Fields in order |
| --- | ---: | ---: | --- |
| Tracks in All Songs order | T | 20 | filename, title, album ID, artist ID, duration in ms (0 if unknown) |
| Albums | A | 20 | display name, directory, folder cover filename, first album index position, track count |
| Artists | R | 12 | display name, first artist index position, track count |
| Album index | T | 4 | track ID in album playback order |
| Artist index | T | 4 | track ID in artist playback order |
| String pool | S | 1 | NUL-terminated UTF-8 strings, beginning with an empty string at offset 0 |

One album represents one directory. Store the directory with a trailing
slash and filenames without the directory prefix. Cover offset zero
means to try embedded artwork for each song. Keep textures in the
[separate artwork cache](architecture.md#album-artwork-cache). For tracks
without artist metadata, use a shared Unknown Artist row.

Each index groups tracks by the corresponding table's row order. Ranges
must be contiguous, cover the entire index, and list each track exactly
once with the correct album or artist. An album may contain several artists.

## PSP memory and validation

The exact file length is `24 + 28*T + 20*A + 12*R + S` bytes. Use checked
64-bit arithmetic and reject invalid versions, lengths, references, ranges,
and unterminated strings. Enforce device memory and seek limits before
allocating. Do full validation during refresh. Check the header on startup
and validate each page as it loads.

Read a window of rows and their referenced strings on the worker. For an
album or artist, read the group's ID range to find the tracks. For example,
32 track records and 32 index entries take 768 bytes before text and I/O
buffers. Reuse the same window while scrolling. Bound the scanner's memory
separately and measure peak usage during index generation on hardware.

## Inspect a copy on a computer

From the repository root, run the following with Python 3. The desktop
tool loads the full index to validate cross-references before printing JSON.
It leaves the binary untouched. Choose a separate output file for the JSON.

```sh
python3 scripts/inspect-library.py tmp/cache/library.dat > library.json
python3 -B -m unittest discover -s tests -v
```

For a Memory Stick installation, replace the input path with the path to
the copied `cache/library.dat`. A nonzero exit and a diagnostic on standard
error indicate that the file could not be read or failed validation.
