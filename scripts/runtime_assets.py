"""Prepare prototype textures outside src/ and preserve user-edited files."""

import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

CACHE = Path(".cache/runtime")
THEMES = Path("src/themes")
CONVERTER = Path("scripts/transform-png-raw.sh")


# Read a file and return its SHA-256 digest as text. Content comparisons let the
# installer recognize a local edit even when the filename stays the same.
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def texture(source, fmt):
    """Cache by input bytes, element role, converter and output format."""
    name = source.stem.replace(" ", "_")
    menu = name == "home_menu_background"
    background = source.parent.name == "backgrounds" and not menu
    key = f"{source}-{digest(source)}-{digest(CONVERTER)}-{digest(Path(__file__))}-{fmt}"
    folder = CACHE / hashlib.sha256(key.encode()).hexdigest()
    if folder.exists():
        return next(folder.glob(f"*.{fmt}"))
    with tempfile.TemporaryDirectory(dir=CACHE) as temp:
        visible = Path(temp) / "visible.png"
        resize = ["-resize", "480x272^", "-gravity", "center", "-extent", "480x272"] if background else ["-resize", "512x512>"]
        subprocess.run(["magick", source, "-auto-orient", *resize, visible], check=True)
        size = subprocess.check_output(["magick", "identify", "-format", "%w %h", visible])
        width, height = (1 << (int(n) - 1).bit_length() for n in size.split())
        png = Path(temp) / f"{name}_{width}x{height}.png"
        subprocess.run(["magick", visible, "-background", "none", "-gravity", "northwest",
                        "-extent", f"{width}x{height}", png], check=True)
        subprocess.run([CONVERTER, "--format", fmt, png], check=True)
        raw = png.with_suffix("." + fmt)
        folder.mkdir()
        raw.replace(folder / raw.name)
    return folder / raw.name


def prepare():
    """Ignore legacy generated previews and convert only the required formats."""
    assets = {}
    for source in sorted(THEMES.rglob("*")):
        if source.suffix.lower() not in (".png", ".bmp", ".jpg", ".jpeg", ".webp"):
            continue
        if re.search(r"_\d+x\d+\.png$", source.name, re.I):
            continue
        default = "rgb565" if source.parent.name == "backgrounds" and source.stem != "home_menu_background" else "rgba4444"
        for fmt in os.getenv("PSPLAYER_THEME_RAW_FORMATS", default).split():
            if fmt not in ("rgb565", "rgba4444", "rgba8888"):
                raise ValueError(f"Unsupported format {fmt}")
            raw = texture(source, fmt)
            dest = source.parent.relative_to(THEMES) / raw.name
            if dest in assets:
                raise ValueError(f"Two source images produce {dest}")
            assets[dest] = raw
    return assets


def install(assets, destination):
    """Only replace or remove files matching their last installed checksum."""
    name = hashlib.sha256(os.fsencode(destination.resolve())).hexdigest()
    manifest = CACHE / (name + ".json")
    old = json.loads(manifest.read_text()) if manifest.exists() else {}
    current = {}
    for path in set(assets) | set(map(Path, old)):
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
