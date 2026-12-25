// port/compat/console_results/approach_after_losing_a_target.cpp: an actor that comes close to its target, and loses
// it (src/actor_behavior.cpp).

#include "../../../src/actor_behavior.cpp"
#include "check.h"
#include "one_actor.h"

static void port_test(void)
{
	s_slot slot = {};

	port_make_actor(NONE);
	port_actor.is_close_approach_enabled = true;
	port_actor.can_update_path = true;
	port_check(!actor_behavior_keep_distance_priority(0), "no approach to start");
	port_check(actor_behavior_keep_distance_evaluate(0, &slot, true) == g_actor_behavior_result_none, "the approach ends");
	actor_behavior_keep_distance_move(0, &slot);
	actor_behavior_keep_distance_control(0, &slot);
	port_check(!port_actor.aiming_mode, "the old target no longer directs the actor");
}
