# Preparing desktop images for the PSP

[Function index](README.md)

Read [build](#build) first to follow a normal build. The desktop tools prepare raw
files for theme development. The retired Home assets stay outside the player. The Bash converter runs at script scope and
its one named function prints help.

## `scripts/runtime_assets.py`

### [`digest`](../../scripts/runtime_assets.py#L20)

Read a file and return its SHA-256 digest as text. Content comparisons let the
installer recognize a local edit even when the filename stays the same.

<details>
<summary>Read the full function</summary>

```python
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()
```

</details>

### [`texture`](../../scripts/runtime_assets.py#L24)

One 32 × 20 key uses 640 pixels. Require exactly that shape before
asking ImageMagick for the four channels of each pixel. A picture with
the right byte count but the wrong width would wrap into the next row.

Keep the top four bits of each channel. Opaque red starts as `ff 00 00 ff`.
The PSP stores the lower byte first, so the converter writes `0f f0`.
Reading the two together gives `0xf00f`, with opacity 15 and red 15.
One button takes 1,280 bytes and still covers 32 × 20 pixels.

Try a pixel whose opacity is 127, then one with 128. With
[sharp edges](../theme-design.md#choose-icon-edges) only the second
pixel will show on the PSP. With smooth edges the opacity values become
7 and 8 out of 15. The RGB bits stay identical in both versions.

<details>
<summary>Read the full function</summary>

```python
def texture(source, edges):
    """Turn one transparent 32 × 20 button into 640 two-byte RGBA4444 pixels.

    Ask ImageMagick for the dimensions before accepting the raw pixels.
    A 16 × 40 picture has the same byte count but would wrap into the
    wrong rows on the PSP. A second frame is also an error.
    The designer can choose sharp outlines without changing any colors
    inside the key. Smooth edges keep all 16 available opacity levels.
    """
    size = subprocess.check_output(["magick", "identify", "-format", "%wx%h", source])
    if size != b"32x20":
        raise ValueError(f"{source} must be one 32x20 icon, got {size.decode()}")
    pixels = subprocess.check_output(["magick", source, "-colorspace", "sRGB",
                                      "-alpha", "on", "-depth", "8", "rgba:-"])
    if len(pixels) != 32 * 20 * 4:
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
        packed.append((red >> 4) | (green & 0xf0))
        packed.append((blue >> 4) | (alpha & 0xf0))
    return packed
```

</details>

### [`prepare`](../../scripts/runtime_assets.py#L55)

Follow the [Classic map](../../src/themes/classic/icons.def) from top to
bottom. Cross goes at byte zero. Play begins the second sheet at byte
16,384. Both sheets together take 32,768 bytes. Changing one source,
its slot or the edge choice changes which cached file we use.
A missing setting preserves smooth edges. A misspelling such as
`edges = sharpp` stops the build before it replaces any working icons.
If two pictures claim a slot the converter stops before installing either.

<details>
<summary>Read the full function</summary>

```python
def prepare():
    """Pack the Classic buttons and symbols into two consecutive 32 × 256 pages.

    Read the same slot numbers C uses for drawing. The desktop stores rows
    tightly. The PSP spreads them across the hidden columns at startup.
    Changing one source image, the map or this converter invalidates the
    cached file. The build lock keeps two callers from publishing at once.
    """
    theme = THEMES / "classic"
    layout = theme / "icons.def"
    # This choice belongs to the theme author. Older designs without
    # an edge setting keep the opacity supplied by their PNGs.
    settings = theme / "theme.ini"
    config = configparser.ConfigParser(interpolation=None)
    if settings.exists():
        config.read_string(settings.read_text(), source=str(settings))
    edges = config.get("icons", "edges", fallback="smooth")
    if edges not in ("sharp", "smooth"):
        raise ValueError(f"{settings}: [icons] edges must be sharp or smooth")
    inputs = {}
    key = hashlib.sha256(layout.read_bytes() + Path(__file__).read_bytes())
    # Switching edge style changes the packed bytes even when every
    # source image stays the same. Give each style its own cached sheet.
    key.update(edges.encode())
    for line in layout.read_text().splitlines():
        if not line.startswith("ICON("):
            continue
        name, page, row, _ = (field.strip() for field in line[5:-1].split(","))
        slot = int(page), int(row)
        if slot in inputs or slot[0] not in (0, 1) or not 0 <= slot[1] < 12:
            raise ValueError(f"Invalid or repeated icon slot in {line}")
        base = theme / "icons" / name.lower()
        choices = [base.with_suffix(ext) for ext in (".png", ".bmp")]
        found = [path for path in choices if path.is_file()]
        if len(found) != 1:
            raise ValueError(f"Supply exactly one {base}.png or .bmp")
        inputs[slot] = found[0]
        key.update(digest(found[0]).encode())
    if not inputs:
        raise ValueError(f"No icons in {layout}")
    atlas = CACHE / (key.hexdigest() + ".rgba4444")
    if not atlas.exists():
        # Leave unused rows transparent. One 32-pixel row takes 64
        # bytes in the file and one full sheet takes 16 KiB.
        pixels = bytearray(2 * 256 * 32 * 2)
        for (page, row), source in inputs.items():
            start = (page * 256 + row * 20) * 32 * 2
            pixels[start:start + 20 * 32 * 2] = texture(source, edges)
        with tempfile.TemporaryDirectory(dir=CACHE) as temp:
            packed = Path(temp) / "icons.rgba4444"
            packed.write_bytes(pixels)
            packed.replace(atlas)
    return {Path("classic/icons.rgba4444"): atlas}
```

</details>

### [`install`](../../scripts/runtime_assets.py#L110)

Compare the destination with the previous installation manifest. If the bytes have
changed locally, leave them alone. Only a matching old digest authorizes removal
of a stale generated asset.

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

### [`build`](../../scripts/runtime_assets.py#L142)

Reuse one prepared asset map for all output directories. Copy each INI template
only when its destination is absent so a rebuild preserves user settings.

<details>
<summary>Read the full function</summary>

```python
def build(directories):
    assets = None if os.getenv("PSPLAYER_SKIP_THEME_PREPARE") == "1" else prepare()
    for root in map(Path, directories):
        if not root.resolve().is_relative_to(Path.cwd()) or root.resolve() == Path.cwd():
            raise ValueError("Build directories must be inside the checkout")
        if assets is not None:
            install(assets, root / "themes")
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
