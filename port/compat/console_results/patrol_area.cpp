// port/compat/console_results/patrol_area.cpp: the area that a patrolling actor chooses to go to
// (src/actor_behavior_patrol.cpp).

#include "../../../src/actor_behavior_patrol.cpp"
#include <string.h>
#include "check.h"

/* the game's pool of actors and its scenario */
s_record_pool *g_actors;
s_loaded_scenario *g_scenario;

/* two squads of one encounter, in turn */
static int port_squad;
void squad_begin_area_search(s_squad_iterator *iterator, short, short, short)
{
	memset(iterator, 0, sizeof(*iterator));
	port_squad = 0;
}
short squad_find_next_area(s_squad_iterator *iterator)
{
	*(short *)(iterator->area_search + 2) = (short)port_squad;
	return port_squad < 2 ? (short)port_squad++ : (short)NONE;
}
bool path_node_point_to_world(short, point3f const *, point3f *) { return false; }

static void port_test(void)
{
	/* the first area's center is far ahead of the actor, the second's near
	   it and a little aside: the console measures the turn to each by a
	   direction of unit length, so the near one wins */
	static real const places[2][3] = { { 5.0f, 0.0f, 0.0f }, { 1.0f, 0.2f, 0.0f } };
	static byte areas[2 * 0x88], zone[0x38], scenario[0x200], pool[sizeof(*g_actors)];
	static s_actor_view actor;
	byte *at = areas;
	s_patrol_area_choice choice = { 0, NONE, NONE };

	memcpy(zone + 0x34, &at, 4);
	at = zone;
	memcpy(scenario + 0x16c, &at, 4);
	for (int i = 0; i < 2; i++)
	{
		s_path_node_position *target = (s_path_node_position *)(areas + i * 0x88 + 0x24);
		memcpy(&target->point, places[i], 12);
		target->output_index = NONE;
	}
	memcpy(&g_scenario, &(at = scenario), 4);
	memcpy(&g_actors, &(at = pool), 4);
	at = (byte *)&actor;
	memcpy(&g_actors->data, &at, 4);
	actor.forward.i = 1.0f;
	bool found = actor_patrol_select_destination(0, &choice);
	printf("the actor chooses area %d (the console 1)\n", choice.area_index);
	port_check(found && choice.area_index == 1 && choice.tried == 2, "the area an actor goes to");
}
