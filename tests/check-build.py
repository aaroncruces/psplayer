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
    assert "Transforming PNG" not in make("clean")
    assert "Transforming PNG" in make()
    tmp, release = root / "tmp", root / "release"
    assert (release / "EBOOT.PBP").is_file() and (tmp / "psplayer.elf").is_file()
    assets = files(release / "themes")
    assert len(assets) >= 2 and assets == files(tmp / "themes")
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
    unchanged = make("all", "usb-input")
    assert "psp-gcc" not in unchanged and "Transforming PNG" not in unchanged, unchanged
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
    (root / "src/themes/default/images/backgrounds/home_menu_background.png").unlink()
    (release / "themes/default/images/backgrounds/home_menu_background_512x256.rgba4444").write_bytes(b"edited")
    make("clean", "all")
    for output in (tmp, release):
        assert (output / "store/settings.ini").read_text() == "custom"
        assert (output / "themes/local/cover.bin").read_bytes() == b"local"
    assert len(files(tmp / "themes")) == len(assets)
    assert (release / "themes/default/images/backgrounds/home_menu_background_512x256.rgba4444").read_bytes() == b"edited"
    print("PASS clean rebuild kept edits and removed only stale generated textures")
