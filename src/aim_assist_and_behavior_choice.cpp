// @flags /O2 /arch:SSE /Gr
/* Aim assistance for players, and the choice of an ai actor's next behavior. The first part collects the
   targets in a cone around the view and rates them by angle and distance; the best one gives turn rates that
   follow it, and shots are bent toward it. The second part picks the running child of each behavior group
   from tables, timers and requests (actor_behavior.cpp keeps the stack of running behaviors). */
#include "object_masks_storage.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "aim_assist_and_behavior_choice.h"
#include "havok_components.h"
#include "object_markers.h"
#include "vector_products.h"
#include "squads.h"

/* Records of the game, with only the fields that this file uses. */

struct s_object_view
{
	long definition_index;
	dword visibility_flags;
	byte unknown08[0x2b0 - 8];
	real camouflage_strength;
};

struct s_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_object_view *object;
};

struct s_player_view
{
	byte unknown00[0x2c];
	long unit_index;
	byte unknown30[0xc0 - 0x30];
	char team;
	byte unknownc1[0x174 - 0xc1];
	long last_shot_target_index;
	long last_shot_target_time;
	byte unknown17c[0x21c - 0x17c];
};

struct s_unit_view
{
	byte unknown00[0x14];
	long parent_index;
	byte unknown18[0x1fc - 0x18];
	short seat_index;
};

struct s_definition_view
{
	byte unknown00[0x86];
	byte has_style_override;
	byte unknown87;
	long style_tag_index;
	byte unknown8c[0xd4 - 0x8c];
};

/* A style: the set of behavior types it allows. A command script (style_tag_index), a character's entry for a
   vehicle (tag_index) and the character itself (at offset 0x20) can each name one. */
struct s_type_mask_definition
{
	byte unknown00[0x38];
	dword enabled_types[5];
};

/* an aiming candidate (s_sort_candidate_view) as the sorting reads it */
struct s_sort_element
{
	long identifier;
	byte unknown04[0x24];
	byte is_nonhostile;
	byte unknown29[0x1b];
	real distance;
	real angle;
	real primary_score;
	real secondary_score;
	real scaled_score;
	byte tracking_flags;
};

#define OBJECT_HEADER(index) (&((s_object_header *)g_object_headers->data)[(index) & 0xffff])

void bit_vector_intersect(dword *result, dword *a, dword *b, long bit_count);

/* The behaviors requested for each group in this decision step: up to three rows with one entry for each
   group, how many of them a group has, and one bit for each group that has any. */
s_candidate_table g_actor_behavior_requests[3];
byte g_actor_behavior_request_counts[0x84];
dword g_actor_behavior_requested_groups[5];
s_sort_globals *g_aim_assist_sort_settings;
s_flag_bits g_actor_behavior_default_types;

#define ACTION_ID_VALID(id) ((id) >= 0 && (id) < 0x83)

/* whether the deciding actor may use the behavior type */
PRIVATE __forceinline bool action_type_bit_set(short id)
{
	return (g_actor_behavior_allowed_types[id >> 5] & (1 << (id & 0x1f))) != 0;
}

/* Whether a behavior may run now: it has not been refused in this decision step, its handler allows the
   actor's state, and the actor may use its type. */
#define ACTION_HANDLER_ENABLED(id) \
	(g_actor_behavior_handler_table[id]->disabled_decision_stamp != g_actor_behavior_decision_stamp && (g_actor_behavior_handler_table[id]->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask && action_type_bit_set(id))

// Tells whether a biped, vehicle or machine is shown and, if it is a unit, not fully camouflaged.
// @retail 0x1a58b0
bool aim_assist_object_can_be_target(long object_index)
{
	s_object_header *header = (s_object_header *)(g_object_headers->data + (object_index & 0xffff) * sizeof(s_object_header));
	s_object_view *object = header->object;

	if (((1 << header->type) & 0x83) && !(header->flags & 0x10) && !(object->visibility_flags & 1))
	{
		if (!((1 << header->type) & 3) || 1.0f > object->camouflage_strength)
			return true;
	}
	return false;
}

void __stdcall biped_get_autoaim_capsule(point3f *bottom, vector3f *axis, long object_index, real *radius);
void capsule_find_point_nearest_line(vector3f const *b, vector3f const *a, point3f *out, point3f const *c, point3f const *p, real radius);

/* Gets the point of the biped's aim capsule nearest to the line from origin along direction; false when the
   capsule has no radius. */
// @retail 0x1a62e0
bool aim_assist_get_biped_point(long object_index, point3f const *origin, vector3f const *direction, point3f *out)
{
	point3f bottom;
	vector3f axis;
	real radius;
	bool result = false;
	biped_get_autoaim_capsule(&bottom, &axis, object_index, &radius);
	if (radius > 0.0001f)
	{
		capsule_find_point_nearest_line(&axis, direction, out, origin, &bottom, radius);
		result = true;
	}
	return result;
}

// Finds the point of a capsule nearest to a line: the nearest point of its axis, moved toward the line by at
// most the radius. The capsule's axis is b from the point p; the line runs from c along the unit vector a.
// @retail 0x1a6340
void capsule_find_point_nearest_line(vector3f const *b, vector3f const *a, point3f *out, point3f const *c, point3f const *p, real radius)
{
	vector3f n;
	cross3f(b, a, &n);
	real m = n.i * n.i + n.k * n.k + n.j * n.j;

	if (m > 0.0f)
	{
		vector3f d;
		vector3d_from_points3d(p, c, &d);
		vector3f e;
		cross3f(&d, a, &e);
		real t = e.j * n.j;
		t += e.k * n.k;
		t += e.i * n.i;
		t /= m;

		t = 0.0f > t ? 0.0f : t > 1.0f ? 1.0f : t;
		out->x = b->i * t + p->x;
		out->y = t * b->j + p->y;
		out->z = b->k * t + p->z;
	}
	else
	{
		*out = *p;
	}

	real vx = out->x - c->x;
	real vz = out->z - c->z;
	real vy = out->y - c->y;
	real dot = a->k * vz;
	dot += a->i * vx;
	dot += vy * a->j;
	real s = 0.0f - dot;
	vector3f w;

	w.i = a->i * s + vx;
	w.j = s * a->j + vy;
	w.k = a->k * s + vz;
	real wm = w.k * w.k + w.j * w.j + w.i * w.i;

	if (wm > radius * radius)
	{
		scale_vector_by_double(&w, radius / sqrt(wm), &w);
	}
	out->x = out->x - w.i;
	out->y = out->y - w.j;
	out->z = out->z - w.k;
}

// Finds the point of a sphere nearest to a line: the centre p, moved toward the line by at most the radius.
// The line runs from c along the unit vector a.
// @retail 0x1a65b0
void sphere_find_point_nearest_line(vector3f const *a, point3f *out, point3f const *p, point3f const *c, real radius)
{
	*out = *p;

	vector3f delta;
	vector3d_from_points3d(c, out, &delta);
	real dot = a->j * delta.j;
	dot += a->i * delta.i;
	dot += a->k * delta.k;
	real s = 0.0f - dot;
	vector3f w;

	w.i = a->i * s + delta.i;
	w.j = a->j * s + delta.j;
	w.k = a->k * s + delta.k;
	real wm = w.k * w.k + w.j * w.j + w.i * w.i;

	if (wm > radius * radius)
	{
		scale_vector_by_double(&w, radius / sqrt(wm), &w);
	}
	out->x = out->x - w.i;
	out->y = out->y - w.j;
	out->z = out->z - w.k;
}

// Orders two aiming candidates for sorting the best first: by the three strengths, then the smaller distance
// and angle, then an enemy before others, then the object index. For a weapon that is ready to track in mode
// 1, or that tracks in mode 2, a candidate that it cannot track loses 0.5 of its first strength.
// @retail 0x1a66f0
int __cdecl aim_assist_candidate_compare(s_sort_element const *a, s_sort_element const *b)
{
	real score_a = a->primary_score;
	real score_b = b->primary_score;

	if (g_aim_assist_sort_settings)
	{
		dword flags = g_aim_assist_sort_settings->flags;

		if (flags & 0x20)
		{
			if (!(a->tracking_flags & 1))
				score_a -= 0.5f;
			if (!(b->tracking_flags & 1))
				score_b -= 0.5f;
		}
		if (flags & 0x10)
		{
			if (!(a->tracking_flags & 2))
				score_a -= 0.5f;
			if (!(b->tracking_flags & 2))
				score_b -= 0.5f;
		}
	}

	if (score_a > score_b)
		return -1;
	if (score_b > score_a)
		return 1;
	if (a->secondary_score > b->secondary_score)
		return -1;
	if (b->secondary_score > a->secondary_score)
		return 1;
	if (a->scaled_score > b->scaled_score)
		return -1;
	if (b->scaled_score > a->scaled_score)
		return 1;
	if (b->distance > a->distance)
		return -1;
	if (a->distance > b->distance)
		return 1;
	if (b->angle > a->angle)
		return -1;
	if (a->angle > b->angle)
		return 1;
	if (!a->is_nonhostile && b->is_nonhostile)
		return -1;
	if (a->is_nonhostile && !b->is_nonhostile)
		return 1;
	return (a->identifier & 0xffff) - (b->identifier & 0xffff);
}

// Tells whether the player's unit sits in a seat of its parent; also true when there is no unit.
// @retail 0x1a6d30
bool __fastcall player_is_seated(long player_index)
{
	bool result = true;
	long unit_index = ((s_player_view *)g_player_records->data)[player_index & 0xffff].unit_index;

	if (unit_index != NONE)
	{
		s_unit_view *unit = (s_unit_view *)OBJECT_HEADER(unit_index)->object;

		if (unit->parent_index == NONE || unit->seat_index == NONE)
			result = false;
	}
	return result;
}

// Merges the extra children of an actor type into a group's own children, each in its place (kind in
// s_candidate_entry), up to 50 in all. The list is used in its order: an entry waits for its place, and one
// of kind 1, which is not handled here, holds back all that follow it.
// @retail 0x1a6ea0
short actor_behavior_merge_children(s_action_node **out, s_candidate_list *list, s_action_node *nodes, short node_count)
{
	short current = g_actor_behavior_result_none;
	short i = 0;
	short out_count = 0;
	short j = 0;
	short count = 0;

	if (list)
		count = list->count;

	do
	{
		s_candidate_entry *entry = 0;

		if (i < count)
		{
			entry = &list->entries[i];
			switch (entry->kind)
			{
			case 0:
				break;
			case 1:
				entry = 0;
				break;
			case 3:
				if (current != entry->key)
					entry = 0;
				break;
			case 2:
				if (nodes[j].key == entry->key)
					j++;
				else
					entry = 0;
				break;
			case 4:
				if (j < node_count)
					entry = 0;
				break;
			default:
				entry = 0;
				break;
			}
		}

		if (entry)
		{
			out[out_count] = &entry->node;
			i++;
		}
		else
		{
			if (j >= node_count)
				break;
			out[out_count] = &nodes[j];
			current = nodes[j].key;
			j++;
		}
		out_count++;
	}
	while (out_count < 0x32);
	return out_count;
}

// Marks the handlers of all behaviors the actor runs now with a new stamp.
// @retail 0x1a6f70
void actor_behavior_stamp_running(long owner_index)
{
	s_actor_view *owner = actor_get(owner_index);
	long stamp = ++g_actor_behavior_running_stamp;
	short i = 0;

	if (owner->current >= 0)
	{
		do
		{
			short type = owner->slots[i].type;

			if (ACTION_ID_VALID(type))
				g_actor_behavior_handler_table[type]->running_stamp = stamp;
			i++;
		}
		while (i <= owner->current);
	}
}

// Asks whether the running child of a group goes on, ends or hands over to another behavior. out gets the
// type that runs on or takes over, or NONE. A child that does not go on gets the state 1 (stopped).
// @retail 0x1a7030
short actor_behavior_evaluate_child(long owner_index, short slot_index, long argument, short *out)
{
	s_actor_view *owner = actor_get(owner_index);
	s_slot *slot = &owner->slots[slot_index];
	s_slot *next = &owner->slots[slot_index + 1];
	short result = g_actor_behavior_result_none;
	short selected = NONE;

	if (next->state == 0 && ACTION_ID_VALID(next->type) && slot->child_index != NONE && ACTION_HANDLER_ENABLED(next->type))
	{
		s_slot_handler *handler = g_actor_behavior_handler_table[next->type];
		short code;

		if (handler->evaluate_argument)
			code = handler->evaluate_argument(owner_index, next, argument);
		else
			code = g_actor_behavior_result_continue;

		if (code == g_actor_behavior_result_continue)
		{
			selected = next->type;
			result = code;
		}
		else
		{
			next->state = 1;
			if (ACTION_ID_VALID(code))
			{
				if (ACTION_HANDLER_ENABLED(code))
				{
					selected = code;
					result = code;
				}
				else
				{
					slot->child_index = NONE;
					result = g_actor_behavior_result_none;
				}
			}
			else
			{
				slot->child_index = NONE;
				if (code == g_actor_behavior_result_abort)
					result = code;
				else
					result = g_actor_behavior_result_none;
			}
		}
	}
	else
	{
		slot->child_index = NONE;
	}

	*out = selected;
	return result;
}

/* links a node in right behind an element, with the order 0 */
PRIVATE __forceinline void behavior_node_insert_after(s_action_node *element, s_action_node *node)
{
	node->next = element->next;
	element->next = node;
	node->order = 0;
}

/* links a node into the list of an element, behind the nodes of a lower order */
PRIVATE __forceinline void behavior_node_insert_by_order(s_action_node *element, s_action_node *node, short node_order)
{
	if (element->next)
	{
		do
		{
			if (!element->next || element->next->order >= node_order)
			{
				node->next = element->next;
				element->next = node;
				break;
			}
			element = element->next;
		}
		while (element);
	}
	else
	{
		node->next = 0;
		element->next = node;
	}
	node->order = node_order;
}

// Links the behaviors requested for a group to its children and tells whether there are any. kind in
// s_candidate_entry says where each one goes. The order of a linked behavior says when
// actor_behavior_choose_best_child looks at it: 0 before the child, 1 in place of it, 2 after it.
// @retail 0x1a71f0
bool actor_behavior_link_requests(short count, short id, s_action_node **list)
{
	bool result = false;

	if (g_actor_behavior_requested_groups[id >> 5] & (1 << (id & 0x1f)))
	{
		result = true;
		short i;

		for (i = 0; i < count; i++)
			list[i]->next = 0;

		long row;

		for (row = 0; row < g_actor_behavior_request_counts[id]; row++)
		{
			s_candidate_entry *entry = &g_actor_behavior_requests[row].entries[id];
			s_action_node *node = &entry->node;

			if (entry->kind == 0)
			{
				behavior_node_insert_after(list[0], node);
			}
			else if (entry->kind == 4)
			{
				behavior_node_insert_by_order(list[count - 1], node, 2);
			}
			else
			{
				short j;

				for (j = 0; j < count; j++)
				{
					s_action_node *element = list[j];

					if (element->key == entry->key)
					{
						if (entry->kind == 1)
							behavior_node_insert_after(element, &entry->node);
						else if (entry->kind == 2)
							behavior_node_insert_by_order(element, &entry->node, 1);
						else if (entry->kind == 3)
							behavior_node_insert_by_order(element, &entry->node, 2);
						break;
					}
				}
			}
		}
	}
	return result;
}

/* where the children of a group start in g_actor_behavior_child_nodes and how many there are, by the group's
   behavior type and the actor type (filled by actor_behavior_tables_initialize) */
struct s_action_table_entry
{
	short index;
	char count;
	byte unknown03;
};

s_action_table_entry g_actor_behavior_children_table[k_slot_type_count][0x14];
s_action_node *g_actor_behavior_child_nodes[0x898];

/* The extra children that each of the 20 actor types gives to the behavior groups, by the group's type. In an
   entry, unknown4 is the timer and unknown8 the delay in seconds (s_action_node). An entry that puts the type
   NONE in place of a child takes that child out. */
#define CANDIDATE(kind, key, node_key, unknown4, unknown8) { kind, key, { node_key, 1, unknown4, { 0 }, unknown8, 0, 0 } }

s_candidate_entry g_actor_behavior_elite_root_overrides_table[1] = { CANDIDATE(3, 0x2a, 0x78, NONE, 0.0f) };
s_candidate_entry g_actor_behavior_elite_standby_overrides_table[1] = { CANDIDATE(0, NONE, 0x7f, NONE, 0.0f) };
s_candidate_list g_actor_behavior_elite_override_lists_table[2] = { { 0x1, { 0 }, g_actor_behavior_elite_root_overrides_table, 1 }, { 0x6a, { 0 }, g_actor_behavior_elite_standby_overrides_table, 1 } };
s_candidate_entry g_actor_behavior_grunt_root_overrides_table[1] = { CANDIDATE(3, 0x2a, 0x78, NONE, 0.0f) };
s_candidate_entry g_actor_behavior_grunt_standby_overrides_table[1] = { CANDIDATE(0, NONE, 0x7f, NONE, 0.0f) };
s_candidate_entry g_actor_behavior_grunt_combat_overrides_table[1] = { CANDIDATE(0, NONE, 0x82, NONE, 0.0f) };
s_candidate_list g_actor_behavior_grunt_override_lists_table[3] = { { 0x1, { 0 }, g_actor_behavior_grunt_root_overrides_table, 1 }, { 0x6a, { 0 }, g_actor_behavior_grunt_standby_overrides_table, 1 }, { 0xe, { 0 }, g_actor_behavior_grunt_combat_overrides_table, 1 } };
s_candidate_entry g_actor_behavior_jackal_root_overrides_table[1] = { CANDIDATE(3, 0x4, 0x7e, NONE, 0.0f) };
s_candidate_list g_actor_behavior_jackal_override_lists_table[1] = { { 0x1, { 0 }, g_actor_behavior_jackal_root_overrides_table, 1 } };
s_candidate_entry g_actor_behavior_bugger_cover_overrides_table[1] = { CANDIDATE(0, NONE, 0xa, -2, -1.0f) };
s_candidate_entry g_actor_behavior_bugger_standby_overrides_table[1] = { CANDIDATE(0, NONE, 0x6c, NONE, 0.0f) };
s_candidate_list g_actor_behavior_bugger_override_lists_table[2] = { { 0x2a, { 0 }, g_actor_behavior_bugger_cover_overrides_table, 1 }, { 0x6a, { 0 }, g_actor_behavior_bugger_standby_overrides_table, 1 } };
s_candidate_entry g_actor_behavior_marine_combat_overrides_table[1] = { CANDIDATE(0, NONE, 0x82, NONE, 0.0f) };
s_candidate_list g_actor_behavior_marine_override_lists_table[1] = { { 0xe, { 0 }, g_actor_behavior_marine_combat_overrides_table, 1 } };
s_candidate_entry g_actor_behavior_flood_root_overrides_table[2] = { CANDIDATE(0, NONE, 0x77, NONE, 0.0f), CANDIDATE(2, 0x2a, 0x78, NONE, 0.0f) };
s_candidate_entry g_actor_behavior_flood_search_overrides_table[1] = { CANDIDATE(2, 0x5, NONE, NONE, 0.0f) };
s_candidate_list g_actor_behavior_flood_override_lists_table[2] = { { 0x1, { 0 }, g_actor_behavior_flood_root_overrides_table, 2 }, { 0x1b, { 0 }, g_actor_behavior_flood_search_overrides_table, 1 } };
s_candidate_entry g_actor_behavior_sentinel_root_overrides_table[1] = { CANDIDATE(0, NONE, 0x7b, NONE, 0.0f) };
s_candidate_entry g_actor_behavior_sentinel_combat_overrides_table[1] = { CANDIDATE(2, 0x10, 0x7c, NONE, 0.0f) };
s_candidate_list g_actor_behavior_sentinel_override_lists_table[2] = { { 0x1, { 0 }, g_actor_behavior_sentinel_root_overrides_table, 1 }, { 0xe, { 0 }, g_actor_behavior_sentinel_combat_overrides_table, 1 } };
s_candidate_entry g_actor_behavior_juggernaut_root_overrides_table[1] = { CANDIDATE(2, 0x2a, 0x79, NONE, 0.0f) };
s_candidate_list g_actor_behavior_juggernaut_override_lists_table[1] = { { 0x1, { 0 }, g_actor_behavior_juggernaut_root_overrides_table, 1 } };

#undef CANDIDATE

struct s_candidate_group
{
	s_candidate_list *lists;
	short count;
	byte unknown06[2];
};

s_candidate_group g_actor_behavior_overrides_table[0x14] =
{
	{ g_actor_behavior_elite_override_lists_table, 2 },
	{ g_actor_behavior_jackal_override_lists_table, 1 },
	{ g_actor_behavior_grunt_override_lists_table, 3 },
	{ 0, 0 },
	{ 0, 0 },
	{ 0, 0 },
	{ 0, 0 },
	{ g_actor_behavior_marine_override_lists_table, 1 },
	{ 0, 0 },
	{ g_actor_behavior_flood_override_lists_table, 2 },
	{ 0, 0 },
	{ 0, 0 },
	{ 0, 0 },
	{ g_actor_behavior_sentinel_override_lists_table, 2 },
	{ 0, 0 },
	{ 0, 0 },
	{ 0, 0 },
	{ 0, 0 },
	{ g_actor_behavior_bugger_override_lists_table, 2 },
	{ g_actor_behavior_juggernaut_override_lists_table, 1 },
};

/* Builds the children of every behavior group (a handler of kind 1) for each actor type: the group's own
   children with the extra ones of the actor type merged in. */
// @retail 0x1a6d80
void actor_behavior_tables_initialize(void)
{
	short node_index = 0;
	short group;

	for (group = 0; group < 0x14; group++)
	{
		s_candidate_list *lists[k_slot_type_count];
		short i;
		short type;

		memset(lists, 0, sizeof(lists));
		for (i = 0; i < g_actor_behavior_overrides_table[group].count; i++)
			lists[g_actor_behavior_overrides_table[group].lists[i].type] = &g_actor_behavior_overrides_table[group].lists[i];
		for (type = 0; type < k_slot_type_count; type++)
		{
			s_slot_handler_1 *handler = (s_slot_handler_1 *)g_actor_behavior_handler_table[type];

			if (handler && handler->head.kind == 1)
			{
				s_action_node *nodes[50];
				short count = actor_behavior_merge_children(nodes, lists[type], (s_action_node *)handler->children, (short)handler->child_count);

				g_actor_behavior_children_table[type][group].index = node_index;
				g_actor_behavior_children_table[type][group].count = (char)count;
				if (count > 0)
				{
					memcpy(&g_actor_behavior_child_nodes[node_index], nodes, count * sizeof(s_action_node *));
					node_index += count;
				}
			}
			else
			{
				g_actor_behavior_children_table[type][group].index = NONE;
				g_actor_behavior_children_table[type][group].count = 0;
			}
		}
	}
}

// Gets the children of a group for the owner's actor type, with the behaviors requested for it linked in.
// valid tells whether there are any of those.
// @retail 0x1a73c0
s_action_node **actor_behavior_get_children(long owner_index, short id, bool *valid, short *count)
{
	s_actor_view *owner = actor_get(owner_index);
	s_slot_handler const &handler = *g_actor_behavior_handler_table[id];
	s_action_node **nodes = &g_actor_behavior_child_nodes[g_actor_behavior_children_table[id][owner->behavior_class].index];
	short node_count = g_actor_behavior_children_table[id][owner->behavior_class].count;

	*valid = actor_behavior_link_requests(node_count, handler.index, nodes);
	*count = node_count;
	return nodes;
}

/* the start of an s_action_node, as the priority check reads it */
struct s_action_request
{
	short id;
	byte unknown02[2];
	short timer;
	byte unknown06[2];
	real seconds;
};

/* the slot of the group; time is the tick at which the group started */
struct s_action_context
{
	byte unknown00[8];
	long time;
};

// Gets the type and priority of a child behavior now; NONE and 0 when it may not run or its delay has not
// passed. A trigger (a handler of kind 0) names the behavior to run, always with priority 3. The timer -2
// allows a child only in the tick in which its group starts. The timers 0 to 13 belong to the actor and are
// set again each time the child is looked at, whether it is chosen or not.
// @retail 0x1a7430
void actor_behavior_get_child_priority(long owner_index, s_action_request *request, short *out_id, short *out_state, s_action_context *context, long argument)
{
	short id = request->id;

	*out_id = NONE;
	*out_state = 0;
	if (!ACTION_ID_VALID(id))
		return;

	s_slot_handler *handler = g_actor_behavior_handler_table[id];

	if (g_actor_behavior_handler_table[id]->disabled_decision_stamp == g_actor_behavior_decision_stamp || (g_actor_behavior_state_mask & handler->mask) != g_actor_behavior_state_mask || !(g_actor_behavior_allowed_types[id >> 5] & (1 << (id & 0x1f))))
		return;

	s_actor_view *owner = actor_get(owner_index);
	short timer = request->timer;
	s_game_time_globals *time = g_game_time_globals;

	if (timer != NONE)
	{
		if (timer == -2 && context->time == time->game_time)
		{
		}
		else if (request->timer >= 0 && request->timer < 14)
		{
			long last = owner->times[timer];

			if (last != NONE && !((real)(time->game_time - last) * g_game_time_globals->rate > request->seconds))
				return;
		}
		else
		{
			return;
		}
	}

	if (handler->kind == 0)
	{
		short result = ((s_slot_handler_0 *)handler)->query(owner_index, argument);

		if (ACTION_ID_VALID(result) && ACTION_HANDLER_ENABLED(result))
		{
			*out_id = result;
			*out_state = 3;
		}
	}
	else
	{
		*out_id = id;
		if (handler->priority)
			*out_state = handler->priority(owner_index);
		else
			*out_state = 0;
	}

	timer = request->timer;
	if (timer >= 0 && timer < 14)
		owner->times[timer] = g_game_time_globals->game_time;
}

// Returns the bits of the actor's state: one for its alert state, and bit 12 for a passenger, bit 11 for a
// driver or bit 10 for any other.
// @retail 0x1a7ad0
dword actor_behavior_get_state_mask(long owner_index)
{
	s_actor_view *owner = actor_get(owner_index);
	long shift = 0;

	if (owner->is_passenger)
		shift = 2;
	else if (owner->is_driver)
		shift = 1;
	return (1 << owner->unknown086_byte) | ((1 << (byte)shift) << 10);
}

// Gets the set of behaviors that the actor may use. It comes from its command script, if that has a style of
// its own, else from its squad, else it is every behavior. The style of the character's entry for the vehicle
// it is in, or without one the character's own style, takes some away.
// @retail 0x1a7b30
void actor_behavior_get_allowed_types(long owner_index, s_flag_bits *result)
{
	s_actor_view *owner = actor_get(owner_index);
	s_tag_instance *tags = g_tag_instances;
	s_definition_view *definition;
	long index = owner->first_command_script_index;

	if (index != NONE && (definition = (s_definition_view *)(g_command_scripts->data + (index & 0xffff) * sizeof(s_definition_view)))->has_style_override)
	{
		s_type_mask_definition *mask = (s_type_mask_definition *)tags[definition->style_tag_index & 0xffff].bytes;
		memcpy(result, mask->enabled_types, sizeof(*result));
	}
	else if (owner->squad_index != NONE)
	{
		s_squad_datum *squad = squad_get(owner->squad_index);
		memcpy(result, squad->enabled_types, sizeof(*result));
	}
	else
	{
		*result = g_actor_behavior_default_types;
	}

	if (owner->vehicle_index != NONE && !owner->is_in_boarding_seat)
	{
		s_object_view *object = OBJECT_HEADER(owner->vehicle_index)->object;
		s_tag_element *element = actor_get_character_vehicle_entry(owner_index, object->definition_index);

		if (element && element->tag_index != NONE)
		{
			bit_vector_intersect(result->d, ((s_type_mask_definition *)tags[element->tag_index & 0xffff].bytes)->enabled_types, result->d, 0x83);
			return;
		}
	}

	byte *owner_definition = tags[owner->character_index & 0xffff].bytes;

	if (*(long *)(owner_definition + 0x20) != NONE)
	{
		bit_vector_intersect(result->d, result->d, ((s_type_mask_definition *)tags[*(long *)(owner_definition + 0x20) & 0xffff].bytes)->enabled_types, 0x83);
	}
}

short actor_behavior_get_insert_level(short type, s_slot_owner_entry *entry, short slot);
bool actor_behavior_start_at_level(long index, short type, s_slot *data, short slot);
void actor_behavior_tick_requests(long actor_index);

// Works through the actor's behavior levels until a behavior that acts has started or goes on. A group
// chooses a child for the level below it. A behavior that finds none or refuses is out for this step, and the
// level above chooses again. The type 0x38 is the retreat group; 1 is the root of an actor and 0x72 that of a
// swarm.
// @retail 0x1a7cc0
void __stdcall actor_behavior_run_decision_step(long actor_index)
{
	s_actor_view *owner = actor_get(actor_index);
	short level = 0;
	bool started = false;

	g_actor_behavior_decision_stamp++;
	actor_behavior_get_allowed_types(actor_index, (s_flag_bits *)g_actor_behavior_allowed_types);
	g_actor_behavior_state_mask = actor_behavior_get_state_mask(actor_index);
	memset(g_actor_behavior_requested_groups, 0, sizeof(g_actor_behavior_requested_groups));
	for (short i = 0; i < 3; i++)
	{
		s_slot_entry *entry = &((s_slot_owner_entry *)owner)->entries[i];

		if (entry->type != NONE)
		{
			if (!(g_actor_behavior_requested_groups[entry->group_index >> 5] & (1 << (entry->group_index & 0x1f))))
			{
				g_actor_behavior_requested_groups[entry->group_index >> 5] |= 1 << (entry->group_index & 0x1f);
				g_actor_behavior_request_counts[entry->group_index] = 0;
			}
			s_candidate_entry *candidate = &g_actor_behavior_requests[g_actor_behavior_request_counts[entry->group_index]].entries[entry->group_index];
			candidate->kind = entry->insertion_mode;
			candidate->key = entry->reference_behavior_type;
			candidate->node.key = entry->type;
			candidate->node.can_interrupt = true;
			candidate->node.timer_index = NONE;
			candidate->node.delay_seconds = 0.0f;
			candidate->node.next = NULL;
			g_actor_behavior_request_counts[entry->group_index]++;
		}
	}
	if (owner->is_retreat_blocked)
		g_actor_behavior_handler_table[0x38]->disabled_decision_stamp = g_actor_behavior_decision_stamp;

	while (!started && level >= 0)
	{
		s_slot *slot = &owner->slots[level];
		short type = slot->type;

		if (!ACTION_ID_VALID(type))
		{
			type = owner->is_swarm ? 0x72 : 1;
			if (!actor_behavior_start_at_level(actor_index, type, NULL, 0))
			{
				level--;
				continue;
			}
		}

		s_slot_handler *handler = g_actor_behavior_handler_table[type];
		s_slot *current = level < 4 ? slot : NULL;

		if (!ACTION_HANDLER_ENABLED(type))
		{
			level--;
			continue;
		}
		if (current->state == 1)
		{
			handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
			level--;
		}
		else if (handler->kind == 2)
		{
			t_slot_start check = (t_slot_start)((s_slot_handler_2 *)handler)->on_decision;

			if (!check || check(actor_index, current))
			{
				started = true;
			}
			else
			{
				handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
				current->state = 2;
				level--;
			}
		}
		else
		{
			s_slot data;
			memset(&data, 0, sizeof(data));
			short choice = ((short (__stdcall *)(long, short, s_slot *))((s_slot_handler_1 *)handler)->choose)(actor_index, level, &data);

			if (choice == g_actor_behavior_result_none)
			{
				handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
				level--;
				continue;
			}

			short next_type;
			s_slot_handler *next_handler;

			if (choice == g_actor_behavior_result_continue)
			{
				next_type = owner->slots[level + 1].type;
				next_handler = g_actor_behavior_handler_table[next_type];
			}
			else
			{
				next_type = choice;
				next_handler = g_actor_behavior_handler_table[choice];
			}
			if (next_handler->disabled_decision_stamp == g_actor_behavior_decision_stamp || (next_handler->mask & g_actor_behavior_state_mask) != g_actor_behavior_state_mask ||
				!(g_actor_behavior_allowed_types[next_type >> 5] & (1 << (next_type & 0x1f))))
			{
				handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
				level--;
				continue;
			}
			if (choice == g_actor_behavior_result_continue)
			{
				level++;
				continue;
			}

			short start_level = actor_behavior_get_insert_level(choice, (s_slot_owner_entry *)owner, level);

			if (start_level != NONE && actor_behavior_start_at_level(actor_index, choice, &data, start_level))
			{
				level = start_level;
				continue;
			}
			next_handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
			/* With no level left, start_level is NONE and this writes in front of the first slot. */
			(start_level < 4 ? &owner->slots[start_level] : NULL)->state = 2;
		}
	}
	if (started)
	{
		actor_behavior_tick_requests(actor_index);
		actor_behavior_stamp_running(actor_index);
	}
}

static inline s_slot *actor_slot_get(long actor_index, short level)
{
	return &((s_slot_owner_entry *)actor_get(actor_index))->slots[level];
}

/* Chooses the child with the highest priority from the nodes first to last - 1 and the behaviors linked to
   them. The search ends at the first priority above 1, or at the child that runs now (current): only children
   in front of it that can interrupt, and linked ones, are tried against it. When a linked behavior stands in
   place of a child, those linked after that child are not tried. skip_first leaves out the first node and
   those linked in front of it. */
// @retail 0x1a75f0
short actor_behavior_choose_best_child(long actor_index, s_action_node **nodes, short first, short last, s_slot *slot, long argument,
	short current, bool children, bool skip_first, short *out_score, short *out_index)
{
	short best_result = g_actor_behavior_result_none;
	short best_score = 0;
	short best_index = NONE;
	short i;

	for (i = first; i < last; i++)
	{
		s_action_node *child = NULL;
		short result;
		short score;

		if (children)
		{
			child = nodes[i]->next;
			if (child)
			{
				bool found = false;

				do
				{
					if (child->order >= 2)
						break;
					if (!skip_first || i != first)
					{
						actor_behavior_get_child_priority(actor_index, (s_action_request *)child, &result, &score, (s_action_context *)slot, argument);
						if (score > best_score)
						{
							best_result = result;
							best_score = score;
							best_index = i;
							if (score > 1)
								goto done;
						}
					}
					if (child->order == 1)
						found = true;
					child = child->next;
				}
				while (child);
				if (found)
					continue;
			}
		}

		s_action_node *node = nodes[i];

		if (current == node->key)
		{
			slot->child_index = i;
			goto done;
		}
		if ((!skip_first || i != first) && (current == NONE || (byte)node->flags))
		{
			actor_behavior_get_child_priority(actor_index, (s_action_request *)node, &result, &score, (s_action_context *)slot, argument);
			if (score > best_score)
			{
				best_result = result;
				best_score = score;
				best_index = i;
				if (score > 1)
					goto done;
			}
		}
		for (; child; child = child->next)
		{
			actor_behavior_get_child_priority(actor_index, (s_action_request *)child, &result, &score, (s_action_context *)slot, argument);
			if (score > best_score)
			{
				best_result = result;
				best_score = score;
				best_index = i;
				if (score > 1)
					goto done;
			}
		}
	}
done:
	*out_score = best_score;
	*out_index = best_index;
	return best_result;
}

/* The choice of a group that runs its children in their order: when one ends, the best of those behind it is
   next, and after the last one the group ends. */
// @retail 0x1a77a0
short actor_behavior_choose_sequential(long actor_index, long argument, short level)
{
	short probe;
	short score;
	short count = 0;
	short index = NONE;
	long saved_actor_index = actor_index;
	s_slot *slot = actor_slot_get(saved_actor_index, level);
	short state = slot->child_index;
	short result = actor_behavior_evaluate_child(saved_actor_index, level, argument, &probe);

	if (result == g_actor_behavior_result_abort)
		result = g_actor_behavior_result_none;
	else if (result == g_actor_behavior_result_none)
	{
		bool valid;
		s_action_node **nodes = actor_behavior_get_children(saved_actor_index, slot->type, &valid, &count);

		if (state < count - 1)
			result = actor_behavior_choose_best_child(saved_actor_index, nodes, state == NONE ? 0 : state, count, slot, argument, NONE, valid, state != NONE, &score, &index);
		if (result != g_actor_behavior_result_none)
			slot->child_index = index;
	}
	return result;
}

/* The choice of a group that runs its children in turn: when one ends, the best of those behind it is next,
   or else the best of those in front of it. */
// @retail 0x1a78a0
short actor_behavior_choose_looping(long actor_index, long argument, short level)
{
    long saved_actor_index = actor_index;
	s_slot *slot = actor_slot_get(saved_actor_index, level);
	short state = slot->child_index;
	short count = 0;
	short index = NONE;
	short result = actor_behavior_evaluate_child(saved_actor_index, level, argument, (short *)&actor_index);

	if (result == g_actor_behavior_result_abort)
		result = g_actor_behavior_result_none;
	else if (result == g_actor_behavior_result_none)
	{
		bool valid;
		short score;
		s_action_node **nodes = actor_behavior_get_children(saved_actor_index, slot->type, &valid, &count);

		if (state < count - 1)
			result = actor_behavior_choose_best_child(saved_actor_index, nodes, state == NONE ? 0 : state, count, slot, argument, NONE, valid, state != NONE, &score, &index);
		if (result == g_actor_behavior_result_none && state > 0)
			result = actor_behavior_choose_best_child(saved_actor_index, nodes, 0, state, slot, argument, NONE, valid, false, &score, &index);
		if (result != g_actor_behavior_result_none)
			slot->child_index = index;
	}
	return result;
}

/* The choice of a group that runs the best of its children: a running child gives way only to one in front of
   it with a priority above 1. active is read as a full long, since the caller passes the address of the new
   slot's data in it. */
// @retail 0x1a79e0
short __stdcall actor_behavior_choose_prioritized(long actor_index, short level, t_slot_choice_argument active)
{
	short count = 0;
	s_slot *slot = actor_slot_get(actor_index, level);
	short selected_type;
	short result = actor_behavior_evaluate_child(actor_index, level, *(long *)&active, &selected_type);

	if (result == g_actor_behavior_result_abort)
		return g_actor_behavior_result_none;

	bool valid;
	short score;
	short index;
	s_action_node **nodes = actor_behavior_get_children(actor_index, slot->type, &valid, &count);
	short choice = actor_behavior_choose_best_child(actor_index, nodes, 0, selected_type == NONE ? count : slot->child_index, slot, *(long *)&active, selected_type, valid, false, &score, &index);

	if ((result == g_actor_behavior_result_none && score > 0) || score > 1)
	{
		slot->child_index = index;
		return choice;
	}
	return result;
}

struct s_surface_unit_view
{
	byte unknown00[0x14];
	long parent_index;
	byte unknown18[0xc1 - 0x18];
	byte motion_state;
	byte unknownc2[0x3dc - 0xc2];
	byte movement_type;
	byte unknown3dd[0x40c - 0x3dd];
	long body_index;
	byte unknown410[0x448 - 0x410];
	long support_index;
	byte unknown44c[4];
	vector3f normal;
};

struct s_surface_support_view
{
	byte unknown00[0xb4];
	long component_index;
};

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
point3f *object_get_world_position(long object_index, point3f *result);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
bool biped_is_airborne(long object_index);
bool object_get_platform_velocity(long object_index, vector3f *velocity, bool definition_flag_required);
void havok_component_rigid_body_point_velocity_get(vector3f *velocity, long rigid_body_index, s_havok_component *component, point3f const *point);

PRIVATE __forceinline void vector3f_multiply_scalar(vector3f const *vector, real scalar, vector3f *result)
{
    result->i = vector->i * scalar;
    result->j = vector->j * scalar;
    result->k = vector->k * scalar;
}

// Gets an object's velocity; for a biped on the ground without the part along the ground's normal. The
// original looks up the velocity of what the biped stands on but then does not use it: reference_velocity
// stays zero.
// @retail 0x1a68a0
void aim_assist_get_object_velocity(long object_index, vector3f *velocity)
{
	s_object_header *header = OBJECT_HEADER(object_index);
	if (((1 << header->type) & 1))
	{
		s_surface_unit_view *unit = (s_surface_unit_view *)header->object;
		if (unit->parent_index == NONE && !(unit->motion_state & 1) && unit->movement_type == 1 && !biped_is_airborne(object_index))
		{
			struct s_support_velocity_scratch { vector3f reference_velocity; point3f sample_point; vector3f platform_velocity; };
			s_support_velocity_scratch scratch;
			scratch.reference_velocity = *g_real_math_zero_vector3d;
			if (!object_get_platform_velocity(object_index, &scratch.platform_velocity, false) && unit->support_index != NONE)
			{
				s_surface_support_view *support = (s_surface_support_view *)object_try_get(unit->support_index, NONE);
				if (support && support->component_index != NONE)
				{
					s_havok_component *component = havok_component_get(support->component_index);
					long body_index = unit->body_index;
					long clamped = body_index < 0 ? 0 : body_index > component->rigid_bodies.size - 1 ? component->rigid_bodies.size - 1 : body_index;
					if (clamped == body_index)
					{
						object_get_world_position(object_index, &scratch.sample_point);
						havok_component_rigid_body_point_velocity_get(&scratch.platform_velocity, body_index, component, &scratch.sample_point);
					}
				}
			}
			object_root_read_velocities(object_index, velocity, NULL);
			vector3f relative;
			vector3d_from_points3d((point3f const *)&scratch.reference_velocity, (point3f const *)velocity, &relative);
			vector3f const *normal = &unit->normal;
			real projection = dot3f(normal, &relative);
			vector3f projected;
			vector3f_multiply_scalar(normal, projection, &projected);
			velocity->i -= projected.i;
			velocity->j -= projected.j;
			velocity->k -= projected.k;
			return;
		}
	}
	object_root_read_velocities(object_index, velocity, NULL);
}

struct s_object_marker_target
{
	long object_index;
	long marker_index;
	byte unknown08[4];
	point3f point;
	byte flags;
	byte unknown19[3];
	real primary_score;
	real secondary_score;
};

struct s_target_marker
{
	long name;
	real radius;
	real maximum_facing_angle;
	byte unknown0c[4];
	real score_scale;
	dword flags;
	real maximum_distance;
};

struct s_target_marker_table
{
	byte unknown00[0x68];
	long count;
	s_target_marker *markers;
};

struct s_object;
s_object *object_try_get_bounded(long object_index, dword type_mask);

/* Finds the object and marker of a stored aim target, and the marker's one or two transforms. A target
   without a marker (NONE) is the object itself, and the definition and transforms stay unset. */
// @retail 0x1a6bf0
bool aim_target_get_marker(s_object_marker_target const *target, long *object_index,
	long *marker_index, s_target_marker **definition, transform4x3f *first,
	transform4x3f *second, bool *has_second)
{
	bool result = false;
	long index = target->object_index;

	if (index != NONE && object_try_get_bounded(index, NONE) && !(target->flags & 1))
	{
		*object_index = index;
		*marker_index = target->marker_index;
		if (*marker_index == NONE)
			result = true;
		else
		{
			long object_definition = OBJECT_HEADER(*object_index)->object->definition_index;
			long marker_tag = *(long *)(g_tag_instances[object_definition & 0xffff].bytes + 0x38);
			if (marker_tag != NONE)
			{
				s_target_marker_table *table = (s_target_marker_table *)g_tag_instances[marker_tag & 0xffff].bytes;
				if (*marker_index >= 0 && *marker_index < table->count)
				{
					s_object_marker markers[2];
					*definition = &table->markers[*marker_index];
					long marker_name = (*definition)->name;
					long marker_object = *object_index;
					long count = object_find_markers(marker_object, marker_name, markers, 2, false);
					if (count)
					{
						*first = markers[0].matrix;
						result = true;
						if (count == 2)
						{
							*second = markers[1].matrix;
							*has_second = true;
						}
						else
							*has_second = false;
					}
				}
			}
		}
	}
	return result;
}

/* An aiming candidate. alternate is set for one that is not hostile. The scores are its strengths: for the
   first weapon, for the second, and for turning the view. Bits 0 and 1 of flags say that a weapon can track
   it in tracking mode 1 and in mode 2. */
struct s_sort_candidate_view
{
	long object_index;
	long marker_index;
	point3f point;
	real radius;
	vector3f facing;
	real maximum_facing_angle;
	bool alternate;
	byte unknown29[3];
	vector3f offset;
	vector3f direction;
	real distance;
	real angle;
	real score;
	real secondary_score;
	real scaled_score;
	dword flags;
	real maximum_distance;
};

/* The aim limits of a unit's weapons. The fields named angle hold ranges, and so does maximum_distance; the
   other fields named distance hold angles. flags: 8 and 0x10 for a weapon that tracks in mode 1 and in mode
   2, 0x20 for one of mode 1 that is ready to track. */
struct s_sort_weight_view
{
	real distance;
	real angle;
	real scaled_distance;
	real scaled_angle;
	real outer_distance;
	dword flags;
	real secondary_distance;
	real secondary_angle;
	real maximum_distance;
};

real aim_assist_get_falloff(real distance, real maximum_distance, real angle, real maximum_angle);
real arccosine_clamped(real cosine);
real vector3f_normalize_get_length(vector3f *vector);

struct s_weight_unit_view
{
	byte unknown00[0x212];
	char primary_slot;
	char secondary_slot;
	byte unknown214[4];
	long weapons[4];
};

struct s_weight_weapon_definition
{
	byte unknown00[0x12c];
	dword flags;
	byte unknown130[0x208 - 0x130];
	real distance;
	real angle;
	real scaled_distance;
	real scaled_angle;
	real outer_distance;
	byte unknown21c[0x294 - 0x21c];
	short mode;
};

real weapon_zoom_level_to_scale(long weapon_index, short zoom);
bool weapon_is_tracking_target(long weapon_index);
bool weapon_is_ready_to_track(long weapon_index);

#define WEIGHT_MAX(a, b) ((a) > (b) ? (a) : (b))

/* Reads the pool's data pointer again at each lookup. Written this way to match the original's code. */
#define WEIGHT_OBJECT_HEADER(index) (&((s_object_header *)((s_record_pool volatile *)g_object_headers)->data)[(index) & 0xffff])

// Gets the aim limits of the unit's weapons; zooming in narrows the angles and lengthens the ranges. The
// secondary fields hold the unzoomed limits of a second weapon. false without a weapon, or for one that helps
// only zoomed in.
// @retail 0x1a50a0
bool aim_assist_get_weapon_limits(long unit_index, short zoom, s_sort_weight_view *weights)
{
	bool result = false;
	if (unit_index != NONE)
	{
		s_weight_unit_view *unit = (s_weight_unit_view *)WEIGHT_OBJECT_HEADER(unit_index)->object;
		short primary_slot = unit->primary_slot;
		if (primary_slot != NONE)
		{
			long weapon_index = unit->weapons[primary_slot];
			if (weapon_index != NONE)
			{
				s_weight_weapon_definition *definition = (s_weight_weapon_definition *)g_tag_instances[WEIGHT_OBJECT_HEADER(weapon_index)->object->definition_index & 0xffff].bytes;
				if (zoom != NONE || !(bool)((definition->flags >> 5) & 1))
				{
					real scale = weapon_zoom_level_to_scale(weapon_index, zoom);
					real inverse = 1.0f / scale;
					weights->distance = definition->distance * inverse;
					weights->angle = definition->angle * scale;
					weights->scaled_distance = definition->scaled_distance * inverse;
					weights->scaled_angle = definition->scaled_angle * scale;
					real outer_distance = WEIGHT_MAX(definition->outer_distance, definition->distance) * inverse;
					weights->outer_distance = outer_distance;
					weights->flags = 0;
					weights->maximum_distance = 0.0f;
					if (weapon_is_ready_to_track(weapon_index))
					{
						if (definition->mode == 1)
						{
							weights->flags = 0x20;
							weights->maximum_distance = weights->angle;
						}
					}
					else if (weapon_is_tracking_target(weapon_index))
					{
						if (definition->mode == 1)
						{
							weights->flags = 8;
							weights->maximum_distance = weights->angle;
						}
						else if (definition->mode == 2)
						{
							weights->flags = 0x10;
							weights->maximum_distance = weights->angle;
						}
					}
					unit = (s_weight_unit_view *)WEIGHT_OBJECT_HEADER(unit_index)->object;
					short secondary_slot = unit->secondary_slot;
					if (secondary_slot != NONE && unit->weapons[secondary_slot] != NONE)
					{
						long secondary_index = unit->weapons[secondary_slot];
						definition = (s_weight_weapon_definition *)g_tag_instances[WEIGHT_OBJECT_HEADER(secondary_index)->object->definition_index & 0xffff].bytes;
						scale = weapon_zoom_level_to_scale(secondary_index, zoom);
						inverse = 1.0f / scale;
						weights->secondary_distance = definition->distance;
						weights->secondary_angle = definition->angle;
						weights->scaled_distance = WEIGHT_MAX(weights->scaled_distance, definition->scaled_distance * inverse);
						weights->scaled_angle = WEIGHT_MAX(weights->scaled_angle, definition->scaled_angle * scale);
						weights->outer_distance = WEIGHT_MAX(outer_distance, WEIGHT_MAX(definition->outer_distance, definition->distance) * inverse);
					}
					else
					{
						weights->secondary_distance = 0.0f;
						weights->secondary_angle = 0.0f;
					}
					result = true;
				}
			}
		}
	}
	return result;
}

#undef WEIGHT_OBJECT_HEADER
#undef WEIGHT_MAX

struct s_unit_child_iterator
{
	long object_index;
	long unit_index;
	short seat_index;
	long next_index;
};

struct s_target_occupant_view
{
	long definition_index;
	byte unknown04[0x10 - 4];
	long first_child_index;
	byte unknown14[0x138 - 0x14];
	short team;
};

struct s_target_seat_view
{
	dword flags;
	byte unknown04[0xb0 - 4];
};

struct s_target_seats_definition
{
	byte unknown00[0x1cc];
	s_target_seat_view *seats;
};

struct s_damage_object;
s_damage_object *attached_unit_iterator_next(s_unit_child_iterator *iterator);
bool game_is_team_hostile(short team_a, short team_b);

struct s_target_link_view
{
	long definition_index;
	dword object_flags;
	byte field_8[4];
	long next_sibling_index;
	long first_child_index;
	long parent_index;
	byte field_18[0xaa - 0x18];
	byte object_type;
	byte field_ab[0x10a - 0xab];
	struct { word : 2; word body_depleted : 1; word : 13; } vitality_bits;
	byte field_10c[0x138 - 0x10c];
	short team;
};

struct s_target_link_definition
{
	byte field_0[0xbc];
	dword unit_flags;
	byte field_c0[0x1ec - 0xc0];
	dword vehicle_flags;
};

bool aim_assist_vehicle_is_valid(long object_index, long excluded_index, short team, bool *has_hostile);
bool vehicle_check_riders_allegiance(long object_index, short team, bool *has_hostile);

// Tells whether an object may be aimed at. A unit whose body vitality is used up does not count, and a
// vehicle without a team only if aim_assist_vehicle_is_valid accepts it. Despite its name, has_hostile is set
// when the object is not hostile to the team.
// @retail 0x1a5910
bool __stdcall aim_assist_target_is_valid(long object_index, long excluded_index, short team, bool *has_hostile)
{
	bool result;
	*has_hostile = false;
	if (object_index != excluded_index)
		result = true;
	else
		result = false;
	if (result)
	{
		s_object_header *header = OBJECT_HEADER(object_index);
		if ((1 << header->type) & 3)
		{
			s_target_link_view *object = (s_target_link_view *)header->object;
			s_target_link_definition *definition;
			s_target_link_definition **definition_reference = &definition;
			/* Written this way to match the original's code. */
			*definition_reference = (s_target_link_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
			short object_team = object->team;
			result = !(bool)object->vitality_bits.body_depleted && !(bool)((definition->unit_flags >> 21) & 1);
			if (result)
			{
				if (((1 << object->object_type) & 2) && object_team == NONE)
					result = aim_assist_vehicle_is_valid(object_index, excluded_index, team, has_hostile);
				else
					*has_hostile = !game_is_team_hostile(team, object_team);
			}
		}
	}
	return result;
}

// Tells whether a vehicle without a team is a target: by its definition, by the parent it is a part of, or by
// the riders on it and on its parts. Bit 26 of object_flags marks an object that is a part of its parent.
// @retail 0x1a59f0
bool aim_assist_vehicle_is_valid(long object_index, long excluded_index, short team, bool *has_hostile)
{
	s_target_link_view *object = (s_target_link_view *)OBJECT_HEADER(object_index)->object;
	s_target_link_definition *definition = (s_target_link_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	*has_hostile = false;
	if ((bool)((definition->vehicle_flags >> 21) & 1))
		return true;
	if (object->parent_index != NONE && (bool)((object->object_flags >> 26) & 1))
	{
		long parent_index = object->parent_index;
		if ((1 << OBJECT_HEADER(parent_index)->type) & 3)
			return aim_assist_target_is_valid(parent_index, excluded_index, team, has_hostile);
	}
	if (vehicle_check_riders_allegiance(object_index, team, has_hostile))
		return true;
	long child_index = object->first_child_index;
	while (child_index != NONE)
	{
		object = (s_target_link_view *)OBJECT_HEADER(child_index)->object;
		if ((bool)((object->object_flags >> 26) & 1) && ((1 << object->object_type) & 3))
		{
			if (vehicle_check_riders_allegiance(child_index, team, has_hostile))
				return true;
		}
		child_index = object->next_sibling_index;
	}
	return false;
}

/* The optimization is off here to match the original's code. */
#pragma optimize("g", off)
PRIVATE __forceinline s_object_header *object_table_get_entry(long object_index)
{
    long table_index = object_index & 0xffff;
    byte *headers = (byte *)g_object_headers->data;
    return (s_object_header *)(headers + table_index * sizeof(s_object_header));
}
#pragma optimize("", on)

// Tells whether anyone rides the object; has_hostile is set when one of the riders is not hostile to the
// team. Such a rider in a seat with flag bit 11 is passed over.
// @retail 0x1a5b00
bool vehicle_check_riders_allegiance(long object_index, short team, bool *has_hostile)
{
	long object_offset = (object_index & 0xffff) * sizeof(s_object_header);
	s_target_seats_definition *definition = (s_target_seats_definition *)g_tag_instances[object_table_get_entry(object_index)->object->definition_index & 0xffff].bytes;
	bool result = false;
	s_unit_child_iterator iterator;
	*has_hostile = false;
	iterator.object_index = object_index;
	iterator.unit_index = NONE;
	iterator.seat_index = NONE;
	iterator.next_index = ((s_target_occupant_view *)object_table_get_entry(object_index)->object)->first_child_index;
	while (attached_unit_iterator_next(&iterator))
	{
		s_target_occupant_view *occupant = (s_target_occupant_view *)object_table_get_entry(iterator.unit_index)->object;
		if (iterator.seat_index != NONE)
		{
			if (!game_is_team_hostile(team, occupant->team))
			{
				if (!(bool)((definition->seats[iterator.seat_index].flags >> 11) & 1))
				{
					result = true;
					*has_hostile = result;
					goto done;
				}
			}
			else
				result = true;
		}
	}
done:
	return result;
}

struct s_candidate_object_view
{
	long definition_index;
	byte unknown04[0x3c - 4];
	real radius;
	byte unknown40[0xaa - 0x40];
	byte type;
};

struct s_candidate_unit_definition
{
	byte unknown00[0x240];
	dword flags;
	real maximum_distance;
};

// Fills an aiming candidate with the point nearest to the line of aim and its direction, distance and angle.
// The point lies on a biped's aim capsule or, with a marker, on a sphere at first or a capsule from first to
// second. Without a marker any object but a biped fails.
// @retail 0x1a5e40
bool aim_assist_candidate_build(long object_index, bool alternate, long marker_index, s_target_marker const *marker,
	transform4x3f const *first, transform4x3f const *second,
	point3f const *origin, vector3f const *direction, s_sort_candidate_view *candidate)
{
	s_candidate_object_view *object = (s_candidate_object_view *)OBJECT_HEADER(object_index)->object;
	bool result = false;
	candidate->object_index = object_index;
	candidate->marker_index = marker_index;
	candidate->maximum_distance = 0.0f;
	candidate->flags = 0;
	if (marker_index == NONE)
	{
		if (!((1 << object->type) & 1))
			goto done;
		if (!aim_assist_get_biped_point(object_index, origin, direction, &candidate->point))
			goto done;
		s_candidate_unit_definition *definition = (s_candidate_unit_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
		if (definition->flags & 1)
			candidate->flags |= 1;
		else
			candidate->flags &= ~1;
		if (!(definition->flags & 6))
			candidate->flags &= ~2;
		else
			candidate->flags |= 2;
		candidate->maximum_distance = definition->maximum_distance;
		candidate->radius = object->radius;
		candidate->maximum_facing_angle = 0.0f;
		result = true;
	}
	else
	{
		if (second)
		{
			vector3f axis;
			vector3d_from_points3d(&first->position, &second->position, &axis);
			capsule_find_point_nearest_line(&axis, direction, &candidate->point, origin, &first->position, marker->radius);
		}
		else
			sphere_find_point_nearest_line(direction, &candidate->point, &first->position, origin, marker->radius);
		if (marker->flags & 1)
			candidate->flags |= 1;
		else
			candidate->flags &= ~1;
		if (!(marker->flags & 0x12))
			candidate->flags &= ~2;
		else
			candidate->flags |= 2;
		candidate->maximum_distance = marker->maximum_distance;
		candidate->radius = marker->radius;
		candidate->maximum_facing_angle = marker->maximum_facing_angle;
		candidate->facing = first->forward;
		result = true;
	}
	if (result)
	{
		vector3d_from_points3d(origin, &candidate->point, &candidate->offset);
		candidate->direction = candidate->offset;
		candidate->distance = vector3f_normalize_get_length(&candidate->direction);
		candidate->alternate = alternate;
		real cosine = dot3f(&candidate->direction, direction);
		candidate->angle = arccosine_clamped(-1.0f > cosine ? -1.0f : cosine > 1.0f ? 1.0f : cosine);
	}
done:
	return result;
}

// Computes the strengths of an aiming candidate from its angle and distance (aim_assist_get_falloff); false
// when it is out of reach or its marker faces too far away. One that is not hostile keeps strengths of 0 and
// counts only where the first strength would be full.
// @retail 0x1a60f0
bool aim_assist_candidate_score(s_sort_candidate_view *candidate, s_sort_weight_view const *weights, real scale)
{
	bool result = true;
	if (candidate->maximum_facing_angle > 0.0f)
	{
		vector3f inverse;
		inverse.i = 0.0f - candidate->direction.i;
		inverse.j = 0.0f - candidate->direction.j;
		inverse.k = 0.0f - candidate->direction.k;
		real cosine = dot3f(&candidate->facing, &inverse);
		cosine = -1.0f > cosine ? -1.0f : cosine > 1.0f ? 1.0f : cosine;
		if (!(arccosine_clamped(cosine) <= candidate->maximum_facing_angle))
			result = false;
	}
	if (result)
	{
		if (scale != 0.0f)
		{
			if (weights->flags & 8)
			{
				if (!(candidate->flags & 1) || candidate->distance >
					(candidate->maximum_distance == 0.0f ? weights->maximum_distance : candidate->maximum_distance))
					result = false;
			}
			if ((candidate->flags & 2) && candidate->distance >
				(candidate->maximum_distance == 0.0f ? weights->maximum_distance : candidate->maximum_distance))
				candidate->flags &= ~2;
			if (result)
			{
				if (!candidate->alternate)
				{
					candidate->score = aim_assist_get_falloff(candidate->angle, weights->distance, candidate->distance, weights->angle);
					candidate->secondary_score = aim_assist_get_falloff(candidate->angle, weights->secondary_distance, candidate->distance, weights->secondary_angle);
					candidate->scaled_score = scale * aim_assist_get_falloff(candidate->angle, weights->scaled_distance, candidate->distance, weights->scaled_angle);
					if (candidate->score == 0.0f && candidate->secondary_score == 0.0f && candidate->scaled_score == 0.0f)
						result = false;
				}
				else
				{
					real score = aim_assist_get_falloff(candidate->angle, weights->distance, candidate->distance, weights->angle);
					candidate->score = 0.0f;
					candidate->secondary_score = 0.0f;
					candidate->scaled_score = 0.0f;
					if (score < 1.0f)
						result = false;
				}
			}
		}
		else
			result = false;
	}
	return result;
}

struct s_candidate_scale_view
{
	byte field_0[8];
	real aim_assist_scale;
};

struct s_candidate_scale_globals
{
	byte field_0[0xf4];
	s_candidate_scale_view *player_control_settings;
};

PRIVATE __forceinline s_target_link_definition *object_get_targeting_definition(long object_index)
{
	s_target_link_view *object = (s_target_link_view *)OBJECT_HEADER(object_index)->object;
	return (s_target_link_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
}

// Adds an object and each of its target markers to the list of at most 64 aiming candidates.
// @retail 0x1a5c00
long aim_assist_add_object_candidates(s_sort_weight_view const *weights, long object_index, bool alternate,
	point3f const *origin, vector3f const *direction, long count, s_sort_candidate_view *candidates)
{
	s_target_link_view *object = (s_target_link_view *)OBJECT_HEADER(object_index)->object;
	byte *definition = g_tag_instances[object->definition_index & 0xffff].bytes;
	real scale = 1.0f;
	if (((1 << object->object_type) & 3) &&
		(bool)((object_get_targeting_definition(object_index)->unit_flags >> 19) & 1))
		scale = ((s_candidate_scale_globals *)g_globals_tag)->player_control_settings->aim_assist_scale;
	if (count < 64)
	{
		s_sort_candidate_view *first_candidate = &candidates[count];
		if (aim_assist_candidate_build(object_index, alternate, NONE, NULL, NULL, NULL,
			origin, direction, first_candidate) && aim_assist_candidate_score(first_candidate, weights, scale))
			count++;
	}
	long marker_tag = *(long *)(definition + 0x38);
	if (marker_tag != NONE)
	{
		s_target_marker_table *table = (s_target_marker_table *)g_tag_instances[marker_tag & 0xffff].bytes;
		for (long marker_index = 0; marker_index < table->count; marker_index++)
		{
			s_target_marker *marker = &table->markers[marker_index];
			long name = marker->name;
			s_object_marker markers[2];
			long marker_count = object_find_markers(object_index, name, markers, 2, false);
			if (marker_count != 0)
			{
				s_object_marker *second = marker_count == 2 ? &markers[1] : NULL;
				if (count < 64 && aim_assist_candidate_build(object_index, alternate, marker_index, marker,
					&markers[0].matrix, second ? &second->matrix : NULL,
					origin, direction, &candidates[count]) &&
					aim_assist_candidate_score(&candidates[count], weights, marker->score_scale * scale))
				{
					count++;
				}
			}
		}
	}
	return count;
}

struct s_object_center_and_radius
{
	byte field_0[0x30];
	point3f bounds_center;
	real bounds_radius;
};

/* The cone test compares squared distances from the aim origin. */
PRIVATE inline real local_0(vector3f const *delta)
{
	real result = delta->i * delta->i;
	result += delta->j * delta->j;
	result += delta->k * delta->k;
	return result;
}

// Adds the objects of a chain of siblings that touch the aiming cone to the candidates. The cone reaches as
// far as distance; spread and cosine are the sine and cosine of its angle. An object's children are looked at
// only when it counts as a target itself.
// @retail 0x1a56c0
long __stdcall aim_assist_add_object_tree(s_sort_weight_view const *weights, long object_index,
	point3f const *origin, vector3f const *direction, real distance, real spread,
	real cosine, long excluded_index, short team, long count, s_sort_candidate_view *candidates)
{
	do
	{
		s_target_link_view *object = (s_target_link_view *)OBJECT_HEADER(object_index)->object;
		bool has_hostile = false;
		if (aim_assist_object_can_be_target(object_index))
		{
			s_object_center_and_radius *bounds = (s_object_center_and_radius *)OBJECT_HEADER(object_index)->object;
			real radius = bounds->bounds_radius;
			vector3f delta;
			vector3d_from_points3d(origin, &bounds->bounds_center, &delta);
			real projection = direction->j * delta.j;
			projection += direction->k * delta.k;
			projection += delta.i * direction->i;
			if (projection >= 0.0f - radius && projection <= radius + distance &&
				(radius * spread * 2.0f + projection) * projection + radius * radius >=
				local_0(&delta) * cosine * cosine &&
				aim_assist_target_is_valid(object_index, excluded_index, team, &has_hostile))
			{
				count = aim_assist_add_object_candidates(weights, object_index, has_hostile, origin, direction, count, candidates);
				if (count >= 64)
					break;
				if (object->first_child_index != NONE)
				{
					count = aim_assist_add_object_tree(weights, object->first_child_index, origin, direction,
						distance, spread, cosine, excluded_index, team, count, candidates);
					if (count >= 64)
						break;
				}
			}
		}
		object_index = object->next_sibling_index;
	}
	while (object_index != NONE);
	return count;
}

short structure_flood_from_cone(short cluster_index, real cosine, point3f const *point, vector3f const *direction,
	real maximum_distance, real scale, short maximum_count, short *clusters, short *count);
short objects_find_in_clusters(long mask, short cluster_count, short const *clusters, short maximum, long *objects);

// Collects the aiming candidates among the objects in the clusters that the cone reaches, and among all
// player units and what they ride. The marks keep an object from being looked at twice. cluster_index is the
// origin's.
// @retail 0x1a54a0
long __stdcall aim_assist_collect_candidates(s_sort_weight_view const *weights, short cluster_index,
	point3f const *origin, vector3f const *direction, long excluded_index, short team, s_sort_candidate_view *candidates)
{
	long candidate_count = 0;
	short clusters[0x200];
	long object_indices[0x800];
	real maximum_range = weights->angle > (weights->secondary_angle > weights->scaled_angle ? weights->secondary_angle : weights->scaled_angle) ? weights->angle : (weights->secondary_angle > weights->scaled_angle ? weights->secondary_angle : weights->scaled_angle);
	real cone_angle = weights->distance > (weights->secondary_distance > weights->scaled_distance ? weights->secondary_distance : weights->scaled_distance) ? weights->distance : (weights->secondary_distance > weights->scaled_distance ? weights->secondary_distance : weights->scaled_distance);
	if (!(maximum_range > 0.0f && cone_angle > 0.0f))
		goto done;
	{
		real cone_sine = sin(cone_angle);
		real cone_cosine = cos(cone_angle);
		long cluster_count = structure_flood_from_cone(cluster_index, cone_cosine, origin, direction, maximum_range, cone_sine, 0x200, clusters, NULL);
		long object_count = objects_find_in_clusters(1, cluster_count, clusters, 0x800, object_indices);
		s_record_pool_iterator player_iterator;
		g_object_masks_storage.active = true;
		player_iterator.data = g_player_records;
		player_iterator.datum_index = NONE;
		player_iterator.index = NONE;
		s_player_view *player;
		while ((player = (s_player_view *)data_iterator_next_calling(&player_iterator)) != 0)
		{
			long ancestor_index = player->unit_index;
			if (ancestor_index != NONE)
			{
				long root_index;
				do
				{
					root_index = ancestor_index;
					ancestor_index = ((s_target_link_view *)OBJECT_HEADER(ancestor_index)->object)->parent_index;
				}
				while (ancestor_index != NONE);
				long mark_index = root_index & 0xffff;
				if (g_object_masks_storage.marks[mark_index] != g_object_masks_storage.stamp)
				{
					g_object_masks_storage.marks[mark_index] = g_object_masks_storage.stamp;
					object_indices[object_count++] = root_index;
				}
			}
		}
		g_object_masks_storage.active = false;
		long i = 0;
		if (object_count > 0)
		{
			do
			{
				candidate_count = aim_assist_add_object_tree(weights, object_indices[i], origin, direction,
					maximum_range, cone_sine, cone_cosine, excluded_index, team, candidate_count, candidates);
				if (candidate_count >= 0x40)
					break;
			}
			while (++i < object_count);
		}
	}
	done:
	return candidate_count;
}

struct s_collision_test_result;
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *collision);

struct s_sight_line_collision
{
	byte field_0[0x24];
	short material_type;
	byte field_26[0x5c - 0x26];
};

PRIVATE inline long object_find_topmost_parent(long object_index)
{
	long topmost_index = NONE;
	while (object_index != NONE)
	{
		topmost_index = object_index;
		object_index = ((s_target_link_view *)OBJECT_HEADER(object_index)->object)->parent_index;
	}
	return topmost_index;
}

/* Tells whether nothing blocks the line from origin to the target's point. The two objects, each with all
   that it is attached to, do not block it. The target's radius is passed but not used. */
// @retail 0x1a67f0
byte aim_assist_line_is_clear(real radius, point3f const *origin, point3f const *target_point, long excluded_index, long target_index)
{
	s_sight_line_collision collision;
	collision.material_type = NONE;
	long target_root_index = object_find_topmost_parent(target_index);
	long excluded_root_index = object_find_topmost_parent(excluded_index);
	vector3f sight_line;
	vector3d_from_points3d(origin, target_point, &sight_line);
	return !collision_trace_line(0x16808c2d, origin, &sight_line, excluded_root_index, target_root_index, (s_collision_test_result *)&collision);
}

struct s_bsp3d;
extern s_bsp3d *g_structure_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);

struct s_leaf_cluster_view
{
	short cluster_index;
	byte field_2[6];
};

struct s_structure_leaf_table
{
	byte field_0[0x30];
	s_leaf_cluster_view *bsp_leaf_entries;
};

// Finds the best aiming candidate that nothing hides from the origin; false when there is none.
// @retail 0x1a5370
bool __stdcall aim_assist_find_best_target(s_sort_weight_view const *weights, point3f const *origin,
	vector3f const *direction, long excluded_index, short team, s_sort_candidate_view *best_candidate)
{
	bool found = false;
	s_sort_candidate_view candidates[0x40];
	long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0, (point3f *)origin);
	if (leaf_index != NONE)
	{
		short origin_cluster = ((s_structure_leaf_table *)g_loaded_level_section)->bsp_leaf_entries[leaf_index].cluster_index;
		if (origin_cluster != NONE)
		{
			long candidate_count = aim_assist_collect_candidates(weights, origin_cluster, origin, direction, excluded_index, team, candidates);
			if (candidate_count > 0)
			{
				g_aim_assist_sort_settings = (s_sort_globals *)weights;
				qsort(candidates, candidate_count, sizeof(s_sort_candidate_view), (int (__cdecl *)(void const *, void const *))aim_assist_candidate_compare);
				for (long i = 0; i < candidate_count; i++)
				{
					s_sort_candidate_view *candidate = &candidates[i];
					if (aim_assist_line_is_clear(candidate->radius, origin, &candidate->point, excluded_index, candidate->object_index))
					{
						*best_candidate = candidates[i];
						found = true;
						break;
					}
				}
			}
		}
	}
	return found;
}

// Builds a candidate anew from a stored aim target with its strengths; false when it is no longer valid.
// @retail 0x1a6a80
bool aim_assist_evaluate_target(s_object_marker_target const *target, point3f const *origin, vector3f const *direction,
	long excluded_index, short team, s_sort_candidate_view *candidate)
{
	bool result = false;

	if (target->primary_score > 0.0f || target->secondary_score > 0.0f)
	{
		long object_index;
		long marker_index;
		s_target_marker *definition;
		transform4x3f first;
		transform4x3f second;
		bool has_second;

		if (aim_target_get_marker(target, &object_index, &marker_index, &definition, &first, &second, &has_second))
		{
			bool has_hostile = false;

			if (aim_assist_target_is_valid(object_index, excluded_index, team, &has_hostile) && aim_assist_object_can_be_target(object_index))
			{
				if (aim_assist_candidate_build(object_index, has_hostile, marker_index,
					marker_index != NONE ? definition : NULL,
					marker_index != NONE ? &first : NULL,
					marker_index != NONE && has_second ? &second : NULL,
					origin, direction, candidate))
				{
					if (!has_hostile)
					{
						candidate->score = target->primary_score;
						candidate->secondary_score = target->secondary_score;
					}
					else
					{
						candidate->score = 0.0f;
						candidate->secondary_score = 0.0f;
					}
					candidate->scaled_score = 0.0f;
					if (aim_assist_line_is_clear(candidate->radius, origin, &candidate->point, excluded_index, candidate->object_index))
						result = true;
				}
			}
		}
	}
	return result;
}

struct s_aim_target
{
	long object_index;
	long marker_index;
	long player_index;
	byte field_c[0xc];
	short flags;
	byte field_1a[2];
	real primary_score;
	real secondary_score;
};

struct s_target_player_view
{
	byte field_0[0x13c];
	long player_index;
};

long camera_get_view_type(long index);
long unit_get_aiming_object(long unit_index);
bool unit_seat_transform_look_vector(long unit_index, vector3f *vector);
long object_get_controlling_parent(long object_index);

/* Chooses the aim target of a local player in a first person or following view. turn_rates gets the yaw and
   pitch rates, in radians per second, that keep the view on the moving target, and in k how strongly to apply
   them. */
// @retail 0x1a4900
void __stdcall player_find_aim_target(long user_index, s_aim_target *aim_target, vector3f *turn_rates)
{
	short view_type = (short)camera_get_view_type(user_index);

	memset(turn_rates, 0, sizeof(*turn_rates));
	aim_target->primary_score = 0.0f;
	aim_target->secondary_score = 0.0f;
	aim_target->object_index = NONE;
	aim_target->marker_index = NONE;
	aim_target->player_index = NONE;
	aim_target->flags = 0;
	if (view_type == 0 || view_type == 1)
	{
		long player_handle = NONE;

		if (user_index != NONE)
			player_handle = g_local_player_assignments->entries[user_index];

		s_player_view *player = &((s_player_view *)g_player_records->data)[player_handle & 0xffff];
		long aiming_object_index = unit_get_aiming_object(player->unit_index);
		short zoom_level = NONE;

		if (user_index != NONE)
			zoom_level = g_player_control_globals->entries[user_index].index;

		s_sort_weight_view weights;

		if (aim_assist_get_weapon_limits(aiming_object_index, zoom_level, &weights))
		{
			point3f const *camera_position = NULL;

			if (user_index != NONE && g_scenario_loaded_structure != NONE)
				camera_position = &g_camera_observer_cameras[user_index].state.position;

			long excluded_index = object_get_controlling_parent(aiming_object_index);
			long view_player_handle = NONE;

			if (user_index != NONE)
				view_player_handle = g_local_player_assignments->entries[user_index];

			s_view_angles const *view_angles = &g_player_control_globals->entries[user_index].angles;
			real pitch_cosine = (real)cos(view_angles->pitch);
			s_player_view *view_player = &((s_player_view *)g_player_records->data)[view_player_handle & 0xffff];
			vector3f aim_direction;

			aim_direction.i = (real)cos(view_angles->yaw) * pitch_cosine;
			aim_direction.j = (real)sin(view_angles->yaw) * pitch_cosine;
			aim_direction.k = (real)sin(view_angles->pitch);
			if (view_player->unit_index != NONE)
				unit_seat_transform_look_vector(view_player->unit_index, &aim_direction);

			s_sort_candidate_view candidate;

			if (aim_assist_find_best_target(&weights, camera_position, &aim_direction, excluded_index, player->team, &candidate))
			{
				aim_target->primary_score = candidate.score;
				aim_target->secondary_score = candidate.secondary_score;
				turn_rates->k = (weights.flags & 2) ? 1.0f : candidate.scaled_score;

				vector3f own_velocity;
				vector3f target_velocity;

				aim_assist_get_object_velocity(player->unit_index, &own_velocity);
				aim_assist_get_object_velocity(candidate.object_index, &target_velocity);

				vector3f const *offset = &candidate.offset;
				vector3f relative;

				vector3d_from_points3d((point3f const *)&own_velocity, (point3f const *)&target_velocity, &relative);

				real planar_distance_squared = offset->i * offset->i + offset->j * offset->j;

				if (planar_distance_squared > 0.0001f)
				{
					real planar_distance = (real)sqrt(planar_distance_squared);

					real planar_dot = offset->i * relative.i + offset->j * relative.j;

					turn_rates->i = (offset->i * relative.j - offset->j * relative.i) / planar_distance_squared;
					turn_rates->j = (relative.k * planar_distance - planar_dot / planar_distance * offset->k) /
						(offset->k * offset->k + planar_distance_squared);
				}
				else
				{
					turn_rates->i = 0.0f;
					turn_rates->j = 0.0f;
				}
				if (aim_target->primary_score > 0.0f || aim_target->secondary_score > 0.0f || candidate.alternate)
				{
					aim_target->object_index = candidate.object_index;
					aim_target->marker_index = candidate.marker_index;
				}
				if (aim_target->object_index != NONE)
				{
					s_object_header *target_header = OBJECT_HEADER(aim_target->object_index);

					if ((1 << target_header->type) & 3)
						aim_target->player_index = ((s_target_player_view *)target_header->object)->player_index;
				}
			}
		}
	}
}

struct s_entry_pair;
#include "vector_magnitudes.h"
bool vector3f_limit_to_cone(vector3f const *a, vector3f *out, vector3f const *b, real sine, real cosine);
short camera_compute_pose(long unit_index, point3f *position, vector3f *forward);
long object_get_root(long object_index);

static inline void vector3f_interpolate(vector3f const *a, vector3f const *b, real t, vector3f *result)
{
	real s = 1.0f - t;

	result->i = a->i * s + b->i * t;
	result->j = a->j * s + b->j * t;
	result->k = a->k * s + b->k * t;
}

struct s_unit_zoom_view
{
	byte field_0[0x240];
	char magnification_step;
};

struct s_view_ray_collision
{
	byte field_0[8];
	point3f point;
	byte field_14[0x24 - 0x14];
	short material_type;
	byte field_26[0x5c - 0x26];
};

// Turns a player's shot from point to what the view points at, up to 128 world units away, bent toward the
// aim target by its strength; primary picks the strength of the first or the second weapon. The shot of a
// seated player stays within the weapon's outer angle. In the game modes 4 and 5 a target with flag bit 1
// gives the point itself. true when the shot goes fully to the target.
// @retail 0x1a4c00
bool player_adjust_shot_direction(long player_index, s_entry_pair *pair, bool primary, point3f *point, vector3f *direction)
{
	bool result = false;
	s_object_marker_target const *target = (s_object_marker_target const *)pair;
	s_player_view *player = &((s_player_view *)g_player_records->data)[player_index & 0xffff];
	long unit_index = unit_get_aiming_object(player->unit_index);
	long mode = g_current_game_options->mode;

	if (mode >= 4 && mode <= 5 && (target->flags & 2))
	{
		vector3d_from_points3d(point, &target->point, direction);
		vector3f_normalize_get_length(direction);
		result = true;
		goto done;
	}

	{
		real distance;
		s_sort_weight_view weights;

		short selection = ((s_unit_zoom_view *)OBJECT_HEADER(unit_index)->object)->magnification_step;
		if (!aim_assist_get_weapon_limits(unit_index, selection, &weights))
			goto done;

		point3f position;
		vector3f forward;

/* The call is kept out of line to match the original's code. */
#pragma inline_depth(0)
		camera_compute_pose(player->unit_index, &position, &forward);
#pragma inline_depth()

		vector3f target_direction = *direction;
		real fraction = 0.0f;
		long target_index = NONE;

		{
			s_sort_candidate_view candidate;

			if (aim_assist_evaluate_target(target, &position, &forward, player->unit_index, player->team, &candidate) && !candidate.alternate)
			{
				vector3d_from_points3d(point, &candidate.point, &target_direction);
				if (vector3f_normalize_get_length(&target_direction) == 0.0f)
					target_direction = *direction;
				fraction = primary ? candidate.score : candidate.secondary_score;
				target_index = candidate.object_index;
			}
		}
		vector3f aim_direction;
		{
			s_view_ray_collision collision;

			collision.material_type = NONE;
			{
				point3f unit_position;

				object_get_world_position(unit_index, &unit_position);
				real dx = unit_position.x - position.x;
				real dy = unit_position.y - position.y;
				real dz = unit_position.z - position.z;
				distance = (real)sqrt(dz * dz + dy * dy + dx * dx);
			}
			{
				vector3f offset = forward;

				vector3f_normalize_get_length(&offset);
				offset.i *= distance;
				offset.j *= distance;
				offset.k *= distance;
				position.x += offset.i;
				position.y += offset.j;
				position.z += offset.k;
			}

			vector3f ray;

			ray.i = forward.i * 128.0f;
			ray.j = forward.j * 128.0f;
			ray.k = forward.k * 128.0f;
			collision_trace_line(0x2480000f, &position, &ray, object_get_root(unit_index), NONE, (s_collision_test_result *)&collision);
			vector3d_from_points3d(point, &collision.point, &aim_direction);
		}
		if (vector3f_normalize_get_length(&aim_direction) == 0.0f)
			aim_direction = *direction;

		bool accepted;
		{
			vector3f result_direction;
			vector3f_interpolate(&aim_direction, &target_direction, fraction, &result_direction);

			real length_squared = length_sq3f(&result_direction);

			if (length_squared != 0.0f)
			{
				scale_vector_by_double(&result_direction, 1.0f / sqrt(length_squared), &result_direction);
			}
			if (player_is_seated(player_index))
			{
				accepted = !vector3f_limit_to_cone(&result_direction, direction, direction, (real)sin(weights.outer_distance), (real)cos(weights.outer_distance));
			}
			else
			{
				*direction = result_direction;
				accepted = true;
			}
		}
		if (fraction >= 1.0f && accepted)
		{
			result = true;
			player->last_shot_target_index = target_index;
			player->last_shot_target_time = g_game_time_globals->game_time;
		}
	}
done:
	return result;
}
