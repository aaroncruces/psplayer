"""Encode private Format Battery excerpts as long-window AAC-SSR.

Use NumPy on the PC. No song data or extra tables go into Git. Read the
codewords and filter taps from our unmodified FAAD2 2.11.2 archive.
Code from FAAD2 is copyright (c) Nero AG, www.nero.com. Thanks to the
FAAD2 contributors. See src/modules/codecs/licenses/faad2.txt for terms.
This test encoder uses a single scale per channel, without psychoacoustic
bit allocation. It is intended for testing the decoder, not mastering.
"""
import re
import tarfile

import numpy as np


def tables():
    """Invert FAAD2's two lookup steps into a bit string for each pair.

    The first five bits choose a starting row. Extra bits pick a row
    nearby. Several lookups may name the same short code, so retain only
    its actual length. The final row and column represent escape values.
    """
    with tarfile.open("src/third_party/faad2-2.11.2.tar.gz") as archive:
        base = "faad2-2.11.2/libfaad/"
        text = archive.extractfile(base + "codebook/hcb_11.h").read().decode()
        taps = archive.extractfile(base + "ssr_ipqf.c").read().decode()
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    first = text.split("hcb11_1[32]")[1].split("};")[0]
    second = text.split("hcb11_2[374]")[1].split("};")[0]
    offsets = re.findall(r"{\s*(\d+),\s*(\d+)\s*}", first)
    entries = re.findall(r"{\s*(\d+),\s*(\d+),\s*(\d+)\s*}", second)
    words = {}
    for prefix, (start, width) in enumerate(offsets):
        for tail in range(1 << int(width)):
            length, x, y = map(int, entries[int(start) + tail])
            bits = f"{prefix:05b}" + (format(tail, f"0{width}b") if int(width) else "")
            words[x, y] = bits[:length]
    half = np.fromstring(taps.split("a_half[48]")[1].split("{")[1].split("}")[0], sep=",")
    if len(words) != 289 or len(half) != 48:
        raise ValueError("Unexpected FAAD2 table layout")
    # Table 66 uses eight times FAAD2's stored values. Mirror the second half.
    angle = np.outer(np.arange(1, 8, 2), np.arange(-3, 189, 2)) * np.pi / 16
    return words, 8 * np.r_[half, half[::-1]] * np.cos(angle)


def spectrum(samples, filters):
    """Separate one speaker's samples into four bands and transform each.

    A shift by four input samples gives the next value in every band.
    The filter rows have squared length four. Dividing by four keeps
    the same level after synthesis. Each 512-value window overlaps its
    neighbor by 256. The first frame primes the decoder with silence.
    """
    windows = np.lib.stride_tricks.sliding_window_view
    padded = np.pad(samples, (48, 48 + (-len(samples)) % 1024))
    bands = (windows(padded, 96)[::4][:-1] @ filters.T) / 4
    chunks = windows(np.pad(bands, ((256, 256), (0, 0))), 512, axis=0)[::256].copy()
    # Raise band 1 for one packet every 16. A gain change starting at
    # slot 16 lasts eight samples and also affects the next left half.
    ramp = 2.0 ** np.clip((136 - np.arange(256)) / 8, 0, 1)
    chunks[3::16, 1, :256] *= 2
    chunks[3::16, 1, 256:] *= ramp
    chunks[4::16, 1, :256] *= ramp
    n = np.arange(512) + 0.5
    basis = np.cos(np.outer(n + 128, np.arange(256) + 0.5) * np.pi / 256)
    values = (chunks * np.sin(n * np.pi / 512)) @ (2 * basis)
    # In SSR the second and fourth spectra run from high to low.
    values[:, 1::2] = values[:, 1::2, ::-1].copy()
    return values.reshape(-1, 1024)


def channel(values, adjust, words, widths, fields=False, virtual=False):
    """Fit 1024 spectral lines into the AAC budget for one channel.

    Codebook 11 sends two magnitudes, then signs and finally any values
    too large for the table. A larger scale makes the integers smaller.
    Leave space for the gain bits, channel tags and end marker. The
    Scalable fixture asks for the three common fields before framing.
    """
    # ER virtual book 31 allows magnitudes up to 2,047. Reserve space
    # for 49 five-bit book numbers, scales, gain and the packet header.
    limit, budget = (2047, 5760) if virtual else (8191, 5980)
    scaled = np.abs(values) ** 0.75
    for gain in range(108, 212, 2):
        q = np.rint(scaled * 2 ** ((100 - gain) * 0.1875)).astype(int)
        if q.max() > limit:
            continue
        tiny = np.minimum(q, 16)
        size = widths[tiny[::2], tiny[1::2]].sum() + np.count_nonzero(q)
        size += (2 * np.floor(np.log2(q[q >= 16])) - 3).sum()
        if size <= budget:
            break
    else:
        raise ValueError("SSR channel exceeds one packet")
    # Sine window, 49 scale bands, no prediction. A single section
    # covers 31 + 18 bands, with no scale differences, pulse or TNS.
    bits = [f"{gain:08b}", "00001100010", "10111111110010", "0" * 51,
            "101001010110000" if adjust else "0"]
    signs = (values < 0).tolist()
    q = q.tolist()
    for i in range(0, 1024, 2):
        x, y = q[i], q[i + 1]
        bits.append(words[min(16, x), min(16, y)])
        if x:
            bits.append("1" if signs[i] else "0")
        if y:
            bits.append("1" if signs[i + 1] else "0")
        for value in (x, y):
            if value >= 16:
                power = value.bit_length() - 1
                bits.append("1" * (power - 4) + "0" + format(value - (1 << power), f"0{power}b"))
    if fields:
        return bits[0], bits[2] + bits[3][:49], "".join(bits[5:])
    return "".join(bits)


def encode_ssr(pcm, rate, count, output):
    """Write an ADTS intermediate for lossless remuxing into M4A or MP4.

    The caller supplies interleaved little-endian signed 16-bit PCM.
    Keep the source level. Each frame carries either a single
    channel or an independent pair, followed by the AAC end marker.
    """
    samples = np.frombuffer(pcm, dtype="<i2").reshape(-1, count).astype(float)
    words, filters = tables()
    widths = np.array([[len(words[x, y]) for y in range(17)] for x in range(17)])
    channels = [spectrum(track, filters) for track in samples.T]
    index = {44100: 4, 48000: 3}[rate]
    with output.open("wb") as stream:
        for number, frame in enumerate(zip(*channels)):
            bits = {1: "0000000", 2: "00100000"}[count]
            bits += "".join(channel(v, number % 16 == 3, words, widths) for v in frame)
            bits += "111"
            bits += "0" * (-len(bits) % 8)
            size = len(bits) // 8 + 7
            stream.write(bytes([255, 241, 128 | index << 2, count << 6 | size >> 11,
                                (size >> 3) & 255, (size & 7) << 5 | 31, 252]))
            stream.write(int(bits, 2).to_bytes(size - 7, "big"))
