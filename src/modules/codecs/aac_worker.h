/**
 * @file aac_worker.h
 * @brief Run a large AAC decoder without enlarging every playback stack.
 *
 * A software AAC module opens its library, calls aac_worker_start once,
 * then gives the returned function to the player. A null result means
 * startup failed. Close the library immediately in that case. A successful
 * start owns one thread until aac_worker_stop, including pauses.
 */
#pragma once

#include "audio/codec.h"

/**
 * @brief Lend the player a synchronous packet decoder.
 *
 * Keep decode and its input and output slots alive through stop. Only
 * the player audio worker may invoke the result, one packet at a time.
 *
 * @param decode Function that expands one packet on the private stack.
 * @param name Diagnostic thread name for this codec.
 * @param flag Diagnostic event name for this codec.
 * @return Callable packet function or NULL with no thread left.
 */
AacDecode aac_worker_start(AacDecode decode, const char *name, const char *flag);

/**
 * @brief Release the private stack after the speakers finish.
 *
 * Call once from module_stop after a successful start. No packet
 * may still be outstanding. Close the decoder after this returns.
 */
void aac_worker_stop(void);
