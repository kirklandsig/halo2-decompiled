/* The seeds of the random numbers, the random directions, the spread around a direction and axis
   rotation for vectors. */

#ifndef RANDOM_NUMBERS_H
#define RANDOM_NUMBERS_H

#include "base_definitions.h"

union vector3f;

/* Makes the two seeds in the game state. deterministic_seed starts with a fixed number. When a map begins,
   game_options_apply replaces it with the seed in the game options. The machines of a network game share
   that initial seed. In a synchronous game, their seeds must match at every tick. The other seed comes from the time,
   the system's tick count and a random number. */
void random_initialize(void);

/* Makes a seed from the time, the system's tick count and a random number. */
dword __fastcall random_seed_generate(void);

/* Advances the seed, copies a direction from g_random_unit_vector_table into result and returns result. */
vector3f *__fastcall random_unit_vector(dword *seed, vector3f *result);

/* Rotates direction in place about a unit axis using the sine and cosine of the angle. */
void __fastcall vector3d_apply_axis_rotation(vector3f *direction, vector3f const *axis, real sine, real cosine);

/* Writes forward turned to a random side by min_angle to max_angle radians into result. Advances the
   seed for a random direction and crosses it with forward to get the rotation axis, then advances the
   seed again for the angle. If that cross product cannot be normalized, copies forward without drawing
   an angle. */
void __fastcall random_vector_in_cone(
	dword *seed, vector3f const *forward, real min_angle, real max_angle, vector3f *result);

#endif
