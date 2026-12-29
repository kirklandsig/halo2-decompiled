/* Converts numbers to the signed 24 bit fixed-point fractions that the effects of the sound processor take
   as parameters. */

#ifndef SOUND_DSP_FIXED_POINT_H
#define SOUND_DSP_FIXED_POINT_H

#include "base_definitions.h"

/* Encode a fraction as a signed 24-bit fixed-point value for the sound processor.
   Clamp the input to [-1, 1]. The endpoints encode as 0x800000 and 0x7fffff.
   A negative fraction smaller in magnitude than one step returns 0x1000000,
   so only the low 24 bits count. */
long __fastcall sound_dsp_encode_fixed24(real fraction);

#endif
