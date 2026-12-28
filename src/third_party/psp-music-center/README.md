# Reading RNB_PSP’s FFmpeg adapter

Start with [ffmpeg.c](src/decoders/ffmpeg.c#L11). This is the original
PSP Music Center source. Thank you to **RNB_PSP** for the player and
the PSP port. The files here are an excerpt for comparison. The YAPMP
build excludes this directory.

| What happens when you play a song | PSP Music Center | YAPMP |
| --- | --- | --- |
| Choose a decoder | [Try Sony's decoders, then FFmpeg](src/decoders/audio_dec.cpp#L31) | [Choose the route for the file](../../audio/decoder.c#L310) |
| Open the stream | [Find and open the decoder](src/decoders/ffmpeg.c#L35) | [Open the local file and decoder](../../codecs/ffmpeg.c#L123) |
| Read the next packet | [Player callback](src/player.cpp#L39) | [Shared module](../../codecs/ffmpeg.c#L68) |
| Decode samples | [ffmpegAdec_decode](src/decoders/ffmpeg.c#L11) | [ffmpeg_next](../../codecs/ffmpeg.c#L61) |

For example, imagine the decoder consumes 300 bytes of a 768-byte
packet. At [lines 26–27](src/decoders/ffmpeg.c#L26), RNB_PSP moves
the packet's data pointer forward 300 bytes and reduces its size to
468. If decoding fails, the earlier branch clears the remaining size
and reports an error. YAPMP keeps the original packet address for
cleanup and advances a separate offset. Both call FFmpeg's
`avcodec_decode_audio3` to turn the compressed data into sound.

## Source and credits

The [original README](README) and [credits](CREDITS) came from
`pmc/trunk/` in the [Google Code archive](https://storage.googleapis.com/google-code-archive-source/v2/code.google.com/pmc/source-archive.zip).
The [project metadata](https://storage.googleapis.com/google-code-archive/v2/code.google.com/pmc/project.json)
lists GPLv2. See [COPYING](COPYING). The [checksums](SHA256SUMS)
cover the original files, including the C and C++ sources. Run
`sha256sum -c SHA256SUMS` from this directory to check them.

The separate [MIPS byte-order routines](../ffmpeg-0.8.2/libavutil/mips/bswap.h#L33)
are the part of RNB_PSP’s port compiled into YAPMP. They carry their
own LGPL notice.
