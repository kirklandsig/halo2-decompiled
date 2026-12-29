// Checks that a patrolling actor chooses the closer destination even when the farther one is straight ahead.

#include "../../../src/ai/behaviors/actor_behavior_patrol.cpp"
#include <string.h>
#include "check.h"

/* the game's pool of actors and its scenario */
s_record_pool *g_actors;
s_loaded_scenario *g_scenario;

/* two areas of one squad, in turn */
static int port_area;
void squad_begin_area_search(s_squad_area_search *iterator, short, short, short)
{
	memset(iterator, 0, sizeof(*iterator));
	port_area = 0;
}
short squad_find_next_area(s_squad_area_search *iterator)
{
	iterator->current = (short)port_area;
	return port_area < 2 ? (short)port_area++ : (short)NONE;
}
bool path_node_point_to_world(short, point3f const *, point3f *) { return false; }

static void port_test(void)
{
	/* the first area's center is far ahead of the actor, the second's near
	   it and a little aside: the console measures the turn to each by a
	   direction of unit length, so the near one wins */
	static s_firing_area areas[2];
	static s_scenario_firing_zone zone;
	static s_loaded_scenario scenario;
	static s_record_pool actors;
	static s_actor_view actor;
	s_patrol_area_choice choice = { 0, NONE, NONE };

	areas[0].center.point = { 5.0f, 0.0f, 0.0f };
	areas[1].center.point = { 1.0f, 0.2f, 0.0f };
	areas[0].center.binding_index = areas[1].center.binding_index = NONE;
	zone.areas = areas;
	scenario.candidate_zones = &zone;
	g_scenario = &scenario;
	actors.data = (byte *)&actor;
	g_actors = &actors;
	actor.forward.i = 1.0f;
	bool found = actor_patrol_select_destination(0, &choice);
	printf("the actor chooses area %d (the console 1)\n", choice.area_index);
	/* The history bit records the position in the search order. */
	port_check(found && choice.area_index == 1 && choice.tried == (1u << 1), "the area an actor goes to");
}
