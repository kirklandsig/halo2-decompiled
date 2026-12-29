// Check the delay before an actor's first shot. The console returns the difficulty factor in an SSE register
// and rounds the adjusted delay in seconds before multiplying by the tick rate (port/compat/float_returns.txt).

#include "../../../src/ai/actor_firing_patterns.cpp"
#include <string.h>
#include "check.h"
#include "one_actor.h"

s_random_globals *g_random_seeds;
s_current_game *g_current_game;
s_game_time_globals *g_game_time_globals;

/* Stand-ins for two functions of the game. The random draw gives the lower end of its range, which each row of
   the test also uses as the upper end. The difficulty lookup gives port_factor, the factor of the current row. */
static real port_factor;
real random_real_between(dword *, char const *, long, real lower, real) { return lower; }
real game_lookup_difficulty_modifier(short, short) { return port_factor; }

static void port_test(void)
{
	/* Each row holds seconds, difficulty factor and expected ticks. Rounding only at the end
	   changes every result by one tick. */
	static struct { unsigned long seconds, factor; short ticks; } const delays[] =
	{
		{ 0x41645078, 0x3ec722d1, 166 },
		{ 0x4063c814, 0x401925dc, 256 },
		{ 0x4114020d, 0x3f83aed6, 286 },
		{ 0x403b4434, 0x3fc13533, 133 },
		{ 0x4159e320, 0x3f682a07, 370 },
		{ 0x40c41ed7, 0x4003c015, 378 }
	};
	static s_random_globals random;
	static s_current_game game;
	static s_game_time_globals time;
	int const rows = NUMBEROF(delays);
	int wrong = 0;

	port_make_actor(NONE);
	g_random_seeds = &random;
	g_current_game = &game;
	g_game_time_globals = &time;
	time.ticks_per_second = 30;
	for (int i = 0; i < rows; i++)
	{
		s_character_weapon_settings delay;

		memcpy(&delay.initial_fire_delay_lower, &delays[i].seconds, sizeof(delay.initial_fire_delay_lower));
		delay.initial_fire_delay_upper = delay.initial_fire_delay_lower;
		memcpy(&port_factor, &delays[i].factor, sizeof(port_factor));
		actor_start_initial_fire_delay(0, &delay);
		wrong += port_actor.firing_state_ticks != delays[i].ticks;
	}
	printf("%d of %d delays otherwise than the console's\n", wrong, rows);
	port_check(!wrong, "the ticks before an actor's first shot");
}
