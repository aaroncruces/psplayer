# Preparing desktop images for the PSP

[Function index](README.md)

Read [build](#build) first to follow a normal build. The desktop tools prepare raw
files for theme development. The retired Home assets stay outside the player. The Bash converter runs at script scope and
its one named function prints help.

## `scripts/runtime_assets.py`

### [`digest`](../../scripts/runtime_assets.py#L19)

Read a file and return its SHA-256 digest as text. Content comparisons let the
installer recognize a local edit even when the filename stays the same.

<details>
<summary>Read the full function</summary>

```python
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()
```

</details>

### [`texture`](../../scripts/runtime_assets.py#L23)

One 32 × 20 key uses 640 pixels. Require exactly that shape before
asking ImageMagick for the four channels of each pixel. A picture with
the right byte count but the wrong width would wrap into the next row.

<details>
<summary>Read the full function</summary>

```python
def texture(source):
    """Turn one transparent 32 × 20 button into 640 pixels of four color bytes.

    Ask ImageMagick for the dimensions before accepting the raw pixels.
    A 16 × 40 picture has the same byte count but would wrap into the
    wrong rows on the PSP. A second frame is also an error.
    """
    size = subprocess.check_output(["magick", "identify", "-format", "%wx%h", source])
    if size != b"32x20":
        raise ValueError(f"{source} must be one 32x20 icon, got {size.decode()}")
    pixels = subprocess.check_output(["magick", source, "-colorspace", "sRGB",
                                      "-alpha", "on", "-depth", "8", "rgba:-"])
    if len(pixels) != 32 * 20 * 4:
        raise ValueError(f"Incomplete RGBA conversion of {source}")
    return pixels
```

</details>

### [`prepare`](../../scripts/runtime_assets.py#L40)

Follow the [Classic map](../../src/themes/classic/icons.def) from top to
bottom. Cross goes at byte zero. Play begins the second sheet at byte
32,768. Changing one source or its slot invalidates the cached file.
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
    inputs = {}
    key = hashlib.sha256(layout.read_bytes() + Path(__file__).read_bytes())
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
    atlas = CACHE / (key.hexdigest() + ".rgba8888")
    if not atlas.exists():
        # Leave unused rows transparent. Each pixel has four bytes, in
        # red, green, blue, alpha order on the little-endian PSP.
        pixels = bytearray(2 * 256 * 32 * 4)
        for (page, row), source in inputs.items():
            start = (page * 256 + row * 20) * 32 * 4
            pixels[start:start + 20 * 32 * 4] = texture(source)
        with tempfile.TemporaryDirectory(dir=CACHE) as temp:
            packed = Path(temp) / "icons.rgba8888"
            packed.write_bytes(pixels)
            packed.replace(atlas)
    return {Path("classic/icons.rgba8888"): atlas}
```

</details>

### [`install`](../../scripts/runtime_assets.py#L83)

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

### [`build`](../../scripts/runtime_assets.py#L115)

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
