// port/compat/console_results/first_shot_delay.cpp: how many ticks an actor waits before its first shot
// (src/actor_firing_patterns.cpp). The console's linker hands the difficulty's factor back in a register of SSE, so the
// product with it is rounded before it is multiplied by the tick rate (port/compat/float_returns.txt).

#include "../../../src/actor_firing_patterns.cpp"
#include <string.h>
#include "check.h"

s_record_pool *g_actors;
s_random_globals *g_random_seeds;
s_current_game *g_current_game;
s_game_time_globals *g_game_time_globals;

/* a delay that runs from a number to the same one, and the factor of each row below */
static real port_factor;
real random_real_between(dword *, char const *, long, real lower, real) { return lower; }
real game_lookup_difficulty_modifier(short, short) { return port_factor; }

static void port_test(void)
{
	/* a delay in seconds, the factor, and the console's ticks. Rounded once, at the end, each comes out one tick away. */
	static struct { unsigned long seconds, factor; short ticks; } const delays[] =
	{
		{ 0x41645078, 0x3ec722d1, 166 },
		{ 0x4063c814, 0x401925dc, 256 },
		{ 0x4114020d, 0x3f83aed6, 286 },
		{ 0x403b4434, 0x3fc13533, 133 },
		{ 0x4159e320, 0x3f682a07, 370 },
		{ 0x40c41ed7, 0x4003c015, 378 }
	};
	static byte actor[sizeof(s_actor_view)], random[sizeof(s_random_globals)], game[sizeof(s_current_game)];
	static s_record_pool actors;
	static s_game_time_globals time;
	int wrong = 0;

	actors.data = actor;
	g_actors = &actors;
	g_random_seeds = (s_random_globals *)random;
	g_current_game = (s_current_game *)game;
	g_game_time_globals = &time;
	time.ticks_per_second = 30;
	for (int i = 0; i < 6; i++)
	{
		s_combat_delay delay;

		memcpy(&delay.delay_lower, &delays[i].seconds, 4);
		delay.delay_upper = delay.delay_lower;
		memcpy(&port_factor, &delays[i].factor, 4);
		actor_start_initial_fire_delay(0, &delay);
		wrong += ((s_actor_view *)actor)->firing_state_ticks != delays[i].ticks;
	}
	printf("%d of 6 delays otherwise than the console's\n", wrong);
	port_check(!wrong, "the ticks before an actor's first shot");
}
