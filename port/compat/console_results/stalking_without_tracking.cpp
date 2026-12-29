// Checks that an actor cannot begin stalking a visible target without an attention rating.
// The rating is part of the target's tracking record, and an actor can see a target before that record exists.
// The target is 4 units away, inside the stalking range of 1.6 to 15, so the distance is no reason to refuse.

#include "../../../src/ai/behaviors/actor_behavior_stalk.cpp"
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
