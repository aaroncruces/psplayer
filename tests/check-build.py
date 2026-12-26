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
    sheet = Path("classic/icons.rgba8888")
    assert set(assets) == {sheet} and assets == files(tmp / "themes")
    assert len(assets[sheet]) == 2 * 32 * 256 * 4
    # The first icon in each margin must match its own source. Catch
    # swapped sheets, accidental padding and changes in channel order.
    for page, name in enumerate(("cross", "play")):
        icon = root / f"src/themes/classic/icons/{name}.png"
        pixels = subprocess.check_output(["magick", icon, "-depth", "8", "rgba:-"])
        start = page * 32 * 256 * 4
        assert any(pixels) and assets[sheet][start:start + len(pixels)] == pixels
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
    assert updated[:32768] == assets[sheet][:32768]
    assert updated[32768:32768 + 32 * 20 * 4] == bytes([255, 0, 0, 255]) * 640
    assert (release / "themes" / sheet).read_bytes() == b"edited"
    print("PASS clean rebuild packed a BMP replacement and preserved local edits")
