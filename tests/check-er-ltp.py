"""Check the ER AAC-LTP fixture writer without a music collection.

Run with NumPy from the project root. A silent mono packet makes the
bit count easy to check by hand. The final album must also contain
actual prediction, so that same silent packet cannot pass album review.
"""
from pathlib import Path
import runpy
import tempfile

encoder = runpy.run_path("tests/fixtures/scalable_encoder.py")
config = encoder["configuration"]
convert = encoder["er_ltp_packets"]
assert config(44100, 2, "ER-LTP") == bytes.fromhex("9a1100")
assert config(48000, 1, "ER-LTP") == bytes.fromhex("998900")
assert config(44100, 2, "ER") == bytes.fromhex("8a1100")

with tempfile.TemporaryDirectory() as directory:
    source = Path(directory) / "mono.aac"
    # Four tag, eight gain, eleven long-window and three disabled tool
    # bits give 26 zeros. The ordinary frame adds ID 000 and END 111.
    header = bytes.fromhex("fff1d040017ffc")
    packet = header + bytes.fromhex("00000007")
    source.write_bytes(packet * 2)
    assert convert(source, 44100, 1) == [bytes(4), bytes(4)]
    for broken in (b"", packet[:-1], header + bytes(4), packet + packet[:2]):
        source.write_bytes(broken)
        try:
            convert(source, 44100, 1)
        except ValueError:
            continue
        raise AssertionError("Invalid LTP packet accepted")
    source.write_bytes(packet)
    for rate, channels in [(48000, 1), (44100, 2)]:
        try:
            convert(source, rate, channels)
        except ValueError:
            continue
        raise AssertionError("Wrong rate or channel layout accepted")
    target = Path(directory) / "silent.m4a"
    encoder["write_packet_movie"]([bytes(4)] * 863, 44100, 1, target, "ER-LTP")
    try:
        encoder["inspect_scalable"](target, 44100, 1, "ER-LTP")
    except ValueError as error:
        assert "never exercises prediction" in str(error)
    else:
        raise AssertionError("A silent file cannot exercise prediction")
print("PASS ER AAC-LTP framing, profile, truncation, rate, channels and prediction checks")

# Two bands originally share book 11. Each becomes a five-bit book
# 31 with an implicit length of one. An ordinary section after them
# keeps its three-bit length and needs just one extra leading zero.
sections = encoder["resilient_sections"]
assert config(44100, 2, "LTP-VCB") == bytes.fromhex("9a1180")
assert sections("1011010" + "0010001", 3) == ("11111" * 2 + "00010001", 2)
assert sections("10111111110010", 5) == ("11111" * 49, 49)
for invalid in ("1011", "110000001", "101100000", "101111111"):
    try:
        sections(invalid, 5)
    except ValueError:
        continue
    raise AssertionError("Invalid section accepted")

# A mono frame with zero bands cannot demonstrate a virtual book.
# A missing or shifted map must also stop the album builder.
with tempfile.TemporaryDirectory() as directory:
    source = Path(directory) / "plain.aac"
    source.write_bytes(packet)
    for rows in ([], [(50, 5, 51)], [(82, 5, 92)], [(82, 4, 82)], [(82, 5, 82)]):
        try:
            convert(source, 44100, 1, rows)
        except ValueError:
            continue
        raise AssertionError("Unusable section map accepted")
print("PASS ER AAC-LTP resilient sections, long and short lengths and map rejection")
