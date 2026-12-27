/* Turns numbers in a known range into small integers and back. */

#ifndef REAL_QUANTIZATION_H
#define REAL_QUANTIZATION_H

#include "base_definitions.h"

struct real_bounds;

/* Encode a value in [lo, hi] without rounding it up. A range of 0.0001 or less gives zero. */
byte __fastcall real_pack_byte_rounded_down(real lo, real hi, real value);

/* Turns three numbers into three integer codes, which go to out. Each number is clamped to its own range first.
   bits is the width of a code, so the low bound gives zero and the high bound 2^bits - 1. Numbers between two
   codes follow the processor's current rounding mode. */
void __fastcall real3_quantize_in_bounds(real const *in, real_bounds const *ranges, long bits, long *out);

/* Decodes the three integer codes in in and writes three real numbers to out.
   Supply three consecutive low and high pairs. Zero gives the low bound exactly.
   The largest code of the given bit width and any larger code give the high bound exactly. */
void __fastcall real3_dequantize_in_bounds(real const *ranges, long bits, real *out, long const *in);

#endif
