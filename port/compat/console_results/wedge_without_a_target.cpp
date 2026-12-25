// port/compat/console_results/wedge_without_a_target.cpp: a formation's wedge chooses its side by the leader's
// target, which can be gone while the alarm lasts (src/actor_behavior_formation.cpp).

#include "../../../src/actor_behavior_formation.cpp"
#include "check.h"
#include "one_actor.h"

static void port_test(void)
{
	port_make_actor(NONE);
	port_check(!actor_formation_can_fire(0, 1, 5, NULL, NULL), "a follower waits for a target");
	port_check(actor_formation_can_fire(0, 0, 5, NULL, NULL), "the leader can still fire");
}
