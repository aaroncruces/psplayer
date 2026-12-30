"""Find out whether a decoder reacts to an AAC-SSR gain change.

Run this script from the project root to create six tiny synthetic signals in
tmp/ssr. No song is needed. Give the existing silent he_aac.c probe cases.bin
and pass its report.bin back to this script. The first three packets are
controls. Only packet four and later tell the decoder to adjust the second
of four frequency ranges. A successful call alone cannot prove correctness.
"""
from pathlib import Path
import struct
import sys


def ssr_packet(rate, number, profile=3, gain=True):
    """Build one mono packet with the same spectral values in each trial.

    Packet numbers start at zero. Type 2 gives the ordinary LC control.
    Type 3 selects Scalable Sample Rate. By keeping the first three raw
    packets identical we can tell a refusal at setup from one that begins
    exactly where the gain instructions appear.
    """
    if rate not in (44100, 48000) or profile not in (2, 3) or (profile == 2 and gain):
        raise ValueError("Use 44.1 or 48 kHz and enable gain only on SSR")
    # One mono element, instance zero, global scale 192. A long sine
    # window describes 28 scale-factor bands with prediction turned off.
    start = "0000000" + "11000000" + "0000" + "011100" + "0"
    # Each section gives a four-bit codebook and five-bit band count.
    # Books 1, 0 and 1 put energy at both ends of these 28 bands.
    # The middle 26 need no values. The two active bands keep the
    # same scale (two zero codes). Disable pulses and temporal shaping.
    sections = "000100001" + "000011010" + "000100001" + "00" + "00"
    # Present, highest affected band 1, one change, level 5 at slot 16.
    # The other trials use one zero bit to leave the whole tool off.
    adjust = "1" + "01" + "001" + "0101" + "10000" if gain and number >= 3 else "0"
    # Book 1 describes four values per code. One group fills band 0
    # and seven fill band 27 (lines 264 through 291 at either rate).
    # Alternate the sign of the upper component. End with element 7.
    spectrum = "10000" + ("10001" if number % 2 else "10000") + "000000"
    bits = start + sections + adjust + spectrum + "111"
    size = (len(bits) + 7) // 8  # Pad the last partial byte on the right.
    payload = int(bits.ljust(size * 8, "0"), 2).to_bytes(size, "big")
    # The seven-byte ADTS header stores the profile minus one, a rate
    # index, mono and a length including the header. All rows are short
    # enough that the top two length bits are zero. One block, no CRC.
    config = ((profile - 1) << 6) | ((4 if rate == 44100 else 3) << 2)
    total = size + 7
    return bytes([255, 241, config, 64, total >> 3, ((total & 7) << 5) | 31, 252]) + payload


if __name__ == "__main__":
    root = Path("tmp/ssr")
    root.mkdir(parents=True, exist_ok=True)
    if len(sys.argv) == 1:
        cases = bytearray()
        for rate in (44100, 48000):
            for profile, gain in [(2, False), (3, False), (3, True)]:
                # Each probe row reserves 1,600 bytes for one ADTS packet.
                # Keep unpadded copies for desktop decoder comparisons.
                signal = bytearray()
                for number in range(16):
                    packet = ssr_packet(rate, number, profile, gain)
                    signal.extend(packet)
                    cases.extend(packet.ljust(1600, b"\0"))
                (root / f"{rate}-type{profile}-gain{int(gain)}.aac").write_bytes(signal)
        (root / "cases.bin").write_bytes(cases)
    else:
        report = Path(sys.argv[1]).read_bytes()
        # The firmware probe writes five 32-bit fields and an 8 KiB
        # output bank per trial. Ignore the half-clock experiments.
        if len(report) != 34 * 8212:
            raise SystemExit("Incomplete AAC probe report")
        for first in (0, 17):
            for index, label in [(0, "LC"), (5, "SSR plain"), (13, "SSR gain"), (14, "SSR ADTS")]:
                offset = (first + index) * 8212
                hz, flags, step, status, size = struct.unpack_from("<5I", report, offset)
                # The probe prefills output with 0x55. Untouched memory
                # and a zero count cannot establish that we got sound.
                block = report[offset + 20:offset + 4116]
                wrote = size > 0 and block != b"\x55" * len(block)
                print(hz, label, f"stage {step}, status {status:#x}, output {wrote}")
