"""Compare ER AAC-LC packet translation with independent LC framing.

Run from the project root with NumPy and a C compiler. Use different
noise for each ear. An incorrect book width or a dropped sign would
move the next channel and fail the byte comparison, even on a PC
whose audio decoder could hide the damage.
"""
import ctypes
from pathlib import Path
import runpy
import subprocess
import tempfile

import numpy as np

fixture = runpy.run_path("tests/fixtures/scalable_encoder.py")
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    with (root / "aac_tables.inc").open("w") as output:
        subprocess.run(["python3", "-B", "scripts/aac-tables.py"], stdout=output, check=True)
    # Export the actual enum values rather than assuming a particular order.
    subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-shared",
                    "-fPIC", "-DYAPMP_ER_LC", "-Isrc", "-I" + directory,
                    "src/modules/codecs/scalable.c", "-x", "c", "-", "-o", root / "test.so"],
                   input=b'#include "audio/audio_format.h"\n'
                         b'int plain=AUDIO_AAC_ER_LC, bounded=AUDIO_AAC_ER_VCB;\n', check=True)
    lib = ctypes.CDLL(str(root / "test.so"))
    repack = lib.er_lc_packet
    plain = ctypes.c_int.in_dll(lib, "plain").value
    bounded = ctypes.c_int.in_dll(lib, "bounded").value
    output = ctypes.create_string_buffer(1536)
    for rate in (44100, 48000):
        for channels in (1, 2):
            pcm = np.random.default_rng(rate).integers(-15000, 15001, (32768, channels), dtype="<i2")
            for mode, profile in [("ER", plain), ("VCB", bounded)]:
                for packet, lc in fixture["scalable_frames"](pcm.tobytes(), channels, mode):
                    size = repack(packet, len(packet), channels, profile, output)
                    assert size == len(lc) and output.raw[:size] == lc
                    assert not repack(packet, len(packet) - 1, channels, profile, output)
                    extended = packet + b"\0"
                    assert not repack(extended, len(extended), channels, profile, output)
    # No coded bands, one gain and a long window. Add the end marker.
    assert repack(bytes(4), 4, 1, plain, output) == 4 and output.raw[:4] == bytes.fromhex("00000007")
    for bit in (12, 22, 23, 24, 25, 26):
        assert not repack((1 << (31 - bit)).to_bytes(4, "big"), 4, 1, plain, output)
    # Four spectral lines in one band. Book 16 accepts a single escape
    # of 16, rejects 17. A valid example also tests a partial final byte.
    words, _ = runpy.run_path("tests/fixtures/ssr_encoder.py")["tables"]()
    for magnitude in (16, 17):
        sound = words[16, 0] + "00" + format(magnitude - 16, "04b") + words[0, 0]
        bits = "0" * 12 + "00000000010" + "10000" + "0000" + sound
        packet = int(bits + "0" * (-len(bits) % 8), 2).to_bytes((len(bits) + 7) // 8, "big")
        assert bool(repack(packet, len(packet), 1, bounded, output)) == (magnitude == 16)
    for channels in (0, 3):
        assert not repack(bytes(4), 4, channels, plain, output)
    assert not repack(bytes(1537), 1537, 2, bounded, output)
print("PASS ER AAC-LC, ordinary and resilient sections, packet equivalence and rejection")
