"""Test the long-window SSR decoder against known stereo samples on the PC.

Run after ./pspdev.sh make, with NumPy, a C compiler and Git available.
This uses the exact patched library source prepared for the PSP. There
is no installed decoder dependency and no music file is required.
"""
import ctypes as c
from pathlib import Path
import runpy
import subprocess
import tempfile

import numpy as np

library = Path(".build/faad2-ssr")
encoder = runpy.run_path("tests/fixtures/ssr_encoder.py")["encode_ssr"]
with tempfile.TemporaryDirectory() as folder:
    root = Path(folder)
    # Match the PRX. Never compile FAAD2's unfinished synthesis alongside ours.
    inputs = sorted(p for p in (library / "libfaad").glob("*.c") if p.name != "ssr.c")
    subprocess.run(["cc", "-shared", "-fPIC", "-O2", "-std=gnu11", "-fno-strict-aliasing",
                    "-DSSR_DEC", "-DMUL_R_C=MUL_C", "-DDISABLE_SBR", "-DHAVE_INTTYPES_H=1",
                    "-DHAVE_MEMCPY=1", "-DHAVE_STRING_H=1", "-DHAVE_STRINGS_H=1",
                    "-DHAVE_SYS_STAT_H=1", "-DHAVE_SYS_TYPES_H=1", "-DHAVE_LRINTF=1",
                    '-DPACKAGE_VERSION="2.11.2"', "-I" + str(library / "include"),
                    "-I" + str(library / "libfaad"), *inputs, "src/modules/codecs/ssr_synthesis.c",
                    "-lm", "-o", root / "ssr.so"], check=True)
    decoder = c.CDLL(str(root / "ssr.so"))
    decoder.NeAACDecOpen.restype = decoder.NeAACDecDecode.restype = c.c_void_p
    decoder.NeAACDecInit2.restype = c.c_byte
    for rate, index in [(44100, 4), (48000, 3)]:
        for channels in (1, 2):
            # White noise exercises all four bands. Independent speakers
            # reveal channel swaps and accidental sharing of filter history.
            source = np.random.default_rng(rate).integers(-16000, 16001, (32768, channels),
                                                          dtype="<i2")
            encoder(source.tobytes(), rate, channels, root / "probe.aac")
            data = (root / "probe.aac").read_bytes()
            config = ((3 << 11) | (index << 7) | (channels << 3)).to_bytes(2, "big")
            handle = c.c_void_p(decoder.NeAACDecOpen())
            assert handle.value
            try:
                hz, count = c.c_ulong(), c.c_ubyte()
                result = decoder.NeAACDecInit2(handle, config, 2, c.byref(hz), c.byref(count))
                assert (result, hz.value, count.value) == (0, rate, channels)
                samples = bytearray()
                while data:
                    # Strip ADTS just as the M4A muxer does. The first two
                    # unsigned longs in FAAD2's report count bytes and samples.
                    size = (int.from_bytes(data[3:6], "big") >> 5) & 8191
                    assert 7 < size <= min(len(data), 1543)
                    packet, data = data[7:size], data[size:]
                    info = (c.c_ulong * 64)()
                    address = decoder.NeAACDecDecode(handle, info, packet, len(packet))
                    assert address and info[0] == len(packet)
                    samples.extend(c.string_at(address, 2 * info[1]))
                # The analysis filter prepends 48 samples. Ignore both
                # edges, where the source has no neighboring window.
                output = np.frombuffer(samples, "<i2").reshape(-1, channels)
                assert output.shape == source.shape
                reference = source[1024:-1024].astype(float)
                error = output[1072:-976] - reference
                quality = 20 * np.log10(np.std(reference) / np.std(error))
                # At most 5% RMS error on noise, which spreads the bit
                # budget across every frequency. Check each speaker separately.
                assert np.all(np.std(error, axis=0) < 0.05 * np.std(reference, axis=0)), quality
                # Change the last packet's sequence from long to short.
                # It follows the 7 or 8 element bits, gain byte and reserved bit.
                invalid = bytearray(packet)
                invalid[2] |= 128 if channels == 1 else 64
                address = decoder.NeAACDecDecode(handle, info, bytes(invalid), len(invalid))
                assert not address and not info[1]
                print(f"PASS {rate} Hz, {channels} channel(s), {quality:.1f} dB, short rejected")
            finally:
                decoder.NeAACDecClose(handle)
