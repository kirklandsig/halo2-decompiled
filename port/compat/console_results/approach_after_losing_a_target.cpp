// Checks that an actor without a target cannot start or continue a close approach and does not start aiming.
// The movement step is called too. It only has to return: its result is not checked.

#include "../../../src/ai/behaviors/actor_behavior.cpp"
#include "check.h"
#include "one_actor.h"

static void port_test(void)
{
	s_slot slot = {};

	port_make_actor(NONE);
	port_actor.is_close_approach_enabled = true;
	port_actor.can_update_path = true;
	port_check(!actor_behavior_close_approach_priority(0), "no approach to start");
	port_check(actor_behavior_close_approach_evaluate(0, &slot, true) == g_actor_behavior_result_none,
		"the approach ends");
	actor_behavior_close_approach_move(0, &slot);
	actor_behavior_close_approach_control(0, &slot);
	port_check(!port_actor.aiming_mode, "the old target no longer directs the actor");
}
