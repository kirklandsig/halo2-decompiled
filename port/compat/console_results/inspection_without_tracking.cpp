// port/compat/console_results/inspection_without_tracking.cpp: an actor that inspects a place, whose target has no
// tracking record any more when its controls run (src/actor_behavior_inspect.cpp).

#include "../../../src/actor_behavior_inspect.cpp"
#include "check.h"
#include "one_actor.h"

static void port_test(void)
{
	s_slot slot = {};

	port_make_actor(0);
	actor_behavior_inspect_tick(0, &slot);
	actor_behavior_inspect_check_position_look(0, &slot);
	port_check(actor_behavior_inspect_evaluate(0, &slot, true) == NONE && !port_actor.wants_weapon_raised,
		"inspection ends without aiming");
}
