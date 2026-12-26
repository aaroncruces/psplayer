"""Build a disposable copy containing only tracked and unignored project files."""

from pathlib import Path
import shutil
import subprocess
import tempfile


# Run the PSP build wrapper in the disposable checkout. Merging diagnostics into the
# captured log gives the caller a single trace to inspect for errors and unexpected
# rebuilds.
def make(*targets):
    result = subprocess.run(["./pspdev.sh", "make", *targets], cwd=root, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if result.returncode:
        raise SystemExit(result.stdout)
    return result.stdout


# Snapshot relative paths and file bytes. Two output trees can then be compared directly
# even when their absolute paths and modification times differ.
def files(directory):
    return {p.relative_to(directory): p.read_bytes() for p in directory.rglob("*") if p.is_file()}


with tempfile.TemporaryDirectory() as folder:
    root = Path(folder)
    paths = subprocess.check_output(["git", "ls-files", "-co", "--exclude-standard", "-z"])
    for item in paths.decode().split("\0"):
        path = Path(item)
        if path.is_file():
            (root / path).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(path, root / path)
    make("clean")
    assert not (root / "release/themes").exists()
    make()
    tmp, release = root / "tmp", root / "release"
    assert (release / "EBOOT.PBP").is_file() and (tmp / "psplayer.elf").is_file()
    assets = files(release / "themes")
    sheet = Path("classic/icons.rgba4444")
    assert set(assets) == {sheet} and assets == files(tmp / "themes")
    assert len(assets[sheet]) == 2 * 32 * 256 * 2
    # The first icon in each margin must match its own source. Catch
    # swapped sheets, accidental padding and changes in channel order.
    for page, name in enumerate(("cross", "play")):
        icon = root / f"src/themes/classic/icons/{name}.png"
        pixels = subprocess.check_output(["magick", icon, "-depth", "8", "rgba:-"])
        start = page * 32 * 256 * 2
        # Classic keeps the RGB channels and gives each edge pixel
        # either zero or full opacity. Half coverage rounds up.
        assert any(pixels)
        for i in range(32 * 20):
            pos = start + i * 2
            word = int.from_bytes(assets[sheet][pos:pos + 2], "little")
            for channel in range(3):
                assert (word >> (4 * channel)) & 15 == pixels[4 * i + channel] >> 4
            assert word >> 12 == (15 if pixels[4 * i + 3] >= 128 else 0)
    assert all(byte >> 4 in (0, 15) for byte in assets[sheet][1::2])
    # Switching styles must refresh both installations. The same art
    # should recover its original partial opacity and unchanged RGB.
    settings = root / "src/themes/classic/theme.ini"
    original = settings.read_text()
    settings.write_text("[icons]\nedges = smooth\n")
    make()
    smooth = (tmp / "themes" / sheet).read_bytes()
    assert smooth == (release / "themes" / sheet).read_bytes()
    assert any(0 < byte >> 4 < 15 for byte in smooth[1::2])
    assert len(smooth) == len(assets[sheet])
    for i in range(0, len(smooth), 2):
        word = int.from_bytes(smooth[i:i + 2], "little")
        sharp = int.from_bytes(assets[sheet][i:i + 2], "little")
        assert (word & 0xfff) == (sharp & 0xfff)
        assert sharp >> 12 == (15 if word >> 12 >= 8 else 0)
    settings.write_text(original)
    make()
    assert assets == files(tmp / "themes") == files(release / "themes")
    assert (tmp / "store/settings.ini").read_bytes() == (release / "store/settings.ini").read_bytes()
    assert not list((root / "src").rglob("*.rgb565"))
    print("PASS fresh build and matching runtime assets", flush=True)
    # A breakpoint can resolve from the ELF even if GDB cannot find the C
    # source. Verify both in the same container used by the VS Code adapter.
    gdb = subprocess.check_output([
        "./scripts/psp-gdb-mi.sh", "-nx", "-batch", "-ex", "file psplayer.elf",
        "-ex", "break main", "-ex", "list main", "-ex", "info source"
    ], cwd=root, text=True)
    assert "Breakpoint 1 at " in gdb and "int main(void)" in gdb, gdb
    assert str(root / "src/main.c") in gdb, gdb
    print("PASS GDB resolved main and opened this checkout's source", flush=True)
    make("usb-input")
    previous = (tmp / "themes" / sheet).stat().st_mtime_ns
    unchanged = make("all", "usb-input")
    assert "psp-gcc" not in unchanged and previous == (tmp / "themes" / sheet).stat().st_mtime_ns, unchanged
    header = root / "src/lib/graphics/framebuffer.h"
    objects = {p:p.stat().st_mtime_ns for p in tmp.rglob("*.o")}
    expected = {p for p in objects if "src/lib/graphics/framebuffer.h" in p.with_suffix(".d").read_text()}
    header.touch()
    make("all", "usb-input")
    changed = {p for p, stamp in objects.items() if p.stat().st_mtime_ns != stamp}
    assert expected == changed and 1 < len(changed) < len(objects), (expected, changed)
    print(f"PASS header rebuilt {len(changed)} of {len(objects)} objects, idle build reused all", flush=True)
    for output in (tmp, release):
        (output / "store/settings.ini").write_text("custom")
        (output / "themes/local").mkdir()
        (output / "themes/local/cover.bin").write_bytes(b"local")
    (root / "src/store/settings.ini").touch()
    # Replace one source in this disposable tree. A custom runtime edit
    # in release must survive while the PSPLink copy receives the new art.
    icon = root / "src/themes/classic/icons/play.png"
    subprocess.run(["magick", "-size", "32x20", "xc:red", icon.with_suffix(".bmp")], check=True)
    icon.unlink()
    (release / "themes" / sheet).write_bytes(b"edited")
    make("clean", "all")
    for output in (tmp, release):
        assert (output / "store/settings.ini").read_text() == "custom"
        assert (output / "themes/local/cover.bin").read_bytes() == b"local"
    updated = (tmp / "themes" / sheet).read_bytes()
    assert updated[:16384] == assets[sheet][:16384]
    assert updated[16384:16384 + 32 * 20 * 2] == bytes([0x0f, 0xf0]) * 640
    assert (release / "themes" / sheet).read_bytes() == b"edited"
    print("PASS clean rebuild packed a BMP replacement and preserved local edits")
