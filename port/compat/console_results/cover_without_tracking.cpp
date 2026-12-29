// Checks that an actor in cover requests that its weapon be lowered and uses the aim-while-moving mode
// when its target has no tracking record.

#include "../../../src/ai/behaviors/actor_behavior_cover_regroup.cpp"
#include "check.h"
#include "one_actor.h"

static void port_test(void)
{
	port_make_actor(0);
	actor_behavior_cover_regroup_control(0, NULL, NULL);
	port_check(port_actor.wants_weapon_lowered && port_actor.aiming_mode == _actor_aim_while_moving,
		"no sight record to aim by");
}
