/* The clock of the game, which turns the real time of each frame into whole ticks and can run slower or
   faster, and the random numbers: the seeds, the random directions and the spread around a direction. */

#ifndef GAME_TIME_AND_RANDOM_H
#define GAME_TIME_AND_RANDOM_H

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

void game_time_globals_allocate(void);

/* Starts the clock for a new map, at tick 0 and the normal speed. */
void game_time_globals_initialize(void);

void game_time_stop(void);

/* Converts the entire tick count at the current tick rate, even while paused.
   Returns 0 if the clock is absent or inactive. */
real __fastcall game_time_get_seconds(void);

/* Returns the stored tick count even after the clock stops. */
long __fastcall game_time_clock_tick_count(void);

/* Converts real seconds to game seconds and whole ticks due. Normally the fractional tick carries
   over. When a limit sets the tick count, elapsed covers only those ticks and the fraction is lost.
   Either output may be null. A pause advances speed changes but clears the fraction and yields zero time. */
void __fastcall game_time_compute_frame_ticks(real seconds, real *elapsed, long *ticks_due);

/* Returns true when the game clock is active and paused. */
long __fastcall game_time_is_paused(void);

/* Blends from initial_speed to speed over duration real seconds, clamping both rates to 0.2 through 5 times
   normal speed. A nonpositive duration applies the target immediately without cancelling a timed
   change already in progress, which sets the speed again next frame. */
void __fastcall game_time_clock_blend_rates(real initial_speed, real speed, real duration);

#endif
