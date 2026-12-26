// port/compat/console_results/fallen_body_at_rest.cpp: a fallen biped becomes a ragdoll once it lies on the ground and is
// slow (src/biped_lunge_and_ragdoll.cpp). Both are counts of ticks, and the console's build asks of each as of a bool,
// whether it is 0. A compiler that takes their lowest bits for the answer, or joins the two counts bit by bit, lets the
// body lie as it fell for some ticks more.
// @only -O2: without optimisation clang takes the lowest bit.

#include "../../../src/biped_lunge_and_ragdoll.cpp"
#include "check.h"

s_game_time_globals *g_game_time_globals;

static bool port_can_start(int grounded, int slow)
{
	static s_biped_ragdoll_state state;

	state.is_on_static_ground = 1;
	state.grounded_ticks = (byte)grounded;
	state.slow_ticks = (byte)slow;
	return biped_ragdoll_can_start(&state);
}

static void port_test(void)
{
	static s_game_time_globals time;
	int wrong = 0;

	g_game_time_globals = &time;
	time.ticks_per_second = 30;
	for (int grounded = 0; grounded <= 30; grounded++)
		for (int slow = 0; slow <= 30; slow++)
			wrong += port_can_start(grounded, slow) != (grounded && slow);
	printf("%d of 961 pairs of counts otherwise than on the console\n", wrong);
	port_check(!wrong, "a body on the ground and slow is at rest");
}
