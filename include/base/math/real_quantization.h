/* Turns numbers in a known range into small integers and back. */

#ifndef REAL_QUANTIZATION_H
#define REAL_QUANTIZATION_H

#include "base_definitions.h"

struct real_bounds;

/* Encodes a value in [lo, hi] as a byte, 0 at lo and 255 at hi, without rounding it up.
   A range of 0.0001 or less gives zero. */
byte __fastcall real_pack_byte_rounded_down(real lo, real hi, real value);

/* Turns three numbers into three integer codes and writes them to out. Each number is clamped to its own
   range first. bits is the width of a code. The function divides each range into 2^bits - 1 steps and
   counts steps from the low bound. The processor's current rounding mode picks the integer code.
   The width of a step is rounded too, so even the high bound can give a code other than 2^bits - 1. */
void __fastcall real3_quantize_in_bounds(real const *in, real_bounds const *ranges, long bits, long *out);

/* Decodes three integer codes and writes three real numbers to out.
   Each code has its own pair of bounds. Zero gives the low bound exactly.
   The largest code of the given bit width and any larger code give the high bound exactly. */
void __fastcall real3_dequantize_in_bounds(real_bounds const *ranges, long bits, real *out, long const *in);

#endif
