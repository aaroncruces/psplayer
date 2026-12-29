# Inspecting a binary library

[Function index](README.md)

Use this desktop utility to inspect [current album and playlist paths or
the older track tables](../library-format.md). The nested helpers share local variables with
read_library and also appear separately below.

## `scripts/inspect-library.py`

### [`read_library`](../../scripts/inspect-library.py#L52)

Version 2 dispatches to read_collections. For version 1 validate the header and total byte count before unpacking tables. A track refers
to its album and artist by number, so both indexes must agree with the track
records before the result is returned.

<details>
<summary>Read the full function</summary>

```python
def read_library(path):
    with path.open("rb") as source:
        raw = source.read(HEADER.size)
        if len(raw) != HEADER.size:
            raise ValueError("truncated header")
        magic, version, flags, tracks, albums, artists, text_size = HEADER.unpack(raw)
        if magic != b"PSPL":
            raise ValueError("invalid PSPL signature")
        # Version two keeps only folder albums and mixes. Its four words
        # mean root number, mixes, albums and RAM bytes for the paths.
        if version == 2 and not flags:
            return read_collections(source, tracks, albums, artists, text_size)
        if version != 1 or flags:
            raise ValueError(f"unsupported version {version} or flags {flags:#x}")
        expected = (HEADER.size + tracks * (TRACK.size + 2 * ID.size)
                    + albums * ALBUM.size + artists * ARTIST.size + text_size)
        if expected != path.stat().st_size:
            raise ValueError(f"file size disagrees with header (expected {expected} bytes)")

        # Read a table from the current position in the enclosing file. Consuming
        # exactly count records leaves the next read at the start of the following
        # table.
        def rows(layout, count):
            return layout.iter_unpack(source.read(layout.size * count))

        songs = list(rows(TRACK, tracks))
        album_rows = list(rows(ALBUM, albums))
        artist_rows = list(rows(ARTIST, artists))
        by_album = [i for i, in rows(ID, tracks)]
        by_artist = [i for i, in rows(ID, tracks)]
        pool = source.read(text_size)

    if not pool.startswith(b"\0") or not pool.endswith(b"\0"):
        raise ValueError("string pool must start and end with NUL")
    strings = {}
    offset = 0
    for value in pool[:-1].split(b"\0"):
        strings[offset] = value.decode("utf-8")
        offset += len(value) + 1

    # Resolve only offsets at the start of a decoded string. A position in the middle of
    # a UTF-8 character would otherwise point to invalid text.
    def text(offset):
        if offset not in strings:
            raise ValueError(f"bad string offset {offset}")
        return strings[offset]

    result = {"version": version, "tracks": [], "albums": [], "artists": []}
    for i, (filename, title, album, artist, duration) in enumerate(songs):
        if album >= albums or artist >= artists:
            raise ValueError(f"track {i} references an unknown album or artist")
        result["tracks"].append(dict(id=i, filename=text(filename), title=text(title),
                                     album_id=album, artist_id=artist, duration_ms=duration))

    # Walk consecutive ranges in one index and cross-check each track against its owner.
    # A separate set for each pass catches duplicates even when the total length looks
    # correct.
    def groups(kind, records, ids):
        first = 0
        seen = set()
        for i, (name, *extra, start, count) in enumerate(records):
            if first != start or start + count > tracks:
                raise ValueError(f"invalid {kind} {i} range")
            members = ids[start:start + count]
            for track in members:
                if (track >= tracks or track in seen
                        or result["tracks"][track][kind + "_id"] != i):
                    raise ValueError(f"invalid {kind} {i} membership for track {track}")
                seen.add(track)
            group = dict(id=i, name=text(name), track_ids=members)
            if kind == "album":
                directory, cover = extra
                group.update(directory=text(directory), cover=text(cover) or None)
            result[kind + "s"].append(group)
            first += count
        if first != tracks:
            raise ValueError(f"incomplete {kind} index")

    groups("album", album_rows, by_album)
    groups("artist", artist_rows, by_artist)
    return result
```

</details>

### [`rows`](../../scripts/inspect-library.py#L74)

Read a table from the current position in the enclosing file. Consuming exactly
count records leaves the next read at the start of the following table.

<details>
<summary>Read the full function</summary>

```python
        def rows(layout, count):
            return layout.iter_unpack(source.read(layout.size * count))
```

</details>

### [`text`](../../scripts/inspect-library.py#L94)

Resolve only offsets at the start of a decoded string. A position in the middle of
a UTF-8 character would otherwise point to invalid text.

<details>
<summary>Read the full function</summary>

```python
    def text(offset):
        if offset not in strings:
            raise ValueError(f"bad string offset {offset}")
        return strings[offset]
```

</details>

### [`groups`](../../scripts/inspect-library.py#L109)

Walk consecutive ranges in one index and cross-check each track against its owner.
A separate set for each pass catches duplicates even when the total length looks
correct.

<details>
<summary>Read the full function</summary>

```python
    def groups(kind, records, ids):
        first = 0
        seen = set()
        for i, (name, *extra, start, count) in enumerate(records):
            if first != start or start + count > tracks:
                raise ValueError(f"invalid {kind} {i} range")
            members = ids[start:start + count]
            for track in members:
                if (track >= tracks or track in seen
                        or result["tracks"][track][kind + "_id"] != i):
                    raise ValueError(f"invalid {kind} {i} membership for track {track}")
                seen.add(track)
            group = dict(id=i, name=text(name), track_ids=members)
            if kind == "album":
                directory, cover = extra
                group.update(directory=text(directory), cover=text(cover) or None)
            result[kind + "s"].append(group)
            first += count
        if first != tracks:
            raise ValueError(f"incomplete {kind} index")
```

</details>

### [`main`](../../scripts/inspect-library.py#L137)

Keep JSON on standard output so another tool can read it. A malformed library or
file error ends the command with status 1 and a diagnostic.

<details>
<summary>Read the full function</summary>

```python
def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path, help="path to cache/library.dat")
    args = parser.parse_args()
    try:
        library = read_library(args.library)
    except (OSError, ValueError, struct.error) as error:
        parser.exit(1, f"{args.library}: {error}\n")
    json.dump(library, sys.stdout, indent=2, ensure_ascii=False)
    print()
```

</details>

### [`read_collections`](../../scripts/inspect-library.py#L21)

Read the paths in displayed order. The first count tells us how many are editable mixes. Reject a name outside the music root even if its length looks plausible.

<details>
<summary>Read the full function</summary>

```python
def read_collections(source, root_id, mixes, albums, remaining):
    roots = ("ms0:/MUSIC", "ms0:/PSP/MUSIC", "MUSIC")
    if root_id >= len(roots) or mixes + albums > 1024 or remaining > 96 * 1024:
        raise ValueError("invalid library limits")
    root = roots[root_id]
    result = {"version": 2, "root": root, "playlists": [], "albums": []}
    for row in range(mixes + albums):
        length, = struct.unpack("<H", source.read(2))
        if not 0 < length < 1024 or length >= remaining:
            raise ValueError(f"invalid length at row {row}")
        raw = source.read(length)
        path = raw.decode("utf-8")
        if len(raw) != length or any(c in path for c in "\0\r\n\\"):
            raise ValueError(f"incomplete or invalid name at row {row}")
        # The root itself is an album if it contains loose songs.
        suffix = path[len(root):]
        if path != root and (not path.startswith(root + "/") or ":" in suffix or
                             any(not part or part.startswith(".") for part in suffix[1:].split("/"))):
            raise ValueError(f"invalid library path at row {row}")
        if row < mixes and not path.lower().endswith((".m3u", ".m3u8")):
            raise ValueError(f"invalid playlist at row {row}")
        result["playlists" if row < mixes else "albums"].append(path)
        remaining -= length + 1
    if remaining or source.read(1):
        raise ValueError("unexpected library size")
    return result
```

</details>
