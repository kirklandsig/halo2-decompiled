// Checks that a wedge leader can fire without a target while a follower must wait.
// An actor can stay on alert after losing its target, but a follower needs a target to check its firing lane.

#include "../../../src/actor_behavior_formation.cpp"
#include "check.h"
#include "one_actor.h"

static void port_test(void)
{
	enum { wedge = 5 };
	port_make_actor(NONE);
	port_check(!actor_formation_can_fire(0, 1, wedge, NULL, NULL), "a follower waits for a target");
	port_check(actor_formation_can_fire(0, 0, wedge, NULL, NULL), "the leader can still fire");
}
