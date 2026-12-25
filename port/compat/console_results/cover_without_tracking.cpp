// port/compat/console_results/cover_without_tracking.cpp: an actor in cover whose target is there and has no tracking
// record (src/actor_behavior_cover_regroup.cpp). The console's code reads past the record.

#include "../../../src/actor_behavior_cover_regroup.cpp"
#include "check.h"
#include "one_actor.h"

static void port_test(void)
{
	port_make_actor(0);
	actor_behavior_cover_regroup_control(0, NULL, NULL);
	port_check(port_actor.wants_weapon_lowered && port_actor.aiming_mode == 3, "no sight record to aim by");
}
