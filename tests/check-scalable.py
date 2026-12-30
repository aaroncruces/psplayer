"""Check the hardware adapter on the PC before asking the PSP to decode.

Run from the repository root with NumPy, a C compiler and ffmpeg.
The encoder constructs LC and Scalable layouts separately. A single
shifted bit in a channel must fail the exact comparison. The final
waveform comparison also catches a shared error such as half volume.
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
    subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-shared", "-fPIC",
                    "-Isrc", "-I" + directory, "src/modules/codecs/scalable.c",
                    "-o", root / "test.so"], check=True)
    repack = ctypes.CDLL(str(root / "test.so")).scalable_packet
    output = ctypes.create_string_buffer(1536)
    for hz, index in [(44100, 4), (48000, 3)]:
        for channels in (1, 2):
            source = np.random.default_rng(hz).integers(-14000, 14001, (32768, channels), dtype="<i2")
            encoded = bytearray()
            # One recording in two packet layouts must yield the very
            # same bytes for the PSP, including the end of the left ear.
            ordinary = fixture["scalable_frames"](source.tobytes(), channels)
            resilient = fixture["scalable_frames"](source.tobytes(), channels, "ER-SCL")
            for (base, lc), (er, reference) in zip(ordinary, resilient, strict=True):
                size = repack(er, len(er), channels, 1, output)
                assert size == len(lc) and output.raw[:size] == reference == lc
                assert not repack(er, len(er) - 1, channels, 1, output)
                assert not repack(er + b"\0", len(er) + 1, channels, 1, output)
                size = repack(base, len(base), channels, 0, output)
                assert size == len(lc) and output.raw[:size] == lc
                length = size + 7
                encoded.extend([255, 241, 64 | index << 2, channels << 6 | length >> 11,
                                length >> 3 & 255, (length & 7) << 5 | 31, 252])
                encoded.extend(lc)
                # Never submit a truncated group or silently discard an extension.
                assert not repack(base, len(base) - 1, channels, 0, output)
                assert not repack(base + b"\0", len(base) + 1, channels, 0, output)
            pcm = subprocess.check_output(["ffmpeg", "-nostdin", "-v", "error", "-xerror",
                                           "-f", "aac", "-i", "-", "-f", "s16le", "-"], input=encoded)
            # The first half of the transform was padded with 1,024 zeros.
            got = np.frombuffer(pcm, dtype="<i2").reshape(-1, channels)[1024:]
            assert got.shape == source.shape
            relative = np.linalg.norm(got.astype(float) - source, axis=0) / np.linalg.norm(source, axis=0)
            print(hz, channels, "relative RMS error per channel", relative)
            assert max(relative) < 0.05
    # A silent mono long window with zero bands. Flip the TNS and LTP
    # flags separately, then try invalid channel counts and a bad length.
    assert repack(bytes(3), 3, 1, 0, output) == 4
    for bad in (b"\0\x20\0", b"\0\x10\0", b"\x80\0\0", b"\x0f\xc0\0"):
        assert not repack(bad, 3, 1, 0, output)
    # In a silent long pair the window and mask occupy 12 bits.
    # The left flags and gain use ten more. Bit 22 starts the right
    # flags. Neither channel may turn on an unsupported tool.
    assert repack(bytes(4), 4, 2, 1, output)
    for bit in (12, 13, 22, 23):
        bad = (1 << (31 - bit)).to_bytes(4, "big")
        assert not repack(bad, 4, 2, 1, output)
    for count in (0, 3):
        assert not repack(bytes(3), 3, count, 0, output)
    assert not repack(bytes(1537), 1537, 2, 0, output)
print("PASS AAC Scalable and ER Scalable layer zero, LC equivalence, levels and rejection checks")
