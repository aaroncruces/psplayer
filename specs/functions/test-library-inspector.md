# Binary library tests

[Function index](README.md)

The tests construct a small binary in memory and run [the
inspector](inspect-library.md) against a temporary file. The nested string helper
is also shown on its own.

## `tests/test_library_inspector.py`

### [`sample`](../../tests/test_library_inspector.py#L17)

Pack a two-song library independently of the reader. Reversing the track IDs in
the album index exposes a reader that accidentally uses storage order.

<details>
<summary>Read the full function</summary>

```python
def sample():
    pool = bytearray(b"\0")

    # Append UTF-8 and a zero byte to the shared pool. Recording the byte offset before
    # the append keeps later offsets correct even after accented letters.
    def string(value):
        offset = len(pool)
        pool.extend(value.encode("utf-8") + b"\0")
        return offset

    records = [
        (string("a.mp3"), string("Árbol"), 0, 1, 132000),
        (string("b.mp3"), string("Bosque"), 0, 0, 0),
        (string("Sur"), string("ms0:/MUSIC/Sur/"), string("cover.jpg"), 0, 2),
        (string("Ana"), 0, 1),
        (string("Zoe"), 1, 1),
        (1, 0),  # album order
        (1, 0),  # Ana, then Zoe
    ]
    header = struct.pack("<4sHH4I", b"PSPL", 1, 0, 2, 1, 2, len(pool))
    return header + b"".join(struct.pack("<I", i) for row in records for i in row) + pool
```

</details>

### [`string`](../../tests/test_library_inspector.py#L22)

Append UTF-8 and a zero byte to the shared pool. Recording the byte offset before
the append keeps later offsets correct even after accented letters.

<details>
<summary>Read the full function</summary>

```python
    def string(value):
        offset = len(pool)
        pool.extend(value.encode("utf-8") + b"\0")
        return offset
```

</details>

### [`inspect`](../../tests/test_library_inspector.py#L44)

Write the supplied bytes to a temporary file and run the command as a separate
process. The caller can check output and exit status even for deliberately
malformed data.

<details>
<summary>Read the full function</summary>

```python
    def inspect(self, data):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "library.dat"
            path.write_bytes(data)
            run = subprocess.run([sys.executable, TOOL, path], capture_output=True)
            self.assertEqual(path.read_bytes(), data)
            return run
```

</details>

### [`test_album_and_artist_indexes`](../../tests/test_library_inspector.py#L54)

Check the decoded names and explicit track order. The fixture gives the songs
separate artists so one mistaken grouping affects the expected result.

<details>
<summary>Read the full function</summary>

```python
    def test_album_and_artist_indexes(self):
        run = self.inspect(sample())
        self.assertEqual(run.returncode, 0, run.stderr)
        library = json.loads(run.stdout)
        self.assertEqual(library["tracks"][0]["title"], "Árbol")
        self.assertEqual(library["albums"][0]["cover"], "cover.jpg")
        self.assertEqual(library["albums"][0]["track_ids"], [1, 0])
        self.assertEqual(library["artists"][1]["track_ids"], [0])
```

</details>

### [`test_empty_library`](../../tests/test_library_inspector.py#L65)

Keep a single zero byte for the empty string even with no records. This
distinguishes a valid empty library from a truncated file.

<details>
<summary>Read the full function</summary>

```python
    def test_empty_library(self):
        run = self.inspect(struct.pack("<4sHH4I", b"PSPL", 1, 0, 0, 0, 0, 1) + b"\0")
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertEqual(json.loads(run.stdout)["tracks"], [])
```

</details>

### [`test_invalid_data`](../../tests/test_library_inspector.py#L86)

Change one field at a time in a fresh copy of a valid library. Each subtest
identifies which malformed value the inspector was expected to reject.

<details>
<summary>Read the full function</summary>

```python
    def test_invalid_data(self):
        original = sample()
        for offset, value in [(0, 0), (4, 2), (6, 1), (8, 255), (24, 2),
                              (32, 1), (76, 1), (112, 1), (116, 0),
                              (125, 255), (-1, 1)]:
            with self.subTest(offset=offset):
                data = bytearray(original)
                data[offset] = value
                run = self.inspect(data)
                self.assertEqual(run.returncode, 1)
                self.assertFalse(run.stdout)
                self.assertNotIn(b"Traceback", run.stderr)
        for short in [original[:4], original[:-1]]:
            self.assertEqual(self.inspect(short).returncode, 1)
```

</details>

### [`test_saved_collections`](../../tests/test_library_inspector.py#L72)

Build a version 2 list without using the writer. A short last entry or a path escaping MUSIC must make inspection fail.

<details>
<summary>Read the full function</summary>

```python
    def test_saved_collections(self):
        mix, album = b"ms0:/MUSIC/Walk.m3u8", b"ms0:/MUSIC/Eve"
        header = struct.pack("<4sHH4I", b"PSPL", 2, 0, 0, 1, 1, len(mix) + len(album) + 2)
        data = header + b"".join(struct.pack("<H", len(row)) + row for row in (mix, album))
        result = self.inspect(data)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout), {
            "version": 2, "root": "ms0:/MUSIC", "playlists": [mix.decode()], "albums": [album.decode()]})
        for broken in (data[:-1], data + b"x", data.replace(b"Walk.m3u8", b"../a.m3u8"),
                       data.replace(b"Walk.m3u8", b"Track.mp3"), data.replace(b"Eve", b"E\0e")):
            self.assertEqual(self.inspect(broken).returncode, 1)
```

</details>
