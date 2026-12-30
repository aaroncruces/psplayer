"""Prepare the AAC bit boundaries used only by scalable.prx.

The MPEG code words and band boundaries come from FFmpeg 0.8.2 aactab.c
by Oded Shimon and Maxim Gavrilov (LGPL 2.1 or later). No libavcodec
decoder is linked. A branch consumes one bit. A negative leaf tells the
PSP how many sign bits and large-value tails follow this group of lines.
"""
from pathlib import Path
import re

source = Path("src/third_party/ffmpeg-0.8.2/libavcodec/aactab.c").read_text()


def aac_numbers(name):
    """Read one numeric array from the pinned source, accepting decimal and hex.

    Reject another layout rather than generating a plausible but incomplete
    table. The short and long windows use the same boundaries at both rates.
    """
    values = source.split(" " + name + "[", 1)[1].split("{", 1)[1].split("}", 1)[0]
    return [int(value, 0) for value in re.findall(r"0x[0-9a-f]+|[0-9]+", values)]


def aac_leaf(book, index):
    """Pack the number of trailing signs and escapes into one negative leaf.

    Books 3 and 4 encode four unsigned magnitudes. Books 7–11 encode
    pairs. For book 11, (16, 2) needs two signs and one escape. Its
    index is 16 * 17 + 2 and its leaf is -(1 + 2 + 8), or -11.
    """
    signs = escapes = 0
    if book in (3, 4, 7, 8, 9, 10, 11):
        radix = 3 if book < 5 else 8 if book < 9 else 13 if book < 11 else 17
        while index:
            index, value = divmod(index, radix)
            signs += value != 0
            escapes += value == 16
    return -(1 + signs + 8 * escapes)


if __name__ == "__main__":
    roots, nodes = [], []
    for book in range(12):
        codes = aac_numbers("codes" + str(book) if book else "ff_aac_scalefactor_code")
        sizes = aac_numbers("bits" + str(book) if book else "ff_aac_scalefactor_bits")
        root = len(nodes)
        roots.append(root)
        nodes.append([None, None])
        for index, (code, width) in enumerate(zip(codes, sizes, strict=True)):
            node = root
            for shift in reversed(range(width)):
                bit = (code >> shift) & 1
                if not shift:
                    assert nodes[node][bit] is None
                    nodes[node][bit] = aac_leaf(book, index)
                else:
                    if nodes[node][bit] is None:
                        nodes[node][bit] = len(nodes)
                        nodes.append([None, None])
                    node = nodes[node][bit]
                    assert node >= 0
    assert len(nodes) < 32768 and all(None not in row for row in nodes)
    print("/* AAC tables from FFmpeg aactab.c, LGPL 2.1 or later. */")
    for name, values in [("roots", roots), ("bands", aac_numbers("swb_offset_1024_48")),
                         ("short_bands", aac_numbers("swb_offset_128_48"))]:
        print("static const unsigned short " + name + "[] = {" + ",".join(map(str, values)) + "};")
    print("static const short branches[][2] = {")
    for left, right in nodes:
        print(f"    {{{left}, {right}}},")
    print("};")
