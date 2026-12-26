/* The clock of the game, which turns the real time of each frame into whole ticks and can run slower or
   faster, and the random numbers: the seeds, the random directions and the spread around a direction. */

#ifndef GAME_TIME_H
#define GAME_TIME_H

#include "base_definitions.h"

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
