// Checks that an actor ends its inspection without requesting that its weapon be raised
// when its target has no tracking record.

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
