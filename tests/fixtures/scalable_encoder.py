"""Make local AAC Scalable, ER AAC Scalable, ER AAC-LC and ER AAC-LTP samples and equivalent LC packets.

Run from the project root. Only the test PC needs NumPy. Reuse the
quantizer and FAAD2 code words credited in ssr_encoder.py. Scalable
uses one full-width transform here, without SSR's four-band filter.
See ISO/IEC 14496-3, subpart 4, tables 4.13, 4.15, 4.19 and 4.50.
"""
import runpy
import struct
from pathlib import Path

import numpy as np


def scalable_frames(pcm, channels, mode="SCL"):
    """Yield a Scalable or ER packet and the matching raw LC reference for each window.

    The second packet completes the overlap with the first. A final zero
    half-window lets the decoder finish the last notes. Both packet layouts
    receive the same quantized values, before either is packed into bytes.
    """
    shared = runpy.run_path("tests/fixtures/ssr_encoder.py")
    words, _ = shared["tables"]()
    widths = np.array([[len(words[x, y]) for y in range(17)] for x in range(17)])
    samples = np.frombuffer(pcm, dtype="<i2").reshape(-1, channels).astype(float)
    padded = np.pad(samples, ((1024, 1024 + (-len(samples)) % 1024), (0, 0)))
    frames = np.lib.stride_tricks.sliding_window_view(padded, 2048, axis=0)[::1024]
    n = np.arange(2048) + 0.5
    basis = np.cos(np.outer(n + 512, np.arange(1024) + 0.5) * np.pi / 1024)
    spectrum = (frames.reshape(-1, 2048) * np.sin(n * np.pi / 2048)) @ (2 * basis)
    for pair in spectrum.reshape(-1, channels, 1024):
        # Long sine window, 49 bands, no stereo mask, TNS or prediction.
        window = "0000110001"
        base = window + ("00" if channels == 2 else "") + "00" * channels
        # Type 20 with epConfig zero places each ear's two tool
        # flags just before that ear's gain, unlike ordinary type 6.
        if mode == "ER-SCL":
            base = window + ("00" if channels == 2 else "")
        lc = "00100001" + window + "000" if channels == 2 else "0000000"
        # Type 17 uses the channel count in place of an element ID.
        # Keep the four-bit tag and the stereo common-window flag.
        if mode in ("ER", "VCB"):
            base = "0000" + ("1" + window + "000" if channels == 2 else "")
        for values in pair:
            gain, codes, sound = shared["channel"](values, False, words, widths, fields=True, virtual=mode == "VCB")
            if mode in ("SCL", "ER-SCL"):
                flags = "00" if mode == "ER-SCL" else ""
                base += flags + gain + codes + sound
            else:
                # Book 31 describes exactly one band. The LC reference
                # describes all 49 with a single ordinary escape section.
                sections = "11111" * 49 + "0" * 49 if mode == "VCB" else codes
                base += gain + (window + "0" if channels == 1 else "") + sections + "000" + sound
            lc += gain + (window + "0" if channels == 1 else "") + codes + "000" + sound
        yield tuple(int(b + "0" * (-len(b) % 8), 2).to_bytes((len(b) + 7) // 8, "big")
                    for b in (base, lc + "111"))


def mp4_box(kind, body):
    """Wrap a payload in one MP4 box. Its length includes the eight-byte header."""
    return struct.pack(">I4s", len(body) + 8, kind) + body


def configuration(rate, channels, mode):
    """Name the packet layout and channel count in the MP4 decoder settings.

    Types 17, 19 and 20 set extensionFlag. VCB modes set the section resilience flag.
    The remaining flags and epConfig are zero, so no second stream is needed.
    """
    index = {44100: 4, 48000: 3}[rate]
    # Type 20 has a three-bit layer, four extension flags and two
    # protection bits after the initial word. Nine zero bits take two
    # bytes including padding. A three-byte record would lose a bit.
    if mode == "ER-SCL":
        return struct.pack(">HH", 20 << 11 | index << 7 | channels << 3 | 1, 0)
    profile, extra = {"SCL": (6, 0), "ER": (17, 0), "VCB": (17, 128), "ER-LTP": (19, 0),
                      "LTP-VCB": (19, 128)}[mode]
    return struct.pack(">HB", profile << 11 | index << 7 | channels << 3 | (profile in (17, 19)), extra)


def encode_scalable(pcm, rate, channels, target, mode="SCL"):
    """Write a single independent layer, with one chunk and a size per packet.

    ADTS cannot signal object type 6, 17 or 20. Write an MP4 audio description
    directly. Each packet represents 1,024 instants, regardless of stereo.
    Keep the sample sizes after the audio so their offset needs no fixup.
    """
    packets = [base for base, _ in scalable_frames(pcm, channels, mode)]
    write_packet_movie(packets, rate, channels, target, mode)


def resilient_sections(bits, width):
    """Rewrite one ear's ordinary section headers for a VCB11 fixture.

    A section names a codebook and how many frequency bands use it.
    Preserve ordinary lengths, including continuations such as 31 + 18.
    Book 11 instead uses one bounded book per band. Our fixtures have
    magnitudes below 2,048, so virtual book 31 can carry the same sound.
    """
    result = []
    pos = bounded = 0
    while pos < len(bits):
        book = int(bits[pos:pos + 4], 2)
        pos += 4
        start = pos
        bands = 0
        while True:
            if pos + width > len(bits):
                raise ValueError("Truncated LTP section")
            part = int(bits[pos:pos + width], 2)
            bands += part
            pos += width
            if part < (1 << width) - 1:
                break
        if not 1 <= bands <= (14 if width == 3 else 49) or book == 12:
            raise ValueError("Unexpected LTP band map")
        if book == 11:
            result.append("11111" * bands)
            bounded += bands
        else:
            result.append(f"{book:05b}" + bits[start:pos])
    return "".join(result), bounded


def er_ltp_packets(raw, rate, channels, section_map=None):
    """Turn FAAC's independent LTP elements into type 19 frames.

    The mono or stereo configuration already names the element, so
    remove its three-bit identifier and the three end bits. With an
    independent window per ear the prediction instructions stay where
    they are. This conversion is specific to our FAAC 1.28 settings.
    """
    data = Path(raw).read_bytes()
    index = {44100: 4, 48000: 3}[rate]
    packets = []
    # FAAC reports bit positions within the original ADTS frame. The
    # ordinary recipe needs no map and emits the original section bits.
    entries = iter(section_map) if section_map is not None else None
    bounded = 0
    pos = 0
    while pos < len(data):
        header = data[pos:pos + 7]
        length = (int.from_bytes(header[3:6], "big") >> 5) & 8191
        if (len(header) < 7 or header[:2] != b"\xff\xf1" or header[2] != 192 + 4 * index or
                header[3] >> 6 != channels or header[6] & 3 or not 7 < length <= len(data) - pos):
            raise ValueError(f"Unexpected LTP transport header at byte {pos}")
        bits = "".join(f"{b:08b}" for b in data[pos + 7:pos + length])
        pos += length
        if entries is not None:
            # Work backwards so rewriting the right ear cannot move
            # any offset still needed to find the left ear.
            rows = [next(entries, None) for _ in range(channels)]
            limit = len(bits)
            for row in reversed(rows):
                if not row:
                    raise ValueError("Missing FAAC section positions")
                start, width, end = row
                start -= 56  # Remove the seven-byte ADTS header.
                end -= 56
                if width not in (3, 5) or not 0 <= start <= end <= limit:
                    raise ValueError("Invalid FAAC section positions")
                sections, count = resilient_sections(bits[start:end], width)
                bits = bits[:start] + sections + bits[end:]
                bounded += count
                limit = start
        # FAAC inserts its name in a leading fill element. Its four-bit
        # length of 15 means 14 plus the next eight bits, in bytes.
        if bits.startswith("110"):
            count = int(bits[3:7], 2)
            bits = bits[7:]
            if count == 15:
                count = 14 + int(bits[:8], 2)
                bits = bits[8:]
            bits = bits[count * 8:]
        # A shared pair would need its prediction fields moved. Refuse
        # it and any packet missing its end marker or normal padding.
        expected = "000" if channels == 1 else "001"
        end = len(bits.rstrip("0"))
        if (end < 26 or len(bits) - end > 7 or bits[end - 3:end] != "111" or
                bits[:3] != expected or (channels == 2 and bits[7] != "0")):
            raise ValueError("Expected one independent LTP element")
        body = bits[3:end - 3]
        packets.append(int(body + "0" * (-len(body) % 8), 2).to_bytes((len(body) + 7) // 8, "big"))
    if entries is not None and (next(entries, None) is not None or not bounded):
        raise ValueError("Expected one section map per channel and actual virtual books")
    if not packets:
        raise ValueError("No LTP frames to convert")
    return packets


def write_packet_movie(packets, rate, channels, target, mode):
    """Store complete packets under the selected configuration.

    The table has one entry per packet. Its 1,024-sample duration lets
    the player display the same clock for one or two recorded channels.
    """
    count = len(packets)
    duration = count * 1024
    times = struct.pack(">5I", 0, 0, 0, rate, duration)
    identity = struct.pack(">9I", 65536, 0, 0, 0, 65536, 0, 0, 0, 1 << 30)
    movie = mp4_box(b"mvhd", times + struct.pack(">IH", 65536, 256) + bytes(10) +
                    identity + bytes(24) + struct.pack(">I", 2))
    track = mp4_box(b"tkhd", struct.pack(">6I", 7, 0, 0, 1, 0, duration) +
                    bytes(12) + bytes.fromhex("01000000") + identity + bytes(8))
    clock = mp4_box(b"mdhd", times + bytes.fromhex("55c40000"))
    handler = mp4_box(b"hdlr", bytes(8) + b"soun" + bytes(12) + b"Audio\0")
    data = mp4_box(b"url ", struct.pack(">I", 1))
    refs = mp4_box(b"dinf", mp4_box(b"dref", struct.pack(">II", 0, 1) + data))
    asc = configuration(rate, channels, mode)
    payload = b"".join(packets)
    average = round(len(payload) * 8 * rate / duration)
    params = b"\x40\x15" + (1536).to_bytes(3, "big") + struct.pack(">II", 0, average)
    # Each descriptor counts the bytes inside it. Including the fourth
    # settings byte for ER Scalable increases all three lengths by one.
    decoder = bytes([4, len(params) + 2 + len(asc)]) + params + bytes([5, len(asc)]) + asc
    descriptor = mp4_box(b"esds", bytes(4) + bytes([3, 6 + len(decoder), 0, 1, 0]) + decoder + b"\x06\x01\x02")
    audio = mp4_box(b"mp4a", bytes(6) + b"\0\1" + bytes(8) +
                    struct.pack(">HHII", channels, 16, 0, rate << 16) + descriptor)
    header = mp4_box(b"ftyp", b"isom" + bytes(4) + b"isommp42")
    tables = mp4_box(b"stsd", struct.pack(">II", 0, 1) + audio)
    tables += mp4_box(b"stts", struct.pack(">4I", 0, 1, count, 1024))
    tables += mp4_box(b"stsc", struct.pack(">5I", 0, 1, 1, count, 1))
    tables += mp4_box(b"stsz", struct.pack(f">{count + 3}I", 0, 0, count, *map(len, packets)))
    tables += mp4_box(b"stco", struct.pack(">III", 0, 1, len(header) + 8))
    media = mp4_box(b"minf", mp4_box(b"smhd", bytes(8)) + refs + mp4_box(b"stbl", tables))
    body = movie + mp4_box(b"trak", track + mp4_box(b"mdia", clock + handler + media))
    target.write_bytes(header + mp4_box(b"mdat", payload) + mp4_box(b"moov", body))


def inspect_scalable(target, rate, channels, mode="SCL"):
    """Check our own single-chunk files without asking FFmpeg to decode unusual AAC profiles.

    Match the layer and layout before using the packet count as a clock.
    This structural check cannot substitute for comparing the decoded audio.
    """
    data = Path(target).read_bytes()
    config = configuration(rate, channels, mode)
    media = data.index(b"mdat")
    end = media - 4 + int.from_bytes(data[media - 4:media], "big")
    record = data.index(b"esds", end)
    pos = data.index(b"stsz", record) + 12
    count = int.from_bytes(data[pos:pos + 4], "big")
    seconds = count * 1024 / rate
    if not 19.7 < seconds < 20.3 or bytes([5, len(config)]) + config not in data[record:record + 48]:
        raise ValueError("Expected a 20-second AAC fixture with the requested configuration")
    sizes = struct.unpack_from(f">{count}I", data, pos + 4)
    if min(sizes) < 1 or max(sizes) > 1536 or sum(sizes) != end - media - 4:
        raise ValueError("AAC packet table does not match the audio")
    if mode in ("ER-LTP", "LTP-VCB"):
        # Inspect the final file. Four tag bits, an optional independent
        # pair flag and eight gain bits precede the first window.
        start = 12 + (channels == 2)
        used = 0
        pos = media + 4
        for size in sizes:
            bits = "".join(f"{b:08b}" for b in data[pos:pos + min(12, size)])
            pos += size
            if bits[start + 1:start + 3] == "10" or bits[start + 10:start + 12] != "11":
                continue
            bands = min(40, int(bits[start + 4:start + 10], 2))
            # Skip the 11-bit delay and three-bit gain index. At least
            # one band must ask for sound from a previous frame.
            first = start + 26
            if len(bits) >= first + bands and "1" in bits[first:first + bands]:
                used += 1
        if not used:
            raise ValueError("ER AAC-LTP clip never exercises prediction")
    return [rate, round(seconds, 3), round(len(data) * 8 / seconds / 1000, 1)]
