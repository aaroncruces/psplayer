/**
 * @file scalable.h
 * @brief Prepare AAC Scalable and ER AAC-LC songs for Sony's AAC decoder.
 *
 * The matching build of aac.c selects the entry point. After the M4A
 * reader checks the profile, lend one complete compressed packet
 * and a separate AAC_PACKET_BYTES destination to the selected adapter.
 * Give the firmware just the returned bytes. Zero means stop the song,
 * even if the last packet in the destination played successfully.
 * Both buffers belong to the module and can be reused after each call.
 */
#pragma once
#include "audio/audio_format.h"

/**
 * @brief Repack one base layer without decoding the audio on the CPU.
 *
 * A stereo packet shares one window description. The PSP needs that
 * description inside a channel pair and three extra flags per channel.
 * Pass the channel count from the checked track, never the output count
 * from the speakers. A mono song has just one channel in this packet.
 *
 * @param source Borrowed complete packet, without an ADTS header.
 * @param bytes Number of available source bytes, at most AAC_PACKET_BYTES.
 * @param channels One or two, fixed for the track.
 * @param resilient Pass one for ER Scalable (type 20) or zero for type 6.
 *        Type 20 places the right ear's flags after the left ear's sound.
 * @param output Separate writable row of AAC_PACKET_BYTES, owned by the caller.
 * @return Prepared byte count, or zero for malformed or unsupported data.
 */
unsigned int scalable_packet(const unsigned char *source, unsigned int bytes,
                             unsigned int channels, int resilient, unsigned char *output);

/**
 * @brief Lend an ER AAC-LC packet to the adapter in er_lc.prx.
 *
 * Pass the profile from the file for every packet. Row 76 uses five-bit
 * book numbers while row 77 uses four. Guessing the layout could shift
 * every sound value. A zero result means the worker must stop this song.
 *
 * @param source Complete compressed packet owned by the caller.
 * @param bytes Available bytes, up to AAC_PACKET_BYTES.
 * @param channels One or two from the MP4 audio configuration.
 * @param profile AUDIO_AAC_ER_LC or AUDIO_AAC_ER_VCB from the reader.
 * @param output Separate writable module row of AAC_PACKET_BYTES.
 * @return Bytes ready for Sony's decoder, zero for invalid data or unsupported tools.
 */
unsigned int er_lc_packet(const unsigned char *source, unsigned int bytes,
                          unsigned int channels, AudioFormat profile, unsigned char *output);
