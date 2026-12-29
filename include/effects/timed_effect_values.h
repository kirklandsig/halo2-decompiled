/* Scripts animate 32 values on the frame clock. timed_effect_get_value limits the result to 0 through 1. */

#ifndef TIMED_EFFECT_VALUES_H
#define TIMED_EFFECT_VALUES_H

#include "base_definitions.h"

/* Move from the current value to target over duration seconds. Zero seconds sets both endpoints to target.
   Ignore indices outside 0 through 31 or a missing effect state. */
void __fastcall timed_effect_value_start(long index, real target, real duration);

#endif
