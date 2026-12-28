// @flags /O2 /arch:SSE /Gr
/* The game clock turns the real time of each frame into whole ticks and can run slower or faster.
   Start at game_time_compute_frame_ticks. */

#include "base_definitions.h"
#include "globals.h"
#include "game_loop.h"
#include "game_time.h"
#include "game_state_memory.h"
#include <xtl.h>
#include <time.h>
#include <string.h>
#include "cutscene_state.h"
#include "x87_round.h"

enum
{
	k_local_tick_limit_seconds = 5,
	k_queue_difference_limit = 7,
	k_queued_ticks_to_keep = 1
};

#define k_minimum_game_speed 0.01f
#define k_minimum_blend_speed 0.2f
#define k_maximum_game_speed 5.0f
#define k_normal_game_speed 1.0f
#define k_frame_ticks_at_normal_speed 2.0f

// Reserves and clears the clock in game state memory.
// @retail 0x146550
void game_time_globals_allocate(void)
{
	s_game_time_globals *globals = (s_game_time_globals *)game_state_reserve_block(
		"game time", "game time", sizeof(s_game_time_globals));

	g_game_time_globals = globals;
	memset(globals, 0, sizeof(s_game_time_globals));
}

// Starts the clock for a new map, at tick 0 and the normal speed.
// @retail 0x1465b0
void game_time_globals_initialize(void)
{
	s_game_time_globals *globals = g_game_time_globals;

	memset(globals, 0, sizeof(s_game_time_globals));
	short ticks = g_current_game->ticks_per_second;
	globals->ticks_per_second = ticks;
	globals->seconds_per_tick = 1.0f / (real)ticks;
	globals->scale = k_normal_game_speed;
	globals->active = true;
}

// Marks the clock inactive without clearing its tick count.
// @retail 0x146610
void game_time_stop(void)
{
	s_game_time_globals *globals = g_game_time_globals;

	if (globals && globals->active)
	{
		globals->active = false;
	}
}

// Returns the game time in seconds, or zero when the clock is inactive. Uses the current tick rate for the
// entire tick count, even while paused.
// @retail 0x146630
real game_time_get_seconds(void)
{
	s_game_time_globals *globals = g_game_time_globals;

	if (globals && globals->active)
	{
		return (real)globals->game_time * globals->seconds_per_tick;
	}
	return 0.0f;
}

// Returns the stored tick count even after the clock stops.
// @retail 0x146650
long game_time_clock_tick_count(void)
{
	return g_game_time_globals->game_time;
}

/* Returns the ticks in a second of game time at a speed, to the nearest whole number. */
static inline long game_time_speed_to_ticks(s_current_game *options, real speed)
{
	real ticks = (real)options->ticks_per_second / speed;
	// The x87 conversion writes the rounded count to a stack slot.
	volatile long result;

	__asm
	{
		fld ticks
		fistp result
	}
	return result;
}

/* Sets the speed of the game, at least 0.01. The number of ticks in a real second stays the same; at a higher
   speed each tick is longer, so that a second of game time has fewer of them. */
static __forceinline void game_time_apply_speed(real speed)
{
	s_current_game *options = g_current_game;
	real rate = (speed > k_minimum_game_speed) ? speed : k_minimum_game_speed;
	long ticks = game_time_speed_to_ticks(options, rate);
	s_game_time_globals *globals = g_game_time_globals;

	globals->seconds_per_tick = 1.0f / (real)ticks;
	globals->ticks_per_second = (short)ticks;
	globals->scale = (real)options->ticks_per_second / (real)ticks;
}

/* Returns the number of ticks the simulation allows now. Sets the output to true when the count
   comes from the client's queue of updates sent by another machine. */
long simulation_get_available_ticks(bool *ticks_from_queue);
PRIVATE void game_time_set_speed_internal(real speed);

// Writes the scaled frame time in seconds to elapsed and the whole tick count to ticks_due.
// Advances timed speed changes even while paused. Normally the fractional tick carries over.
// When a cap cuts the count or the entire network queue is due, elapsed covers just the ticks due
// and the fraction is discarded. Either output may be NULL.
// @retail 0x146660
void game_time_compute_frame_ticks(real seconds, real *elapsed, long *ticks_due)
{
	s_game_time_globals *globals = g_game_time_globals;
	s_current_game *game = g_current_game;
	long ticks = 0;
	real elapsed_seconds = 0.0f;
	real leftover = 0.0f;

	// The clock reads the is_running byte as a bool in both tests to match the original's code.
	if (game && *(bool *)&game->is_running)
	{
		// Advance a speed change in real time, even during a pause.
		if (globals->speed_duration > 0.0f)
		{
			globals->speed_timer += seconds;
			if (globals->speed_duration > globals->speed_timer)
			{
				real fraction = globals->speed_timer / globals->speed_duration;

				game_time_set_speed_internal((1.0f - fraction) * globals->speed_initial + globals->speed_final * fraction);
			}
			else
			{
				game_time_set_speed_internal(globals->speed_final);
				globals->speed_duration = 0.0f;
			}
		}

		if (*(bool *)&game->is_running && !globals->is_paused && globals->scale > 0.0f)
		{
			bool ticks_from_queue = false;
			bool in_cutscene = false;
			long maximum_ticks;
			real ticks_elapsed;

			if (g_cutscene_globals && g_cutscene_globals->is_playing)
			{
				in_cutscene = true;
			}
			long mode = game->simulation_mode;
			bool networked = false;
			if (mode >= k_first_network_simulation_mode && mode <= k_last_network_simulation_mode)
			{
				networked = true;
			}

			/* Find the most ticks that this frame may run. A local game allows five seconds of ticks. A networked
			   game allows what the simulation has available. Cutscenes obey this limit too. */
			if (!networked)
			{
				maximum_ticks = globals->ticks_per_second * k_local_tick_limit_seconds;
			}
			else
			{
				maximum_ticks = simulation_get_available_ticks(&ticks_from_queue);
				globals = g_game_time_globals;
			}

			/* Ordinary frames also have a cap of 2 ticks, rising with speed to at most 10. */
			if (!ticks_from_queue && !in_cutscene)
			{
				real scale = globals->scale < k_normal_game_speed ? k_normal_game_speed :
					(globals->scale > k_maximum_game_speed ? k_maximum_game_speed : globals->scale);
				long limit_ticks = real_to_long(scale * k_frame_ticks_at_normal_speed);

				if (maximum_ticks > limit_ticks)
				{
					maximum_ticks = limit_ticks;
				}
			}

			// Include any fraction left from the last frame before taking whole ticks.
			elapsed_seconds = globals->scale * seconds;
			ticks_elapsed = (real)globals->ticks_per_second * elapsed_seconds + globals->leftover_ticks;
			long candidate_ticks = real_truncate(ticks_elapsed);

			/* The first two comparisons allow zero to seven updates to remain in the queue.
			   The last two narrow that range to exactly one. Otherwise run every available update.
			   The repeated tests and assignments match the original's code. */
			bool use_maximum_ticks = true;
			if (ticks_from_queue)
			{
				if (candidate_ticks <= maximum_ticks && candidate_ticks + (long)k_queue_difference_limit >= maximum_ticks &&
					candidate_ticks + k_queued_ticks_to_keep >= maximum_ticks &&
					candidate_ticks + k_queued_ticks_to_keep <= maximum_ticks)
				{
					ticks = candidate_ticks;
					use_maximum_ticks = false;
				}
			}
			else if (candidate_ticks <= maximum_ticks)
			{
				ticks = candidate_ticks;
				use_maximum_ticks = false;
			}

			// When the limit decides the count, report only the time covered by those ticks.
			if (use_maximum_ticks)
			{
				elapsed_seconds = (real)maximum_ticks * globals->seconds_per_tick;
				ticks = maximum_ticks;
			}
			else
			{
				leftover = ticks_elapsed - (real)candidate_ticks;
			}
		}
	}

	// A paused frame also clears the saved fraction.
	globals->leftover_ticks = leftover;
	if (elapsed)
	{
		*elapsed = elapsed_seconds;
	}
	if (ticks_due)
	{
		*ticks_due = ticks;
	}
}

// Returns true when the game clock is active and paused.
// @retail 0x146840
long game_time_is_paused(void)
{
	s_game_time_globals *globals = g_game_time_globals;

	if (globals->active && globals->is_paused)
	{
		return true;
	}
	return false;
}

// Blends the requested speed evenly from initial_speed to speed over duration seconds of real time. Both
// are kept between 0.2 and 5. Without a duration the speed changes at once, but a timed change that still
// runs is not stopped and sets the speed again at the next frame.
// @retail 0x146860
void game_time_clock_blend_rates(real initial_speed, real speed, real duration)
{
	if (initial_speed < k_minimum_blend_speed)
	{
		initial_speed = k_minimum_blend_speed;
	}
	else if (initial_speed > k_maximum_game_speed)
	{
		initial_speed = k_maximum_game_speed;
	}

	if (speed < k_minimum_blend_speed)
	{
		speed = k_minimum_blend_speed;
	}
	else if (speed > k_maximum_game_speed)
	{
		speed = k_maximum_game_speed;
	}

	if (duration > 0.0f)
	{
		s_game_time_globals *globals = g_game_time_globals;

		globals->speed_final = speed;
		globals->speed_timer = 0.0f;
		globals->speed_duration = duration;
		globals->speed_initial = initial_speed;
		game_time_apply_speed(initial_speed);
	}
	else
	{
		game_time_apply_speed(speed);
	}
}

// Applies one step of a timed speed change.
// @retail 0x146980
PRIVATE void game_time_set_speed_internal(real speed)
{
	game_time_apply_speed(speed);
}
