"""Build a disposable copy containing only tracked and unignored project files."""

from pathlib import Path
import configparser
import re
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
    # Every field must have a usable translation on both launch paths.
    # CP437 counts ñ as one font cell even though UTF-8 uses two bytes.
    labels = (root / "src/languages/labels.def").read_text()
    widths = dict(re.findall(r"^LABEL\((\w+), (\d+)\)$", labels, re.M))
    assert widths
    for code in ("en", "es"):
        filename = Path("languages") / (code + ".ini")
        source = (root / "src" / filename).read_bytes()
        assert len(source) <= 8192
        assert (release / filename).read_bytes() == (tmp / filename).read_bytes() == source
        dictionary = configparser.ConfigParser(interpolation=None)
        dictionary.optionxform = str
        dictionary.read_string(source.decode("utf-8-sig"))
        assert set(dictionary["ui"]) == set(widths)
        for key, value in dictionary["ui"].items():
            assert value and len(value.encode("cp437")) <= int(widths[key]), (code, key)
            assert all(32 <= ord(c) <= 126 or c in "áéíóúüñÑÉ" for c in value), (code, key)
    # The Game menu reads the first section of the installed EBOOT.
    # Bytes 8 and 12 give the start of that section and the next one.
    # Check the packaged title so a stale build cannot ship the old name.
    package = (release / "EBOOT.PBP").read_bytes()
    start = int.from_bytes(package[8:12], "little")
    end = int.from_bytes(package[12:16], "little")
    assert package[start:end] == (tmp / "PARAM.SFO").read_bytes()
    assert b"Yet Another PSP Media Player\0" in package[start:end]
    # A successful PSPLink test is meaningful only if the standalone
    # package ships the very same reader and the user call that reaches it.
    meter = (tmp / "volume-reader.prx").read_bytes()
    assert meter and (release / "codecs/volume-reader.prx").read_bytes() == meter
    bridge = (tmp / "codecs/volume.prx").read_bytes()
    assert b"PSPlayerVolume" in bridge and (release / "codecs/volume.prx").read_bytes() == bridge
    # The card must load the exact guard tested with PSPLink, plus
    # a user adapter that imports the guard on a standalone launch.
    guard = (tmp / "power-guard.prx").read_bytes()
    assert guard and (release / "codecs/power-guard.prx").read_bytes() == guard
    adapter = (tmp / "codecs/guard.prx").read_bytes()
    assert b"PSPlayerGuard" in adapter and (release / "codecs/guard.prx").read_bytes() == adapter
    # The card uses a shorter name for the same temporary WMA helper.
    helper = (tmp / "wma/helper.prx").read_bytes()
    assert helper and (release / "codecs/wmb.prx").read_bytes() == helper
    # PSPLink and the Memory Stick need the same optional modules. A
    # missing module must never go unnoticed in a clean release build.
    for codec in (Path("codecs/opus.prx"), Path("codecs/ogg.prx"), Path("codecs/flac.prx"), Path("codecs/aac.prx"), Path("codecs/at3.prx"), Path("codecs/at1.prx"), Path("codecs/wma.prx"), Path("codecs/wml.prx"), Path("codecs/artwork.prx"), Path("codecs/ffmpeg.prx")):
        assert (release / codec).stat().st_size > 0
        assert (release / codec).read_bytes() == (tmp / codec).read_bytes()
    # The shared FFmpeg module also needs its library license and credits.
    assert (release / "licenses/ffmpeg-LGPLv2.1.txt").read_bytes() == (
        root / "src/third_party/ffmpeg-0.8.2/COPYING.LGPLv2.1").read_bytes()
    for license_name in ("libogg.txt", "libvorbis.txt", "libopus.txt", "libopusfile.txt", "ffmpeg.txt"):
        assert (release / "licenses" / license_name).read_bytes() == (root / "src/codecs/licenses" / license_name).read_bytes()
    assets = files(release / "themes")
    buttons = Path("classic/buttons.rgba4444")
    formats = Path("classic/formats.rgba4444")
    symbols = Path("classic/symbols.rgba4444")
    menu = Path("classic/menu_a.rgb565")
    page = Path("classic/browse_a.rgb565")
    body = Path("classic/now_playing_a.rgb565")
    header = Path("classic/now_playing_b.rgb565")
    palette = Path("classic/colors.rgba8888")
    assert set(assets) == {buttons, symbols, formats, page, body, header, palette, menu} and assets == files(tmp / "themes")
    assert len(assets[palette]) == 40 and assets[palette][:4] == bytes.fromhex("273345ff")
    # Classic exchanges the two 240-pixel halves of the tab bar.
    # Only the player image includes four white rows below the bar.
    assert [len(assets[file]) for file in (page, body, header)] == [n * 1024 for n in (152, 256, 61)]
    for y in range(27):
        left = assets[page][(40 + y) * 1024:(41 + y) * 1024]
        right = assets[header][y * 1024:(y + 1) * 1024]
        assert right == left[480:960] + left[:480] + bytes(64)
    assert assets[header][27 * 1024:31 * 1024] == (bytes([255]) * 960 + bytes(64)) * 4
    # Verify RGB565 channel order and the selection's row padding.
    word = 22 // 8 + 32 * (115 // 4) + 2048 * (216 // 8)
    assert assets[page][:20 * 1024] == (word.to_bytes(2, "little") * 480 + bytes(64)) * 20
    # Menu row 76 has two eight-pixel white margins around the blue bar.
    assert len(assets[menu]) == 128 * 1024
    assert assets[menu][76 * 1024:77 * 1024] == (b"\xff" * 16 + word.to_bytes(2, "little") * 312
                                                   + b"\xff" * 16 + bytes(368))
    # A narrow meter still advances one full texture row at a time.
    track = bytes.fromhex("3ce7") * 60 + bytes(904)
    assert assets[body][251 * 1024:] == track * 5
    # B has no unused tail on disk. Its final row ends with the
    # padding to the right of the 108-pixel playback button.
    assert assets[header][-808:] == bytes(808)
    assert len(assets[formats]) == 64 * 128 * 2
    assert len(assets[buttons]) == len(assets[symbols]) == 32 * 256 * 2
    # The first icon in each margin must match its own source. Catch
    # swapped sheets, accidental padding and changes in channel order.
    for sheet, name in ((buttons, "cross"), (symbols, "play")):
        icon = root / f"src/themes/classic/icons/{name}.png"
        pixels = subprocess.check_output(["magick", icon, "-depth", "8", "rgba:-"])
        # Classic narrows the transition while keeping some partial
        # opacity. Verify all channels against the original PNG.
        assert any(pixels)
        for i in range(32 * 20):
            pos = i * 2
            word = int.from_bytes(assets[sheet][pos:pos + 2], "little")
            for channel in range(3):
                assert (word >> (4 * channel)) & 15 == pixels[4 * i + channel] >> 4
            opacity = pixels[4 * i + 3]
            assert word >> 12 == min(15, max(0, (3 * opacity - 128) // 32))
        assert any(0 < byte >> 4 < 15 for byte in assets[sheet][1::2])
    # Check the two margin sheets and seven rows of independent badges
    # against their own image to catch a misplaced crop or a swapped page.
    for sheet, name, x, y, width, height in (
            (buttons, "song", 0, 220, 16, 20),
            (buttons, "song_selected", 16, 220, 16, 20),
            (buttons, "mp3", 0, 240, 20, 10),
            (symbols, "mp3_selected", 0, 240, 20, 10),
            *((formats, name + suffix, i * 20, y, 20, 10)
              for y, suffix in ((0, ""), (10, "_selected"))
              for i, name in enumerate(("flac", "wav", "rate_44100"))),
            (formats, "he1", 0, 80, 30, 10),
            (formats, "he1_selected", 30, 80, 30, 10),
            (formats, "he2", 0, 90, 30, 10),
            (formats, "he2_selected", 30, 90, 30, 10),
            (formats, "mono", 0, 100, 20, 10),
            (formats, "mono_selected", 20, 100, 20, 10),
            (formats, "opus", 0, 70, 20, 10),
            (formats, "opus_selected", 20, 70, 20, 10),
            (formats, "vorbis", 0, 60, 26, 10),
            (formats, "vorbis_selected", 26, 60, 26, 10),
            (formats, "at1", 40, 20, 20, 10),
            (formats, "at1_selected", 40, 50, 20, 10),
            (formats, "at3", 40, 30, 20, 10),
            (formats, "at3_selected", 40, 40, 20, 10),
            (formats, "at3plus", 0, 50, 20, 10),
            (formats, "at3plus_selected", 20, 50, 20, 10),
            (formats, "ac3", 0, 40, 20, 10),
            (formats, "ac3_selected", 20, 40, 20, 10),
            (formats, "ffmpeg", 40, 70, 12, 10),
            (formats, "ffmpeg_selected", 52, 70, 12, 10),
            (formats, "m3u", 48, 120, 16, 8),
            (formats, "m3u_selected", 40, 100, 16, 8),
            (formats, "m3u8", 0, 120, 24, 8),
            (formats, "m3u8_selected", 24, 120, 24, 8),
            (formats, "aac", 0, 110, 26, 10),
            (formats, "aac_selected", 26, 110, 26, 10),
            (formats, "wma", 0, 30, 20, 10),
            (formats, "wma_selected", 20, 30, 20, 10),
            (formats, "rate_48000", 0, 20, 20, 10),
            (formats, "rate_48000_selected", 20, 20, 20, 10),
            (buttons, "cpu", 20, 240, 12, 10),
            (symbols, "cpu_selected", 20, 240, 12, 10)):
        png = root / f"src/themes/classic/icons/{name}.png"
        rgba = subprocess.check_output(["magick", png, "-depth", "8", "rgba:-"])
        assert len(rgba) == width * height * 4
        for row in range(height):
            for col in range(width):
                offset = (row * width + col) * 4
                r, g, b, a = rgba[offset:offset + 4]
                alpha = min(15, max(0, (3 * a - 128) // 32))
                word = r // 16 + 16 * (g // 16) + 256 * (b // 16) + 4096 * alpha
                pos = ((y + row) * (64 if sheet == formats else 32) + x + col) * 2
                assert assets[sheet][pos:pos + 2] == word.to_bytes(2, "little"), (name, col, row)
    # Two notes can touch at x=16. Moving the second one a pixel either
    # way must fail without installing a partial sheet.
    layout = root / "src/themes/classic/icons.def"
    definition = layout.read_text()
    for left, reason in ((15, "overlaps"), (17, "Invalid")):
        layout.write_text(definition.replace("16, 220, 16, 20", f"{left}, 220, 16, 20"))
        rejected = subprocess.run(["python3", "-B", "scripts/runtime_assets.py", "tmp"],
                                  cwd=root, capture_output=True, text=True)
        assert rejected.returncode and reason in rejected.stderr, rejected.stderr
        assert files(tmp / "themes") == assets
    layout.write_text(definition)
    # Remove all three selected variants. The packer must repeat the normal
    # pixels within one sheet for notes and across sheets for the badges.
    variants = [root / f"src/themes/classic/icons/{name}_selected.png" for name in ("song", "mp3", "cpu")]
    saved = [path.read_bytes() for path in variants]
    for path in variants:
        path.unlink()
    make()
    copies = files(tmp / "themes")
    for row in range(220, 240):
        start = row * 64
        normal = assets[buttons][start:start + 32]
        assert copies[buttons][start:start + 64] == normal * 2
    assert copies[symbols][240 * 64:] == assets[buttons][240 * 64:]
    assert copies[symbols][:240 * 64] == assets[symbols][:240 * 64]
    assert copies[buttons] != assets[buttons] and copies[symbols] != assets[symbols]
    for path, data in zip(variants, saved):
        path.write_bytes(data)
    print("PASS independent notes, MP3 badges and CPU warnings, fallback, overlap and bounds", flush=True)
    # Switching styles must refresh both installations. The same art
    # should recover its original partial opacity and unchanged RGB.
    settings = root / "src/themes/classic/theme.ini"
    original = settings.read_text()
    # Only an actual selected picture changes the icon. A theme with
    # one image reuses its exact pixels, even with different text colors.
    variant = root / "src/themes/classic/icons/folder_selected.png"
    original_variant = variant.read_bytes()
    start, middle, end = 200 * 64, 220 * 64, 240 * 64
    normal = assets[symbols][start:middle]
    assert normal != assets[symbols][middle:end]
    variant.unlink()
    settings.write_text(original.replace("browse_ink = 273345", "browse_ink = AA33FF"))
    make()
    single = files(tmp / "themes")
    assert single[palette][:4] == bytes.fromhex("aa33ffff")
    assert single[symbols][start:end] == normal * 2
    # Replace just the selected slot with an unrelated red square.
    subprocess.run(["magick", "-size", "32x20", "xc:red", variant], check=True)
    make()
    changed = files(tmp / "themes")
    assert changed[symbols] == single[symbols][:middle] + bytes.fromhex("0ff0") * 640 + single[symbols][end:]
    assert changed[page] == single[page] == assets[page]
    variant.write_bytes(original_variant)
    print("PASS independent folder drawings, one-image fallback and text colors", flush=True)
    settings.write_text("[icons]\nedges = sharp\n")
    make()
    hard = files(tmp / "themes")
    assert hard == files(release / "themes")
    settings.write_text("[icons]\nedges = smooth\n")
    make()
    smooth = files(tmp / "themes")
    assert smooth == files(release / "themes")
    assert hard[page] == smooth[page] == assets[page]
    for sheet in (buttons, symbols):
        assert len(smooth[sheet]) == len(hard[sheet]) == len(assets[sheet])
        assert assets[sheet] not in (hard[sheet], smooth[sheet])
        for i in range(0, len(smooth[sheet]), 2):
            word = int.from_bytes(smooth[sheet][i:i + 2], "little")
            sharp = int.from_bytes(hard[sheet][i:i + 2], "little")
            crisp = int.from_bytes(assets[sheet][i:i + 2], "little")
            assert (word & 0xfff) == (sharp & 0xfff) == (crisp & 0xfff)
            assert sharp >> 12 == (15 if word >> 12 >= 8 else 0)
    settings.write_text(original)
    make()
    assert assets == files(tmp / "themes") == files(release / "themes")
    # A clean install offers the same text file the player creates on its own.
    assert (tmp / "store/controls.ini").read_bytes() == (release / "store/controls.ini").read_bytes() == (
        root / "src/store/controls.ini").read_bytes()
    assert (tmp / "store/settings.ini").read_bytes() == (release / "store/settings.ini").read_bytes()
    assert not list((root / "src").rglob("*.rgb565"))
    # A new highlight must replace only the first 20 Browse rows. Restoring the PNG
    # must recover the old cache entry without affecting any icon.
    strip = root / "src/themes/classic/backgrounds/browse_selection.png"
    original_strip = strip.read_bytes()
    subprocess.run(["magick", "-size", "480x20", "xc:red", strip], check=True)
    make()
    replacement = bytearray(assets[page])
    replacement[:20 * 1024] = (bytes([31, 0]) * 480 + bytes(64)) * 20
    assert (tmp / "themes" / page).read_bytes() == replacement
    assert files(tmp / "themes") == {**assets, page: replacement}
    strip.write_bytes(original_strip)
    make()
    assert assets == files(tmp / "themes") == files(release / "themes")
    print("PASS clean build, three edge styles and isolated background replacement", flush=True)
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
    previous = (tmp / "themes" / symbols).stat().st_mtime_ns
    unchanged = make("all", "usb-input")
    assert "psp-gcc" not in unchanged and previous == (tmp / "themes" / symbols).stat().st_mtime_ns, unchanged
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
        (output / "store/controls.ini").write_text("[navigation]\nconfirm=CIRCLE\nback=CROSS\n")
        (output / "themes/local").mkdir()
        (output / "themes/local/cover.bin").write_bytes(b"local")
    (root / "src/store/settings.ini").touch()
    # Replace one source in this disposable tree. A custom runtime edit
    # in release must survive while the PSPLink copy receives the new art.
    icon = root / "src/themes/classic/icons/play.png"
    subprocess.run(["magick", "-size", "32x20", "xc:red", icon.with_suffix(".bmp")], check=True)
    icon.unlink()
    (release / "themes" / symbols).write_bytes(b"edited")
    make("clean", "all")
    for output in (tmp, release):
        assert (output / "store/settings.ini").read_text() == "custom"
        assert (output / "store/controls.ini").read_text() == "[navigation]\nconfirm=CIRCLE\nback=CROSS\n"
        assert (output / "themes/local/cover.bin").read_bytes() == b"local"
    updated = (tmp / "themes" / symbols).read_bytes()
    assert (tmp / "themes" / buttons).read_bytes() == assets[buttons]
    assert updated[:32 * 20 * 2] == bytes([0x0f, 0xf0]) * 640
    assert (release / "themes" / symbols).read_bytes() == b"edited"
    print("PASS clean rebuild packed a BMP replacement and preserved local edits")
