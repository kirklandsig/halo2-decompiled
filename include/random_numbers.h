/* The seeds of the random numbers, the random directions and the spread around a direction. */

#ifndef RANDOM_NUMBERS_H
#define RANDOM_NUMBERS_H

#include "base_definitions.h"

union vector3f;

/* Makes the two seeds in the game state. deterministic_seed always starts with the same number, as the
   machines of a network game must draw the same numbers from it at every tick. */
void random_initialize(void);

/* Makes a seed from the time, the system's tick count and a random number. */
dword __fastcall random_seed_generate(void);

/* Advances the seed, copies a direction from g_random_unit_vector_table into result and returns result. */
vector3f *__fastcall random_unit_vector(dword *seed, vector3f *result);

/* Rotates direction in place about a unit axis using the sine and cosine of the angle. */
void __fastcall vector3d_apply_axis_rotation(vector3f *direction, vector3f const *axis, real sine, real cosine);

/* Turns forward to a random side by min_angle to max_angle radians. Advances the seed for the direction
   and again for the angle. If the cross product cannot be normalized, copies forward without drawing an angle. */
void __fastcall random_vector_in_cone(
	dword *seed, vector3f const *forward, real min_angle, real max_angle, vector3f *result);

#endif
