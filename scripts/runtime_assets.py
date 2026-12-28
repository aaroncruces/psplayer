"""Pack Classic icons and background strips outside src/ and preserve local edits."""

import configparser
import fcntl
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

CACHE = Path(".cache/runtime")
THEMES = Path("src/themes")


# Read a file and return its SHA-256 digest as text. Content comparisons let the
# installer recognize a local edit even when the filename stays the same.
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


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


def backgrounds(theme):
    """Group PNGs by tab and destination, checking that each fits its page.

    A Browse row can share a VRAM address with a player row. Within
    the same tab and page each row belongs to exactly one source.
    The shorter file for Browse ends at row 152, even though the GPU
    uses a full 256-row texture when drawing it.
    """
    layout = theme / "backgrounds.def"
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
            name, tab, page, top, width, height = (part.strip() for part in line[11:-1].split(","))
            top, width, height = int(top), int(width), int(height)
            slot = tab, int(page)
            if slot not in pages:
                raise ValueError(f"Unknown background page in {line}")
            _, limit, strips, used = pages[slot]
            source = theme / "backgrounds" / (name.lower() + ".png")
            rows = range(top, top + height)
            if (not rows or top < 0 or top + height > limit or not 0 < width <= 480 or
                    used.intersection(rows) or source in names):
                raise ValueError(f"Invalid or overlapping strip in {line}")
            names.add(source)
            used.update(rows)
            strips[source] = top, width, height
    if not pages:
        raise ValueError(f"No backgrounds in {layout}")

    assets = {}
    for filename, rows, strips, used in pages.values():
        path = Path("classic") / filename
        if path in assets or len(used) != rows:
            raise ValueError(f"Repeated filename or unused rows in {filename}")
        assets[path] = pack_background(filename, rows, strips)
    return assets


def pack_background(filename, rows, strips):
    """Pack just the used rows for one file, keeping the GPU row stride.

    A full strip ends at column 479. Even a 60-pixel volume track gets
    1,024 bytes per row, so one transfer can copy the entire file.
    Changing a Browse PNG leaves both player files in the cache.
    """
    key = hashlib.sha256(Path(__file__).read_bytes())
    for source, rect in strips.items():
        key.update(struct.pack("<3H", *rect))
        key.update(digest(source).encode())
    atlas = CACHE / (key.hexdigest() + "." + filename)
    if atlas.exists():
        return atlas

    page = bytearray(512 * rows * 2)
    for source, (top, width, height) in strips.items():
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
            struct.pack_into("<H", page, ((top + y) * 512 + x) * 2, word)
    with tempfile.TemporaryDirectory(dir=CACHE) as temp:
        packed = Path(temp) / filename
        packed.write_bytes(page)
        packed.replace(atlas)
    return atlas


def colors(theme, config):
    """Pack only the text and live meter colors in the order C reads them.

    An RGB value like 1673D8 becomes bytes 16 73 D8 FF. The PSP reads
    them as 0xffd87316. A missing setting keeps that role's default.
    This small table lives in main RAM and never changes an icon.
    """
    table = bytearray()
    for line in (theme / "colors.def").read_text().splitlines():
        if not line.startswith("COLOR("):
            continue
        name, default = (field.strip() for field in line[6:-1].split(","))
        rgb = config.get("colors", name, fallback=None)
        if rgb is None:
            table.extend(int(default, 16).to_bytes(4, "little"))
        elif len(rgb) == 6 and all(c in "0123456789abcdefABCDEF" for c in rgb):
            table.extend(bytes.fromhex(rgb + "ff"))
        else:
            raise ValueError(f"{name} must be six hexadecimal digits (RRGGBB)")
    packed = CACHE / (hashlib.sha256(table).hexdigest() + ".rgba8888")
    if not packed.exists() or packed.read_bytes() != table:
        packed.write_bytes(table)
    return packed


def prepare():
    """Collect the Classic textures and the foreground colors for both tabs.

    Read the same rectangles C uses for drawing. The desktop stores rows
    tightly. Only the first two sheets use the hidden columns. The third
    keeps its original 64-pixel rows in a separate VRAM allocation.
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
    assets[Path("classic/colors.rgba8888")] = colors(theme, config)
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
        assets[Path("classic") / filename] = atlas
    return assets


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


# Reuse one prepared asset map for all output directories. Copy each INI template only
# when its destination is absent so a rebuild preserves user settings.
def build(directories):
    assets = None if os.getenv("PSPLAYER_SKIP_THEME_PREPARE") == "1" else prepare()
    for root in map(Path, directories):
        if not root.resolve().is_relative_to(Path.cwd()) or root.resolve() == Path.cwd():
            raise ValueError("Build directories must be inside the checkout")
        if assets is not None:
            install(assets, root / "themes")
        # Ship the same editable phrases on PSPLink and Memory Stick.
        # The installer preserves any dictionary the listener customized.
        install({Path(lang + ".ini"): Path("src/languages") / (lang + ".ini")
                 for lang in ("en", "es")}, root / "languages")
        for template in Path("src/store").glob("*.ini"):
            target = root / "store" / template.name
            if not target.exists():
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(template, target)


if __name__ == "__main__":
    # Treat every argument as an output folder. Reject obsolete options
    # before their arguments could be mistaken for build destinations.
    if any(arg.startswith("-") for arg in sys.argv[1:]):
        sys.exit("Usage: runtime_assets.py OUTPUT [OUTPUT ...]")
    CACHE.mkdir(parents=True, exist_ok=True)
    with (CACHE / "assets.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        build(sys.argv[1:])
