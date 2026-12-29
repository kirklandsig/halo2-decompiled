// Checks that an actor cannot begin stalking a visible target without an attention rating.
// The actor can see the target before it has a tracking record.

#include "../../../src/actor_behavior_stalk.cpp"
#include "check.h"
#include "one_actor.h"

bool actor_has_joint_invitation(long, short) { return false; }
void object_root_read_velocities(long, vector3f *linear, vector3f *) { *linear = {}; }

s_actor_object_observation *prop_observation_get_from_ref(s_prop_ref *)
{
	static s_actor_object_observation observed;
	return &observed;
}

static void port_test(void)
{
	port_make_actor(0);
	port_node.visual_detection_level = _detection_clear;
	port_node.distance = 4.0f;
	port_check(!actor_behavior_stalk_priority(0), "no stalking without an attention rating");
}
