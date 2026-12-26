// A part of an object, called a node, that a shot hit or a grenade sticks to. The eight bits of a message can say 255,
// and an object has as many nodes as its model.

#include "../../../src/simulation_item_events.cpp"
#include "../../../src/projectile_object_impact_event.cpp"
#include "../../../src/object_nodes_access.cpp"
#include "limits.h"

enum { NODES = 3, PROJECTILE = 0, TARGET = 1 };

s_record_pool *g_object_headers;
static s_object_header_datum headers[2];

/* The entities of the message are the objects of the same number. */
long simulation_entity_get_object(long entity) { return entity; }
void *cache_tag_get_in_group(long, long) { return headers; }

static long attached_to, effect_at;
void projectile_attach_at_impact(long, long, short node, point3f const *, s_world_location const *) { attached_to = node; }
void projectile_play_impact_effects(long, real, real, vector3f const *, point3f const *, vector3f const *, word, bool, long,
	long node, bool)
{
	effect_at = node;
}

enum { NOWHERE = -100 };
static long const entities[] = { PROJECTILE, TARGET }, hit[] = { TARGET };
static long definition[16];

static long sticks_to(short node)
{
	s_projectile_attached_payload event;

	memset(&event, 0, sizeof(event));
	event.has_target_node = node != NONE;
	event.node_index = node;
	attached_to = NOWHERE;
	((c_projectile_attached_event *)definition)->c_projectile_attached_event::apply(2, entities, sizeof(event), &event);
	return attached_to;
}

static long shows_at(long node)
{
	s_projectile_object_hit event;

	memset(&event, 0, sizeof(event));
	event.node_index = node;
	effect_at = NOWHERE;
	((c_projectile_object_impact_effect_event *)definition)->c_projectile_object_impact_effect_event::apply(
		1, hit, sizeof(event), &event);
	return effect_at;
}

static void port_test(void)
{
	static s_record_pool objects;

	for (long i = 0; i < 2; i++)
		headers[i].object = (s_object_common_datum *)memory_before_a_wall(sizeof(s_object_common_datum));
	headers[PROJECTILE].type = _object_kind_projectile;
	headers[PROJECTILE].object->parent_index = NONE;
	headers[TARGET].object->node_matrices_size = NODES * sizeof(transform4x3f);
	objects.data = (byte *)headers;
	g_object_headers = &objects;

	limit_check(sticks_to(0) == 0 && sticks_to(NODES - 1) == NODES - 1, "a grenade sticks to the node that it names");
	limit_check(sticks_to(NODES) == NOWHERE && sticks_to(255) == NOWHERE, "to a node past the last it does not");
	limit_check(sticks_to(NONE) == NOWHERE, "nor to an object without a node");
	limit_check(shows_at(NODES - 1) == NODES - 1, "the effect of a hit follows the node that it names");
	limit_check(shows_at(NODES) == NONE && shows_at(255) == NONE, "without such a node it follows none");
}
