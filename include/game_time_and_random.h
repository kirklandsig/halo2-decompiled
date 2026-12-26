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

/* Picks a random direction from g_random_unit_vector_table and moves the seed on. */
vector3f *__fastcall random_unit_vector(dword *seed, vector3f *result);

void __fastcall vector3d_apply_axis_rotation(vector3f *direction, vector3f const *axis, real sine, real cosine);

/* Turns forward by a random angle between min_angle and max_angle, in radians, to a random side. */
void __fastcall random_vector_in_cone(
	dword *seed, vector3f const *forward, real min_angle, real max_angle, vector3f *result);

void game_time_globals_allocate(void);

/* Starts the clock for a new map, at tick 0 and the normal speed. */
void game_time_globals_initialize(void);

void game_time_stop(void);

/* Returns the game time in seconds, or 0 when the clock does not run. */
real __fastcall game_time_get_seconds(void);

long __fastcall game_time_clock_tick_count(void);

/* Advances timed speed changes even while paused. */
void __fastcall game_time_compute_frame_ticks(real seconds, real *elapsed, long *ticks_due);

/* Returns true when the game clock is active and paused. */
long __fastcall game_time_is_paused(void);

/* Changes the speed of the game evenly from initial_speed to speed, over duration seconds of real time. */
void __fastcall game_time_clock_blend_rates(real initial_speed, real speed, real duration);

#endif
