// Checks that a wedge leader can fire without a target while a follower must wait.
// An actor can stay on alert after losing its target, but a follower needs a target to check its firing lane.

#include "../../../src/ai/behaviors/actor_behavior_formation.cpp"
#include "check.h"
#include "one_actor.h"

static void port_test(void)
{
	port_make_actor(NONE);
	port_check(!actor_formation_can_fire(0, k_formation_first_follower, _formation_wedge, NULL, NULL),
		"a follower waits for a target");
	port_check(actor_formation_can_fire(0, k_formation_leader_place, _formation_wedge, NULL, NULL),
		"the leader can still fire");
}
