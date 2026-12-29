// Tests what happens when a message names a part of an object, called a node, that the object lacks.
// A grenade does not attach. A shot's impact effect still plays. Its supplied markers use the object's first node.
// The message has eight bits for a node number and can name 255. The game counts the object's allocated node matrices.

#include "../../../src/network/simulation/simulation_item_events.cpp"
#include "../../../src/network/simulation/projectile_object_impact_event.cpp"
#include "../../../src/objects/object_nodes_access.cpp"
#include "limits.h"

enum { NODES = 3, PROJECTILE = 0, TARGET = 1 };

s_record_pool *g_object_headers;
static s_object_header_datum headers[2];

/* The entities of the message are the objects of the same number. */
long simulation_entity_get_object(long entity) { return entity; }
/* The game only asks whether the projectile has a tag, so any address will do. */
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

/* Returns the attachment node, or NOWHERE if the game skips the attachment. */
static long sticks_to(short node)
{
	static c_projectile_attached_event definition;
	s_projectile_attached_payload event;

	memset(&event, 0, sizeof(event));
	event.has_target_node = node != NONE;
	event.node_index = node;
	attached_to = NOWHERE;
	definition.apply(NUMBEROF(entities), entities, sizeof(event), &event);
	return attached_to;
}

/* Returns the node passed to the effect, NONE for the default node, or NOWHERE if the game skips playback. */
static long shows_at(long node)
{
	static c_projectile_object_impact_effect_event definition;
	s_projectile_object_hit event;

	memset(&event, 0, sizeof(event));
	event.node_index = node;
	effect_at = NOWHERE;
	definition.apply(NUMBEROF(hit), hit, sizeof(event), &event);
	return effect_at;
}

static void port_test(void)
{
	enum { LAST_NODE_INDEX = (1 << k_impact_node_bits) - 1 };
	static s_record_pool objects;

	for (long i = 0; i < NUMBEROF(headers); i++)
		headers[i].object = (s_object_common_datum *)memory_before_a_wall(sizeof(s_object_common_datum));
	headers[PROJECTILE].type = _object_kind_projectile;
	headers[PROJECTILE].object->parent_index = NONE;
	headers[TARGET].object->node_matrices_size = NODES * sizeof(transform4x3f);
	objects.data = (byte *)headers;
	g_object_headers = &objects;

	limit_check(sticks_to(0) == 0 && sticks_to(NODES - 1) == NODES - 1, "a grenade sticks to the node that it names");
	limit_check(sticks_to(NODES) == NOWHERE && sticks_to(LAST_NODE_INDEX) == NOWHERE, "to a node past the last it does not");
	limit_check(sticks_to(NONE) == NOWHERE, "the grenade does not stick when the message names no node on the target");
	limit_check(shows_at(NODES - 1) == NODES - 1, "the effect of a hit follows the node that it names");
	limit_check(shows_at(NODES) == NONE && shows_at(LAST_NODE_INDEX) == NONE, "without such a node it follows none");
}
