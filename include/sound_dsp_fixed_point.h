/* Converts numbers to the signed 24 bit fixed-point fractions that the effects of the sound processor take
   as parameters. */

#ifndef SOUND_DSP_FIXED_POINT_H
#define SOUND_DSP_FIXED_POINT_H

#include "base_definitions.h"

long __fastcall sound_dsp_encode_fixed24(real fraction);

#endif
