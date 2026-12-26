/* Starts the movement of one of the 32 timed effect values that scripts animate. */

#ifndef TIMED_EFFECT_VALUES_H
#define TIMED_EFFECT_VALUES_H

#include "base_definitions.h"

/* Moves a timed value from where it is now to a new value over duration seconds. */
void __fastcall timed_effect_value_start(long index, real target, real duration);

#endif
