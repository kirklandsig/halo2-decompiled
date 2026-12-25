// port/compat/console_results/stalking_without_tracking.cpp: an actor that would stalk a target it sees, of which it
// has no tracking record yet (src/actor_behavior_stalk.cpp).

#include "../../../src/actor_behavior_stalk.cpp"
#include "check.h"
#include "one_actor.h"

bool actor_has_joint_invitation(long, short) { return false; }
void object_root_read_velocities(long, vector3f *linear, vector3f *) { *linear = {}; }

s_actor_object_observation *prop_state_get_from_ref(s_prop_datum *)
{
	static s_actor_object_observation observed;
	return &observed;
}

static void port_test(void)
{
	port_make_actor(0);
	port_node.visibility = 2;
	port_node.distance = 4.0f;
	port_check(!actor_behavior_stalk_priority(0), "no stalking without an attention rating");
}
