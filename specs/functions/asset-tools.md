# Preparing desktop images for the PSP

[Function index](README.md)

Read [build](#build) first to follow a normal build. It packs the
[artwork folders](../../src/themes/)
separately. Each call to [prepare](#prepare) receives a different folder.
The same map puts Cross at (0, 0) in every design. Each design supplies
its own pixels and text colors. The builder also copies missing settings.
The standalone Bash converter lets you try a single texture in `tmp/`.
Its one named function prints help.

## `scripts/runtime_assets.py`

### [`digest`](../../scripts/runtime_assets.py#L24)

Read a file and return its SHA-256 digest as text. Content comparisons let the
installer recognize a local edit even when the filename stays the same.

<details>
<summary>Read the full function</summary>

```python
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()
```

</details>

### [`texture`](../../scripts/runtime_assets.py#L28)

One 32 × 20 key uses 640 pixels. Require exactly that shape before
asking ImageMagick for the four channels of each pixel. A picture with
the right byte count but the wrong width would wrap into the next row.

Keep the top four bits of each channel. Opaque red starts as `ff 00 00 ff`.
The PSP stores the lower byte first, so the converter writes `0f f0`.
Reading the two together gives `0xf00f`, with opacity 15 and red 15.
One button takes 1,280 bytes and still covers 32 × 20 pixels.
A 16 × 20 note takes 640 bytes and a 20 × 10 badge takes 400.
The map supplies the required shape for each image.

Try a pixel whose opacity is 127, then one with 128. With
[sharp edges](../theme-design.md#choose-icon-edges) only the second
pixel will show on the PSP. With smooth edges the opacity values become
7 and 8 out of 15. Classic uses crisp edges. At opacity 96 it first
subtracts 16 to get 80, leaving 5 out of 15 after packing. The three
versions preserve the RGB bits.

<details>
<summary>Read the full function</summary>

```python
def texture(source, edges, width, height):
    """Pack a single image at its declared width and height in RGBA4444.

    Ask ImageMagick for the dimensions before accepting the raw pixels.
    A 16 × 40 picture has the same byte count but would wrap into the
    wrong rows on the PSP. A second frame is also an error.
    Only opacity changes between edge styles. Only the silhouette of a
    key needs smoothing, so leave its colors and inner shading intact.
    """
    size = subprocess.check_output(["magick", "identify", "-format", "%wx%h", source])
    expected = f"{width}x{height}"
    if size.decode() != expected:
        raise ValueError(f"{source} must be one {expected} icon, got {size.decode()}")
    pixels = subprocess.check_output(["magick", source, "-colorspace", "sRGB",
                                      "-alpha", "on", "-depth", "8", "rgba:-"])
    if len(pixels) != width * height * 4:
        raise ValueError(f"Incomplete RGBA conversion of {source}")
    # Keep the high four bits of each channel. The PSP reads the low
    # byte first. In smooth mode, RGBA 12 34 56 78 in hex becomes 31 75.
    # That gives 0x7531. Sharp drops opacity 7 to zero, giving 0x0531.
    packed = bytearray()
    for i in range(0, len(pixels), 4):
        red, green, blue, alpha = pixels[i:i + 4]
        # A pixel at least half covered belongs to the silhouette.
        # Make that decision once here so the PSP needs no extra work.
        if edges == "sharp":
            alpha = 255 if alpha >= 128 else 0
        elif edges == "crisp":
            # Increase contrast around half coverage. At 96 we keep 80
            # instead of dropping to zero. At 160 we get 176. Clamp the
            # ends to stop faint fringes and keep solid pixels opaque.
            alpha = max(0, min(255, alpha + (alpha - 128) // 2))
        packed.append((red >> 4) | (green & 0xf0))
        packed.append((blue >> 4) | (alpha & 0xf0))
    return packed
```

</details>

### [`backgrounds`](../../scripts/runtime_assets.py#L65)

The desktop groups twenty-two [source PNGs](../../src/themes/classic/backgrounds/)
into four files. For example, both the highlight and the player body
start at row zero of A, each in its own tab file. Adding a second
Browse picture at (0, 0) would overwrite the highlight, so the packer
rejects that change. Beside Play on player B, column 108 is safe because
Play ends at 107. Moving the fill left to 107 overlaps one pixel. It also checks each page's row limit and makes
sure every declared row has artwork before passing the strips to
[pack_background](#pack_background).

<details>
<summary>Read the full function</summary>

```python
def backgrounds(theme):
    """Group PNGs by tab and destination, checking that each fits its page.

    A Browse row can share a VRAM address with a player row. Within
    the same tab and page two pictures can share rows but never pixels.
    The shorter file for Browse ends at row 152, even though the GPU
    uses a full 256-row texture when drawing it.
    """
    layout = LAYOUT / "backgrounds.def"
    pages = {}
    names = set()
    for line in layout.read_text().splitlines():
        if line.startswith("TAB("):
            tab, prefix, a, b = (part.strip() for part in line[4:-1].split(","))
            prefix = prefix.strip('"')
            if not prefix.isidentifier() or not 0 < int(a) <= 256 or not 0 <= int(b) <= 64:
                raise ValueError(f"Invalid background layout in {line}")
            for page, rows in enumerate((int(a), int(b))):
                if rows:
                    filename = prefix + ("_a.rgb565", "_b.rgb565")[page]
                    if (tab, page) in pages:
                        raise ValueError(f"Repeated background tab in {line}")
                    pages[tab, page] = (filename, rows, {}, set())
        elif line.startswith("BACKGROUND("):
            name, tab, page, left, top, width, height = (part.strip() for part in line[11:-1].split(","))
            left, top, width, height = map(int, (left, top, width, height))
            slot = tab, int(page)
            if slot not in pages:
                raise ValueError(f"Unknown background page in {line}")
            _, limit, strips, used = pages[slot]
            source = theme / "backgrounds" / (name.lower() + ".png")
            rows = range(top, top + height)
            # Shared rows save space beside narrow controls. Compare the
            # open intervals on both axes. Two edges may meet at x=108.
            if (not rows or top < 0 or top + height > limit or left < 0 or
                    width <= 0 or left + width > 512 or source in names or
                    any(left < x + w and x < left + width and top < y + h and y < top + height
                        for x, y, w, h in strips.values())):
                raise ValueError(f"Invalid or overlapping strip in {line}")
            names.add(source)
            used.update(rows)
            strips[source] = left, top, width, height
    if not pages:
        raise ValueError(f"No backgrounds in {layout}")

    assets = {}
    for filename, rows, strips, used in pages.values():
        path = Path(theme.name) / filename
        if path in assets or len(used) != rows:
            raise ValueError(f"Repeated filename or unused rows in {filename}")
        assets[path] = pack_background(filename, rows, strips)
    return assets
```

</details>

### [`pack_background`](../../scripts/runtime_assets.py#L119)

Follow the player's 60 × 5 volume track. Row 251 starts at byte
257,024 of `now_playing_a.rgb565`. Only the first 120 bytes of the row
hold artwork. Leave 904 zero bytes before the next row. This lets the GE
copy all 256 rows with one command. A wrong-sized or transparent source
stops the build. Unchanged pages reuse their cached files.

<details>
<summary>Read the full function</summary>

```python
def pack_background(filename, rows, strips):
    """Pack just the used rows for one file, keeping the GPU row stride.

    A full strip ends at column 479. Even a 60-pixel volume track gets
    1,024 bytes per row, so one transfer can copy the entire file.
    Changing a Browse PNG leaves both player files in the cache.
    """
    key = hashlib.sha256(Path(__file__).read_bytes())
    for source, rect in strips.items():
        key.update(struct.pack("<4H", *rect))
        key.update(digest(source).encode())
    atlas = CACHE / (key.hexdigest() + "." + filename)
    if atlas.exists():
        return atlas

    page = bytearray(512 * rows * 2)
    for source, (left, top, width, height) in strips.items():
        size = subprocess.check_output(["magick", "identify", "-format", "%wx%h", source])
        if size != f"{width}x{height}".encode():
            raise ValueError(f"{source} must be one {width}x{height} PNG")
        pixels = subprocess.check_output(["magick", source, "-colorspace", "sRGB",
                                          "-alpha", "on", "-depth", "8", "rgba:-"])
        if len(pixels) != width * height * 4 or pixels[3::4] != b"\xff" * (width * height):
            raise ValueError(f"{source} must be a complete, opaque image")
        for i, (r, g, b, _) in enumerate(struct.iter_unpack("4B", pixels)):
            y, x = divmod(i, width)
            # Red occupies the lowest five bits, green the middle six.
            # The PSP reads the low byte of each 16-bit word first.
            word = (r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11)
            struct.pack_into("<H", page, ((top + y) * 512 + left + x) * 2, word)
    with tempfile.TemporaryDirectory(dir=CACHE) as temp:
        packed = Path(temp) / filename
        packed.write_bytes(page)
        packed.replace(atlas)
    return atlas
```

</details>

### [`colors`](../../scripts/runtime_assets.py#L156)

Change `browse_ink` to `AA33FF` in the desktop INI. The first
four bytes of the [table](../../src/themes/classic/colors.def) become
`AA 33 FF FF`. The fourth byte makes the label opaque. The renderer
reads the table once, so moving the selection only picks a different
entry. An omitted key keeps its Classic value. Malformed RGB stops
the build before it can install an unreadable theme. None of these
bytes participate in drawing either folder icon. When the map asks for
eight digits, the last pair sets opacity. For example, Classic's
`menu_dim = 00000080` gives black at 128 out of 255. Leaving out that
last pair causes an error. The PSP checks the same length on rebuild.

<details>
<summary>Read the full function</summary>

```python
def colors(config):
    """Pack the text, overlay and fallback colors in the order C reads them.

    An RGB value like 1673D8 becomes bytes 16 73 D8 FF. The PSP reads
    them as 0xffd87316. A missing setting keeps that role's default.
    The overlay 00000080 ends with byte 80 for half opacity. This small
    table lives in main RAM and never changes an icon.
    """
    table = bytearray()
    for line in (LAYOUT / "colors.def").read_text().splitlines():
        if not line.startswith("COLOR("):
            continue
        name, default, digits = (field.strip() for field in line[6:-1].split(","))
        rgb = config.get("colors", name, fallback=None)
        if rgb is None:
            table.extend(int(default, 16).to_bytes(4, "little"))
        elif len(rgb) == int(digits) and all(c in "0123456789abcdefABCDEF" for c in rgb):
            table.extend(bytes.fromhex(rgb + ("ff" if digits == "6" else "")))
        else:
            raise ValueError(f"{name} must have {digits} hexadecimal digits")
    packed = CACHE / (hashlib.sha256(table).hexdigest() + ".rgba8888")
    if not packed.exists() or packed.read_bytes() != table:
        packed.write_bytes(table)
    return packed
```

</details>

### [`prepare`](../../scripts/runtime_assets.py#L182)

Install the original PNGs and INI alongside the packed files so a listener
can edit them on the card. The PSP converter uses PNG. A designer working
with a BMP icon gets a PNG copy without changing the original artwork.

Follow the [Classic map](../../src/themes/classic/icons.def) from top to
bottom. Cross starts at byte zero of `buttons.rgba4444`. Play starts
at byte zero of `symbols.rgba4444`. Each sheet takes 16,384 bytes.
Changing only Play changes the symbols cache entry. The keys and the
[three background files](#backgrounds) retain their original bytes.
Follow the selection on a folder. The two cells in the symbol file
start at bytes 12,800 and 14,080. If `folder_selected.png` is missing,
the second slot uses the base artwork. Changing only the selected
picture replaces only that slot. An invalid picture still stops the
build. The palette never alters the icon's RGB channels.

A missing setting preserves smooth edges. A misspelling such as
`edges = sharpp` stops the build before it replaces any working icons.
The converter rejects rectangles that overlap or leave a sheet. Moving
the selected note to column 15 would overwrite the last column of the
normal note. Column 17 would push its final pixel past the sheet.
At column 16 its first byte is (220 × 32 + 16) × 2 = 14,112.
The next 32 bytes are its first line. Advance 64 bytes to find the
second line, skipping the other note's pixels.

For the third sheet, try the highlighted VORBIS badge. It begins at
(26, 60), so its file offset is (60 × 64 + 26) × 2 = 7,732 bytes.
Its final row is 69. The sheet now needs 128 rows to fit the whole image.
A row advances 128 bytes in the file and in video memory. This is the
only icon sheet that keeps its packed stride during upload. The builder
requires each design's `theme.ini` even if all the PNGs are present. Leaving
out an optional color still uses that color's built-in value.

<details>
<summary>Read the full function</summary>

```python
def prepare(theme):
    """Collect one theme's pictures and foreground colors for every tab.

    Read the same rectangles C uses for drawing. The desktop stores rows
    tightly. Only the first two sheets use the hidden columns. The third
    keeps its original 64-pixel rows in a separate VRAM allocation.
    Changing one source image, the map or this converter invalidates the
    cached file. The build lock keeps two callers from publishing at once.
    """
    layout = LAYOUT / "icons.def"
    # This choice belongs to the theme author. Older designs without
    # an edge setting keep the opacity supplied by their PNGs.
    settings = theme / "theme.ini"
    config = configparser.ConfigParser(interpolation=None)
    # Every design needs its own definition. The image sizes still come
    # from Classic so a second design cannot accidentally shift a row.
    config.read_string(settings.read_text(), source=str(settings))
    edges = config.get("icons", "edges", fallback="smooth")
    if edges not in ("sharp", "crisp", "smooth"):
        raise ValueError(f"{settings}: [icons] edges must be sharp, crisp or smooth")
    key = hashlib.sha256(layout.read_bytes() + Path(__file__).read_bytes())
    # Switching edge style changes the packed bytes even when every
    # source image stays the same. Give each style its own cached sheet.
    key.update(edges.encode())
    # Page numbers in icons.def refer to independent files in VRAM.
    # A new Play icon should leave the physical button file untouched.
    names = ("buttons.rgba4444", "symbols.rgba4444", "formats.rgba4444")
    shapes = ((32, 256), (32, 256), (64, 128))
    keys = [key.copy() for name in names]
    # Each list holds rectangles for one sheet. Reject collisions
    # before looking in the cache, even for entirely transparent images.
    inputs = [[] for name in names]
    seen = set()
    for line in layout.read_text().splitlines():
        if not line.startswith("ICON("):
            continue
        name, page, u, v, width, height, _ = (field.strip() for field in line[5:-1].split(","))
        page, u, v, width, height = map(int, (page, u, v, width, height))
        if (name in seen or page not in range(len(names)) or u < 0 or v < 0 or
                width <= 0 or height <= 0 or u + width > shapes[page][0] or
                v + height > shapes[page][1]):
            raise ValueError(f"Invalid or repeated icon in {line}")
        seen.add(name)
        # Touching edges are fine. Two pictures overlap only when both
        # their horizontal and vertical intervals share at least one pixel.
        for x, y, w, h, source in inputs[page]:
            if u < x + w and x < u + width and v < y + h and y < v + height:
                raise ValueError(f"{name} overlaps {source} in {layout}")
        base = theme / "icons" / name.lower()
        choices = [base.with_suffix(ext) for ext in (".png", ".bmp")]
        found = [path for path in choices if path.is_file()]
        # A selected picture can change shape as well as color. If the
        # author supplies only folder.png, reuse its exact pixels in both
        # slots. An existing but invalid variant must still fail validation.
        if not found and name.endswith("_SELECTED"):
            original = base.with_name(name.removesuffix("_SELECTED").lower())
            found = [original.with_suffix(ext) for ext in (".png", ".bmp")
                     if original.with_suffix(ext).is_file()]
        if len(found) != 1:
            raise ValueError(f"Supply exactly one {base}.png or .bmp")
        inputs[page].append((u, v, width, height, found[0]))
        keys[page].update(digest(found[0]).encode())
    assets = backgrounds(theme)
    assets[Path(theme.name) / "colors.rgba8888"] = colors(config)
    for page, filename in enumerate(names):
        # Each file stores its own packed row width. Only the two margin
        # pages gain a 512-pixel stride when uploaded to the PSP.
        stride, rows = shapes[page]
        cells = inputs[page]
        if not cells:
            raise ValueError(f"No icons for {filename} in {layout}")
        atlas = CACHE / (keys[page].hexdigest() + "." + filename)
        if not atlas.exists():
            pixels = bytearray(rows * stride * 2)
            for u, v, width, height, source in cells:
                image = texture(source, edges, width, height)
                # The two 16-pixel notes share a 32-pixel row. Copy one
                # line at a time so the next line skips the other note.
                line_bytes = width * 2
                for row in range(height):
                    start = ((v + row) * stride + u) * 2
                    offset = row * line_bytes
                    pixels[start:start + line_bytes] = image[offset:offset + line_bytes]
            with tempfile.TemporaryDirectory(dir=CACHE) as temp:
                packed = Path(temp) / filename
                packed.write_bytes(pixels)
                packed.replace(atlas)
        assets[Path(theme.name) / filename] = atlas
    # Ship the editable sources alongside the first-frame fallback.
    # The PSP reader handles PNG. Convert any desktop BMP once here.
    for source in [settings, *theme.glob("backgrounds/*.png"), *theme.glob("icons/*.png"),
                   *theme.glob("icons/*.bmp")]:
        if not source.is_file():
            continue
        relative = source.relative_to(THEMES)
        if source.suffix == ".bmp":
            relative = relative.with_suffix(".png")
            target = CACHE / (digest(source) + ".png")
            subprocess.run(["magick", source, "png32:" + str(target)], check=True)
            source = target
        assets[relative] = source
    return assets
```

</details>

### [`install`](../../scripts/runtime_assets.py#L286)

Compare the destination with the previous installation manifest. If the bytes have
changed locally, leave them alone. Only a matching old digest authorizes removal
of a stale generated asset. Old installation records can still mention
the retired Home themes. The installer skips those paths so a rebuild
cannot delete artwork someone kept in an older output folder.

<details>
<summary>Read the full function</summary>

```python
def install(assets, destination):
    """Only replace or remove files matching their last installed checksum."""
    name = hashlib.sha256(os.fsencode(destination.resolve())).hexdigest()
    manifest = CACHE / (name + ".json")
    old = json.loads(manifest.read_text()) if manifest.exists() else {}
    current = {}
    for path in set(assets) | set(map(Path, old)):
        # Previous builds installed backgrounds here. Leave any old
        # copies alone when the Classic packer takes over the manifest.
        if path.parts[0] in ("default", "temporal"):
            continue
        target = destination / path
        if path.is_absolute() or ".." in path.parts or target.resolve() != destination.resolve() / path:
            raise ValueError(f"Unsafe asset path {target}")
        previous = digest(target) if target.is_file() else None
        if path in assets:
            incoming = digest(assets[path])
            if previous != incoming:
                if previous and previous != old.get(str(path)):
                    print(f"Keeping local changes in {target}")
                    continue
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(assets[path], target)
            current[str(path)] = incoming
        elif previous and previous == old[str(path)]:
            target.unlink()
    if current != old:
        manifest.write_text(json.dumps(current, sort_keys=True))
```

</details>

### [`build`](../../scripts/runtime_assets.py#L318)

Adding a new design like `schwarzwalder_black` adds another call to
[prepare](#prepare). Collect all folders in one map before installing.
Otherwise the installer would see the first design as stale when copying
the next one and could remove the first set of unedited drawings.

The same installer handles editable language files and theme assets in
both output directories. For example, a new Spanish dictionary replaces
an untouched copy while an edited copy stays in place. Files under
store are personal choices. Copy those only when missing.

The language folder holds the packed font and both dictionaries. An older
build may still have a customized `languages/es.ini`. The installer removes
only unchanged managed files from that directory and copies surviving
edits into `language/dictionary/` if there is no newer copy there.

<details>
<summary>Read the full function</summary>

```python
def build(directories):
    # Install all folders in one pass. Separate calls to install would
    # treat the first design as obsolete while copying the second one.
    assets = None
    if os.getenv("PSPLAYER_SKIP_THEME_PREPARE") != "1":
        assets = prepare(LAYOUT)
        # A new theme uses the shared layout and its own palette. Keep
        # the same folder restrictions as the PSP. The old default name
        # is an alias for Classic and cannot be selected separately.
        for folder in sorted(THEMES.iterdir()):
            if folder == LAYOUT or not folder.is_dir():
                continue
            if folder.name in ("default", "temporal") or not re.fullmatch(r"[A-Za-z0-9_-]{1,31}", folder.name):
                raise ValueError(f"Invalid theme directory: {folder}")
            assets.update(prepare(folder))
    for root in map(Path, directories):
        if not root.resolve().is_relative_to(Path.cwd()) or root.resolve() == Path.cwd():
            raise ValueError("Build directories must be inside the checkout")
        if assets is not None:
            install(assets, root / "themes")
        # Retire only files installed by the old layout. Preserve a
        # listener's edited copy, including when the new location has
        # already been customized separately. Never follow a directory link.
        legacy = root / "languages"
        language = root / "language"
        if legacy.is_dir() and not legacy.is_symlink():
            install({}, legacy)
            if not any(legacy.iterdir()):
                legacy.rmdir()
        assets_by_name = {Path("fonts/shinonome14.bin"): Path("src/fonts/shinonome14.bin")}
        for code in ("en", "es"):
            name = code + ".ini"
            relative = Path("dictionary") / name
            old = legacy / name
            target = language / relative
            # A surviving old INI was never managed or has local edits.
            # Copy it once so future builds protect the new edit as well.
            if (old.is_file() and not target.exists() and
                    old.resolve() == root.resolve() / "languages" / name and
                    target.resolve() == root.resolve() / "language" / relative):
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(old, target)
            assets_by_name[relative] = Path("src/languages") / name
        install(assets_by_name, language)
        for template in Path("src/store").glob("*.ini"):
            target = root / "store" / template.name
            if not target.exists():
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(template, target)
```

</details>

## `scripts/transform-png-raw.sh`

### [`usage`](../../scripts/transform-png-raw.sh#L24)

Print the accepted pixel formats to standard error. The caller chooses the exit
status so requesting help succeeds while a missing argument fails.

<details>
<summary>Read the full function</summary>

```bash
usage() {
	printf 'Usage: %s [-f rgba8888|8888|rgb565|565|rgba4444|4444] image.png\n' "$0" >&2
}
```

</details>
