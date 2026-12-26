// @flags /O2 /arch:SSE /Gr
/* Aim assistance rates targets by angle and distance to guide the player's turn and shots.
   AI actors choose child behaviors using tables, timers and requests. The behavior stack is in actor_behavior.cpp.
   Start at player_find_aim_target near the end for aiming and actor_behavior_run_decision_step for behavior. */
#include "collision_flags.h"
#include "object_kinds.h"
#include "object_masks_storage.h"
#include "bit_vector.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "aim_assist_and_behavior_choice.h"
#include "player_control_gamepad_input.h"
#include "unit_aim_target.h"
#include "havok_components.h"
#include "mouse_aim.h"
#include "object_markers.h"
#include "vector_products.h"
#include "squads.h"

#include "actor_behavior_command_script.h"
#include "bipeds.h"
#include "actor_behavior.h"
#include "command_scripts.h"
#include "object_queries.h"
#include "simulation_entity_create.h"
#include "biped_airborne.h"
#include "moving_platform_velocity.h"
#include "sequence_window_and_falloff.h"
#include "clamped_arccosine.h"
#include "render_light_setup.h"
#include "weapons.h"
#include "unit_object_type.h"
#include "game_allegiances.h"
#include "structure_cluster_portals.h"
#include "collision_queries.h"
#include "structure_location.h"
#include "camera_modes.h"
#include "vector_basis_and_quaternion.h"

enum
{
	k_actor_behavior_request_limit = 3,
	k_actor_behavior_class_count = 0x14,
	k_behavior_child_node_pool_size = 0x898,
	k_behavior_group_child_limit = 50,
	k_behavior_stack_depth = 4,
	k_actor_behavior_timer_count = 14,
	_behavior_timer_group_start_tick = -2
};

enum
{
	_behavior_handler_trigger = 0,
	_behavior_handler_group = 1,
	_behavior_handler_action = 2
};

enum
{
	_insertion_first = 0,
	_insertion_before = 1,
	_insertion_replace = 2,
	_insertion_after = 3,
	_insertion_last = 4
};

enum
{
	_linked_request_before = 0,
	_linked_request_replace = 1,
	_linked_request_after = 2
};

enum
{
	_behavior_priority_none = 0,
	_behavior_priority_minimum = 1,
	_behavior_priority_high = 3
};

enum
{
	_biped_physics_walking = 1,
	_weapon_tracking_lock_on = 1,
	_weapon_tracking_homing = 2,
	_simulation_distributed_client = 4,
	_simulation_distributed_authority = 5,
	k_target_marker_limit = 2,
	k_aim_assist_candidate_limit = 64,
	k_maximum_objects = 0x800,
	k_object_partition_colliding_mask = 1
};

#define k_object_header_pending_deletion_flag 0x10
#define k_object_visibility_hidden_flag 1
#define k_object_motion_at_rest_flag 1
#define k_object_attached_part_bit 26
#define k_unit_uses_player_aim_assist_scale_bit 19
#define k_unit_no_aim_assist_bit 21
#define k_vehicle_aim_assist_without_team_bit 21
#define k_weapon_aim_assist_requires_zoom_bit 5
#define k_aim_limits_tracking_lock_on_flag 8
#define k_aim_limits_tracking_homing_flag 0x10
#define k_aim_limits_ready_to_lock_on_flag 0x20
#define k_candidate_can_lock_on_flag 1
#define k_candidate_can_home_flag 2
#define k_biped_allows_lock 1
#define k_biped_homing_mask 6
#define k_marker_homing_mask 0x12
#define k_behavior_state_on_foot_shift 0
#define k_behavior_state_driver_shift 1
#define k_behavior_state_passenger_shift 2
#define k_behavior_state_movement_bit_shift 10
#define k_minimum_aim_capsule_radius 0.0001f
#define k_minimum_aim_planar_distance_squared 0.0001f
#define k_untrackable_score_penalty 0.5f
#define k_shot_view_ray_length 128.0f

/* Records of the game, with only the fields that this file uses. */

struct s_aim_object
{
	long definition_index;
	dword visibility_flags;
	byte unknown08[0x2b0 - 8];
	real camouflage_strength;
};

struct s_aim_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_aim_object *object;
};

struct s_aim_player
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
	dword enabled_types[k_behavior_type_mask_words];
};

/* The comparison uses these fields of an aiming candidate (s_sort_candidate_view). */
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

#define OBJECT_HEADER(index) (&((s_aim_object_header *)g_object_headers->data)[(index) & 0xffff])

/* The behaviors requested for each group in this decision step: up to three rows with one entry for each
   group, how many of them a group has, and one bit for each group that has any. */
s_candidate_table g_actor_behavior_requests[k_actor_behavior_request_limit];
byte g_actor_behavior_request_counts[0x84];
dword g_actor_behavior_requested_groups[k_behavior_type_mask_words];
s_aim_assist_weapon_limits const *g_aim_assist_sort_settings;
s_flag_bits g_actor_behavior_default_types;

#define ACTION_ID_VALID(id) ((id) >= 0 && (id) < k_slot_type_count)

/* Each bit allows the deciding actor to use one behavior type. */
PRIVATE __forceinline bool action_type_bit_set(short behavior_type)
{
	return (g_actor_behavior_allowed_types[behavior_type >> (long)k_behavior_type_word_shift] &
		(1 << (behavior_type & k_behavior_type_bit_mask))) != 0;
}

/* Whether a behavior may run now: it has not been refused in this decision step, its handler allows the
   actor's state, and the actor may use its type. */
#define ACTION_HANDLER_ENABLED(id) \
	(g_actor_behavior_handler_table[id]->disabled_decision_stamp != g_actor_behavior_decision_stamp && (g_actor_behavior_handler_table[id]->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask && action_type_bit_set(id))

// Tells whether a biped, vehicle or machine is shown and, if it is a unit, not fully camouflaged.
// @retail 0x1a58b0
bool aim_assist_object_can_be_target(long object_index)
{
	s_aim_object_header *header = (s_aim_object_header *)(g_object_headers->data + (object_index & 0xffff) * sizeof(s_aim_object_header));
	s_aim_object *object = header->object;

	if (((1 << header->type) & (k_object_unit_mask | k_object_machine_flag)) && !(header->flags & k_object_header_pending_deletion_flag) && !(object->visibility_flags & k_object_visibility_hidden_flag))
	{
		if (!((1 << header->type) & k_object_unit_mask) || 1.0f > object->camouflage_strength)
			return true;
	}
	return false;
}

void capsule_find_point_nearest_line(vector3f const *capsule_axis, vector3f const *line_direction, point3f *out, point3f const *line_origin, point3f const *capsule_origin, real radius);

/* Finds the point in the biped's aim capsule nearest the line from origin along direction.
   Returns false if the radius is at most 0.0001. */
// @retail 0x1a62e0
bool aim_assist_get_biped_point(long object_index, point3f const *origin, vector3f const *direction, point3f *out)
{
	point3f bottom;
	vector3f axis;
	real radius;
	bool result = false;
	biped_get_autoaim_capsule(&bottom, &axis, object_index, &radius);
	if (radius > k_minimum_aim_capsule_radius)
	{
		capsule_find_point_nearest_line(&axis, direction, out, origin, &bottom, radius);
		result = true;
	}
	return result;
}

// Finds the point of a capsule nearest to a line: the nearest point of its axis, moved toward the line by at
// most the radius. The capsule runs from capsule_origin along capsule_axis; the line runs from line_origin
// along the unit vector line_direction.
// @retail 0x1a6340
void capsule_find_point_nearest_line(vector3f const *capsule_axis, vector3f const *line_direction, point3f *out, point3f const *line_origin, point3f const *capsule_origin, real radius)
{
	vector3f axis_line_cross;
	cross3f(capsule_axis, line_direction, &axis_line_cross);
	real cross_length_squared = axis_line_cross.i * axis_line_cross.i + axis_line_cross.k * axis_line_cross.k + axis_line_cross.j * axis_line_cross.j;

	if (cross_length_squared > 0.0f)
	{
		vector3f origin_offset;
		vector3d_from_points3d(capsule_origin, line_origin, &origin_offset);
		vector3f offset_line_cross;
		cross3f(&origin_offset, line_direction, &offset_line_cross);
		real axis_fraction = offset_line_cross.j * axis_line_cross.j;
		axis_fraction += offset_line_cross.k * axis_line_cross.k;
		axis_fraction += offset_line_cross.i * axis_line_cross.i;
		axis_fraction /= cross_length_squared;

		axis_fraction = 0.0f > axis_fraction ? 0.0f : axis_fraction > 1.0f ? 1.0f : axis_fraction;
		out->x = capsule_axis->i * axis_fraction + capsule_origin->x;
		out->y = axis_fraction * capsule_axis->j + capsule_origin->y;
		out->z = capsule_axis->k * axis_fraction + capsule_origin->z;
	}
	else
	{
		*out = *capsule_origin;
	}

	real delta_x = out->x - line_origin->x;
	real delta_z = out->z - line_origin->z;
	real delta_y = out->y - line_origin->y;
	real dot = line_direction->k * delta_z;
	dot += line_direction->i * delta_x;
	dot += delta_y * line_direction->j;
	real negative_dot = 0.0f - dot;
	vector3f perpendicular;

	perpendicular.i = line_direction->i * negative_dot + delta_x;
	perpendicular.j = negative_dot * line_direction->j + delta_y;
	perpendicular.k = line_direction->k * negative_dot + delta_z;
	real perpendicular_length_squared = perpendicular.k * perpendicular.k + perpendicular.j * perpendicular.j + perpendicular.i * perpendicular.i;

	if (perpendicular_length_squared > radius * radius)
	{
		scale_vector_by_double(&perpendicular, radius / sqrt(perpendicular_length_squared), &perpendicular);
	}
	out->x = out->x - perpendicular.i;
	out->y = out->y - perpendicular.j;
	out->z = out->z - perpendicular.k;
}

// Finds the point of a sphere nearest to a line: the center moved toward the line by at most the radius.
// The line runs from line_origin along the unit vector line_direction.
// @retail 0x1a65b0
void sphere_find_point_nearest_line(vector3f const *line_direction, point3f *out, point3f const *center, point3f const *line_origin, real radius)
{
	*out = *center;

	vector3f delta;
	vector3d_from_points3d(line_origin, out, &delta);
	real dot = line_direction->j * delta.j;
	dot += line_direction->i * delta.i;
	dot += line_direction->k * delta.k;
	real negative_dot = 0.0f - dot;
	vector3f perpendicular;

	perpendicular.i = line_direction->i * negative_dot + delta.i;
	perpendicular.j = line_direction->j * negative_dot + delta.j;
	perpendicular.k = line_direction->k * negative_dot + delta.k;
	real perpendicular_length_squared = perpendicular.k * perpendicular.k + perpendicular.j * perpendicular.j + perpendicular.i * perpendicular.i;

	if (perpendicular_length_squared > radius * radius)
	{
		scale_vector_by_double(&perpendicular, radius / sqrt(perpendicular_length_squared), &perpendicular);
	}
	out->x = out->x - perpendicular.i;
	out->y = out->y - perpendicular.j;
	out->z = out->z - perpendicular.k;
}

// Orders two aiming candidates for sorting the best first: by the three strengths, then the smaller distance
// and angle, then an enemy before others, then the object index. For a weapon that is ready to lock on or
// tracks in homing mode, a candidate that it cannot track loses 0.5 of its first strength.
// @retail 0x1a66f0
int __cdecl aim_assist_candidate_compare(s_sort_element const *a, s_sort_element const *b)
{
	real score_a = a->primary_score;
	real score_b = b->primary_score;

	// Penalize targets the primary weapon cannot track.
	if (g_aim_assist_sort_settings)
	{
		dword flags = g_aim_assist_sort_settings->flags;

		if (flags & k_aim_limits_ready_to_lock_on_flag)
		{
			if (!(a->tracking_flags & k_candidate_can_lock_on_flag))
				score_a -= k_untrackable_score_penalty;
			if (!(b->tracking_flags & k_candidate_can_lock_on_flag))
				score_b -= k_untrackable_score_penalty;
		}
		if (flags & k_aim_limits_tracking_homing_flag)
		{
			if (!(a->tracking_flags & k_candidate_can_home_flag))
				score_a -= k_untrackable_score_penalty;
			if (!(b->tracking_flags & k_candidate_can_home_flag))
				score_b -= k_untrackable_score_penalty;
		}
	}

	// Shot assistance takes priority over help turning the view.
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
	// Prefer closer targets, then smaller turns, then enemies.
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
bool __fastcall player_is_seated_or_has_no_unit(long player_index)
{
	bool result = true;
	long unit_index = ((s_aim_player *)g_player_records->data)[player_index & 0xffff].unit_index;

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
// of kind _insertion_before, which is not handled here, holds back all that follow it.
// @retail 0x1a6ea0
short actor_behavior_merge_children(s_action_node **out, s_candidate_list *list, s_action_node *nodes, short node_count)
{
	short last_node_key = g_actor_behavior_result_none;
	short override_index = 0;
	short out_count = 0;
	short node_index = 0;
	short count = 0;

	if (list)
		count = list->count;

	do
	{
		s_candidate_entry *entry = 0;

		// Only the next class override can claim this position.
		if (override_index < count)
		{
			entry = &list->entries[override_index];
			switch (entry->kind)
			{
			case _insertion_first:
				break;
			case _insertion_before:
				// This override blocks itself and all later overrides.
				entry = 0;
				break;
			case _insertion_after:
				if (last_node_key != entry->key)
					entry = 0;
				break;
			case _insertion_replace:
				if (nodes[node_index].type == entry->key)
					node_index++;
				else
					entry = 0;
				break;
			case _insertion_last:
				if (node_index < node_count)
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
			override_index++;
		}
		else
		{
			// Later overrides can follow the last original child kept.
			if (node_index >= node_count)
				break;
			out[out_count] = &nodes[node_index];
			last_node_key = nodes[node_index].type;
			node_index++;
		}
		out_count++;
	}
	while (out_count < k_behavior_group_child_limit);
	return out_count;
}

// Marks the handlers of all behaviors the actor runs now with a new stamp.
// @retail 0x1a6f70
void actor_behavior_stamp_running(long owner_index)
{
	s_actor_view *owner = actor_get(owner_index);
	long stamp = ++g_actor_behavior_running_stamp;
	short level = 0;

	if (owner->current >= 0)
	{
		do
		{
			short type = owner->slots[level].type;

			if (ACTION_ID_VALID(type))
				g_actor_behavior_handler_table[type]->running_stamp = stamp;
			level++;
		}
		while (level <= owner->current);
	}
}

// Asks whether the running child of a group goes on, ends or hands over to another behavior. out gets the
// type that runs on or takes over, or NONE. A child that asks to stop or switch gets state 1 (stopped).
// @retail 0x1a7030
short actor_behavior_evaluate_child(long owner_index, short slot_index, long argument, short *out)
{
	s_actor_view *owner = actor_get(owner_index);
	s_slot *slot = &owner->slots[slot_index];
	s_slot *child_slot = &owner->slots[slot_index + 1];
	short result = g_actor_behavior_result_none;
	short selected = NONE;

	if (child_slot->state == _slot_running && ACTION_ID_VALID(child_slot->type) && slot->child_index != NONE && ACTION_HANDLER_ENABLED(child_slot->type))
	{
		s_slot_handler *handler = g_actor_behavior_handler_table[child_slot->type];
		short evaluation_result;

		// Without a decision from its handler, the child continues.
		if (handler->evaluate_argument)
			evaluation_result = handler->evaluate_argument(owner_index, child_slot, argument);
		else
			evaluation_result = g_actor_behavior_result_continue;

		if (evaluation_result == g_actor_behavior_result_continue)
		{
			selected = child_slot->type;
			result = evaluation_result;
		}
		else
		{
			// The child stops even if its replacement cannot run.
			child_slot->state = _slot_stopped;
			if (ACTION_ID_VALID(evaluation_result))
			{
				if (ACTION_HANDLER_ENABLED(evaluation_result))
				{
					selected = evaluation_result;
					result = evaluation_result;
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
				// An ordinary stop leaves the group free to choose again.
				if (evaluation_result == g_actor_behavior_result_abort)
					result = evaluation_result;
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

PRIVATE __forceinline void behavior_node_insert_after(s_action_node *element, s_action_node *node)
{
	node->next = element->next;
	element->next = node;
	node->order = _linked_request_before;
}

/* Inserts the request before any other request of the same or higher order. */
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

// Links the behaviors requested for a group to its children. Returns true even if no request finds its child. kind in
// s_candidate_entry says where each one goes. The order of a linked behavior says when
// actor_behavior_choose_best_child looks at it: 0 before the child, 1 in place of it, 2 after it.
// @retail 0x1a71f0
bool actor_behavior_link_requests(short count, short group_type, s_action_node **list)
{
	bool result = false;

	if (g_actor_behavior_requested_groups[group_type >> (long)k_behavior_type_word_shift] &
		(1 << (group_type & k_behavior_type_bit_mask)))
	{
		result = true;
		short reset_index;

		// Discard request links left by earlier decisions.
		for (reset_index = 0; reset_index < count; reset_index++)
			list[reset_index]->next = 0;

		long row;

		for (row = 0; row < g_actor_behavior_request_counts[group_type]; row++)
		{
			s_candidate_entry *entry = &g_actor_behavior_requests[row].entries[group_type];
			s_action_node *node = &entry->node;

			// Requests to go first or last need no match.
			if (entry->kind == _insertion_first)
			{
				behavior_node_insert_after(list[0], node);
			}
			else if (entry->kind == _insertion_last)
			{
				behavior_node_insert_by_order(list[count - 1], node, _linked_request_after);
			}
			else
			{
				short child_index;

				// Only the first matching child gets the request.
				for (child_index = 0; child_index < count; child_index++)
				{
					s_action_node *element = list[child_index];

					if (element->type == entry->key)
					{
						if (entry->kind == _insertion_before)
							behavior_node_insert_after(element, &entry->node);
						else if (entry->kind == _insertion_replace)
							behavior_node_insert_by_order(element, &entry->node, _linked_request_replace);
						else if (entry->kind == _insertion_after)
							behavior_node_insert_by_order(element, &entry->node, _linked_request_after);
						break;
					}
				}
			}
		}
	}
	return result;
}

/* For each behavior group and actor type, actor_behavior_tables_initialize records the first index
   in g_actor_behavior_child_nodes and the number of children. */
struct s_action_table_entry
{
	short index;
	char count;
	byte unknown03;
};

s_action_table_entry g_actor_behavior_children_table[k_slot_type_count][k_actor_behavior_class_count];
s_action_node *g_actor_behavior_child_nodes[k_behavior_child_node_pool_size];

/* The extra children that each of the 20 actor types gives to the behavior groups, by the group's type.
   An entry that puts the type NONE in place of a child takes that child out. */
#define CANDIDATE(kind, key, node_key, timer_index, delay_seconds) { kind, key, { node_key, 1, timer_index, { 0 }, delay_seconds, 0, 0 } }

s_candidate_entry g_actor_behavior_elite_root_overrides_table[1] = { CANDIDATE(_insertion_after, _behavior_cover_group, _behavior_group_assault, NONE, 0.0f) };
s_candidate_entry g_actor_behavior_elite_standby_overrides_table[1] = { CANDIDATE(_insertion_first, NONE, _behavior_provoke_ally, NONE, 0.0f) };
s_candidate_list g_actor_behavior_elite_override_lists_table[2] = { { _behavior_top, { 0 }, g_actor_behavior_elite_root_overrides_table, 1 }, { _behavior_standby, { 0 }, g_actor_behavior_elite_standby_overrides_table, 1 } };
s_candidate_entry g_actor_behavior_grunt_root_overrides_table[1] = { CANDIDATE(_insertion_after, _behavior_cover_group, _behavior_group_assault, NONE, 0.0f) };
s_candidate_entry g_actor_behavior_grunt_standby_overrides_table[1] = { CANDIDATE(_insertion_first, NONE, _behavior_provoke_ally, NONE, 0.0f) };
s_candidate_entry g_actor_behavior_grunt_combat_overrides_table[1] = { CANDIDATE(_insertion_first, NONE, _behavior_deploy_weapon, NONE, 0.0f) };
s_candidate_list g_actor_behavior_grunt_override_lists_table[3] = { { _behavior_top, { 0 }, g_actor_behavior_grunt_root_overrides_table, 1 }, { _behavior_standby, { 0 }, g_actor_behavior_grunt_standby_overrides_table, 1 }, { _behavior_combat, { 0 }, g_actor_behavior_grunt_combat_overrides_table, 1 } };
s_candidate_entry g_actor_behavior_jackal_root_overrides_table[1] = { CANDIDATE(_insertion_after, _behavior_command_script, _behavior_hold_formation, NONE, 0.0f) };
s_candidate_list g_actor_behavior_jackal_override_lists_table[1] = { { _behavior_top, { 0 }, g_actor_behavior_jackal_root_overrides_table, 1 } };
s_candidate_entry g_actor_behavior_bugger_cover_overrides_table[1] = {
	CANDIDATE(_insertion_first, NONE, _behavior_cover_wait, _behavior_timer_group_start_tick, k_group_start_unused_delay)
};
s_candidate_entry g_actor_behavior_bugger_standby_overrides_table[1] = { CANDIDATE(_insertion_first, NONE, _behavior_point_circuit, NONE, 0.0f) };
s_candidate_list g_actor_behavior_bugger_override_lists_table[2] = { { _behavior_cover_group, { 0 }, g_actor_behavior_bugger_cover_overrides_table, 1 }, { _behavior_standby, { 0 }, g_actor_behavior_bugger_standby_overrides_table, 1 } };
s_candidate_entry g_actor_behavior_marine_combat_overrides_table[1] = { CANDIDATE(_insertion_first, NONE, _behavior_deploy_weapon, NONE, 0.0f) };
s_candidate_list g_actor_behavior_marine_override_lists_table[1] = { { _behavior_combat, { 0 }, g_actor_behavior_marine_combat_overrides_table, 1 } };
s_candidate_entry g_actor_behavior_flood_root_overrides_table[2] = { CANDIDATE(_insertion_first, NONE, _behavior_release_creature, NONE, 0.0f), CANDIDATE(_insertion_replace, _behavior_cover_group, _behavior_group_assault, NONE, 0.0f) };
s_candidate_entry g_actor_behavior_flood_search_overrides_table[1] = { CANDIDATE(_insertion_replace, _behavior_hold_position, NONE, NONE, 0.0f) };
s_candidate_list g_actor_behavior_flood_override_lists_table[2] = { { _behavior_top, { 0 }, g_actor_behavior_flood_root_overrides_table, 2 }, { _behavior_joint_search, { 0 }, g_actor_behavior_flood_search_overrides_table, 1 } };
s_candidate_entry g_actor_behavior_sentinel_root_overrides_table[1] = { CANDIDATE(_insertion_first, NONE, _behavior_choose_weapon, NONE, 0.0f) };
s_candidate_entry g_actor_behavior_sentinel_combat_overrides_table[1] = { CANDIDATE(_insertion_replace, _behavior_melee, _behavior_vehicle_melee, NONE, 0.0f) };
s_candidate_list g_actor_behavior_sentinel_override_lists_table[2] = { { _behavior_top, { 0 }, g_actor_behavior_sentinel_root_overrides_table, 1 }, { _behavior_combat, { 0 }, g_actor_behavior_sentinel_combat_overrides_table, 1 } };
s_candidate_entry g_actor_behavior_juggernaut_root_overrides_table[1] = { CANDIDATE(_insertion_replace, _behavior_cover_group, _behavior_taunt, NONE, 0.0f) };
s_candidate_list g_actor_behavior_juggernaut_override_lists_table[1] = { { _behavior_top, { 0 }, g_actor_behavior_juggernaut_root_overrides_table, 1 } };

#undef CANDIDATE

struct s_candidate_group
{
	s_candidate_list *lists;
	short count;
	byte unknown06[2];
};

s_candidate_group g_actor_behavior_overrides_table[k_actor_behavior_class_count] =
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
	short behavior_class;

	for (behavior_class = 0; behavior_class < k_actor_behavior_class_count; behavior_class++)
	{
		s_candidate_list *lists[k_slot_type_count];
		short override_index;
		short type;

		memset(lists, 0, sizeof(lists));
		for (override_index = 0; override_index < g_actor_behavior_overrides_table[behavior_class].count; override_index++)
			lists[g_actor_behavior_overrides_table[behavior_class].lists[override_index].type] = &g_actor_behavior_overrides_table[behavior_class].lists[override_index];
		for (type = 0; type < k_slot_type_count; type++)
		{
			s_slot_handler_1 *handler = (s_slot_handler_1 *)g_actor_behavior_handler_table[type];

			if (handler && handler->head.kind == _behavior_handler_group)
			{
				s_action_node *nodes[k_behavior_group_child_limit];
				short count = actor_behavior_merge_children(nodes, lists[type], (s_action_node *)handler->children, (short)handler->child_count);

				g_actor_behavior_children_table[type][behavior_class].index = node_index;
				g_actor_behavior_children_table[type][behavior_class].count = (char)count;
				if (count > 0)
				{
					memcpy(&g_actor_behavior_child_nodes[node_index], nodes, count * sizeof(s_action_node *));
					node_index += count;
				}
			}
			else
			{
				g_actor_behavior_children_table[type][behavior_class].index = NONE;
				g_actor_behavior_children_table[type][behavior_class].count = 0;
			}
		}
	}
}

// Gets the children of a group for the owner's actor type, with the behaviors requested for it linked in.
// Ignore the request links when has_requests is false. They may belong to an earlier decision.
// @retail 0x1a73c0
s_action_node **actor_behavior_get_children(long owner_index, short group_type, bool *has_requests, short *count)
{
	s_actor_view *owner = actor_get(owner_index);
	s_slot_handler const &handler = *g_actor_behavior_handler_table[group_type];
	s_action_node **nodes = &g_actor_behavior_child_nodes[g_actor_behavior_children_table[group_type][owner->behavior_class].index];
	short node_count = g_actor_behavior_children_table[group_type][owner->behavior_class].count;

	*has_requests = actor_behavior_link_requests(node_count, handler.index, nodes);
	*count = node_count;
	return nodes;
}

/* The priority check reads these fields at the start of each s_action_node. */
struct s_action_request
{
	short id;
	byte unknown02[2];
	short timer;
	byte unknown06[2];
	real seconds;
};

/* The group's slot records the tick when the group started. */
struct s_action_context
{
	byte unknown00[8];
	long time;
};

// Returns NONE and priority 0 for a blocked child. A trigger (kind 0) can select a behavior at priority 3.
// Timer -2 allows only the group's starting tick. Actor timers 0 to 13 require more than the specified
// delay since the last evaluation. Evaluation resets the timer even if another child wins.
// @retail 0x1a7430
void actor_behavior_get_child_priority(long owner_index, s_action_request *request, short *out_id, short *out_priority, s_action_context *context, long argument)
{
	short id = request->id;

	*out_id = NONE;
	*out_priority = _behavior_priority_none;
	if (!ACTION_ID_VALID(id))
		return;

	s_slot_handler *handler = g_actor_behavior_handler_table[id];

	// Respect earlier refusals, the actor's state and its style.
	if (g_actor_behavior_handler_table[id]->disabled_decision_stamp == g_actor_behavior_decision_stamp ||
		(g_actor_behavior_state_mask & handler->mask) != g_actor_behavior_state_mask ||
		!(g_actor_behavior_allowed_types[id >> (long)k_behavior_type_word_shift] &
			(1 << (id & k_behavior_type_bit_mask))))
		return;

	s_actor_view *owner = actor_get(owner_index);
	short timer = request->timer;
	s_game_time_globals *time = g_game_time_globals;

	// Timers limit checks to group startup or enforce a delay.
	if (timer != NONE)
	{
		if (timer == _behavior_timer_group_start_tick && context->time == time->game_time)
		{
		}
		else if (request->timer >= 0 && request->timer < k_actor_behavior_timer_count)
		{
			long last_time = owner->times[timer];

			if (last_time != NONE && !((real)(time->game_time - last_time) * g_game_time_globals->seconds_per_tick > request->seconds))
				return;
		}
		else
		{
			return;
		}
	}

	// A trigger proposes another behavior at high priority.
	if (handler->kind == _behavior_handler_trigger)
	{
		short result = ((s_slot_handler_0 *)handler)->query(owner_index, argument);

		if (ACTION_ID_VALID(result) && ACTION_HANDLER_ENABLED(result))
		{
			*out_id = result;
			*out_priority = _behavior_priority_high;
		}
	}
	else
	{
		*out_id = id;
		if (handler->priority)
			*out_priority = handler->priority(owner_index);
		else
			*out_priority = _behavior_priority_none;
	}

	// Even a losing child restarts its timer.
	timer = request->timer;
	if (timer >= 0 && timer < k_actor_behavior_timer_count)
		owner->times[timer] = g_game_time_globals->game_time;
}

// Returns the bits of the actor's state: one for its alert state, and bit 12 for a passenger, bit 11 for a
// driver or bit 10 for any other.
// @retail 0x1a7ad0
dword actor_behavior_get_state_mask(long owner_index)
{
	s_actor_view *owner = actor_get(owner_index);
	long seat_shift = k_behavior_state_on_foot_shift;

	if (owner->is_passenger)
		seat_shift = k_behavior_state_passenger_shift;
	else if (owner->is_driver)
		seat_shift = k_behavior_state_driver_shift;
	return (1 << owner->alert_state_low_byte) | ((1 << (byte)seat_shift) << k_behavior_state_movement_bit_shift);
}

// Starts with the command script's style override, the squad's allowed types or all types, in that order.
// A vehicle style restricts this set unless the actor is in a boarding seat. Without an applicable vehicle
// style, the character's own style restricts the set if present.
// @retail 0x1a7b30
void actor_behavior_get_allowed_types(long owner_index, s_flag_bits *result)
{
	s_actor_view *owner = actor_get(owner_index);
	s_tag_instance *tags = g_tag_instances;
	s_definition_view *command_script;
	long command_script_index = owner->first_command_script_index;

	if (command_script_index != NONE && (command_script = (s_definition_view *)(g_command_scripts->data + (command_script_index & 0xffff) * sizeof(s_definition_view)))->has_style_override)
	{
		s_type_mask_definition *mask = (s_type_mask_definition *)tags[command_script->style_tag_index & 0xffff].bytes;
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
		s_aim_object *object = OBJECT_HEADER(owner->vehicle_index)->object;
		s_tag_element *element = actor_get_character_vehicle_entry(owner_index, object->definition_index);

		if (element && element->tag_index != NONE)
		{
			bit_vector_intersect(result->words, ((s_type_mask_definition *)tags[element->tag_index & 0xffff].bytes)->enabled_types, result->words, k_slot_type_count);
			return;
		}
	}

	byte *character_definition = tags[owner->character_index & 0xffff].bytes;

	if (*(long *)(character_definition + 0x20) != NONE)
	{
		bit_vector_intersect(result->words, result->words, ((s_type_mask_definition *)tags[*(long *)(character_definition + 0x20) & 0xffff].bytes)->enabled_types, k_slot_type_count);
	}
}

// Starts at the actor root (1) or swarm root (0x72) and follows each group's choice until an action
// accepts or the search backs out of the root. A failed choice disables that behavior for this step
// so its parent can try again. Blocking retreat disables group 0x38 from the start.
// @retail 0x1a7cc0
void __stdcall actor_behavior_run_decision_step(long actor_index)
{
	s_actor_view *owner = actor_get(actor_index);
	short level = 0;
	bool started = false;

	g_actor_behavior_decision_stamp++;
	actor_behavior_get_allowed_types(actor_index, (s_flag_bits *)g_actor_behavior_allowed_types);
	g_actor_behavior_state_mask = actor_behavior_get_state_mask(actor_index);

	// Group the queued requests by parent behavior. Queue priority decides which requests
	// survive a full queue. Each surviving behavior gets its own priority when evaluated.
	memset(g_actor_behavior_requested_groups, 0, sizeof(g_actor_behavior_requested_groups));
	for (short request_index = 0; request_index < k_actor_behavior_request_limit; request_index++)
	{
		s_slot_entry *entry = &((s_slot_owner_entry *)owner)->entries[request_index];

		if (entry->type != NONE)
		{
			if (!(g_actor_behavior_requested_groups[entry->group_type >> (long)k_behavior_type_word_shift] &
				(1 << (entry->group_type & k_behavior_type_bit_mask))))
			{
				g_actor_behavior_requested_groups[entry->group_type >> (long)k_behavior_type_word_shift] |=
					1 << (entry->group_type & k_behavior_type_bit_mask);
				g_actor_behavior_request_counts[entry->group_type] = 0;
			}
			s_candidate_entry *candidate = &g_actor_behavior_requests[g_actor_behavior_request_counts[entry->group_type]].entries[entry->group_type];
			candidate->kind = entry->insertion_mode;
			candidate->key = entry->reference_behavior_type;
			candidate->node.type = entry->type;
			candidate->node.can_interrupt = true;
			candidate->node.timer_index = NONE;
			candidate->node.delay_seconds = 0.0f;
			candidate->node.next = NULL;
			g_actor_behavior_request_counts[entry->group_type]++;
		}
	}
	if (owner->is_retreat_blocked)
		g_actor_behavior_handler_table[_behavior_retreat_group]->disabled_decision_stamp = g_actor_behavior_decision_stamp;

	while (!started && level >= 0)
	{
		s_slot *slot = &owner->slots[level];
		short type = slot->type;

		if (!ACTION_ID_VALID(type))
		{
			type = owner->is_swarm ? _behavior_swarm_root : _behavior_top;
			if (!actor_behavior_start_at_level(actor_index, type, NULL, 0))
			{
				level--;
				continue;
			}
		}

		s_slot_handler *handler = g_actor_behavior_handler_table[type];
		s_slot *current = level < k_behavior_stack_depth ? slot : NULL;

		// Give the parent another choice when this behavior cannot run.
		if (!ACTION_HANDLER_ENABLED(type))
		{
			level--;
			continue;
		}
		if (current->state == _slot_stopped)
		{
			handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
			level--;
		}
		else if (handler->kind == _behavior_handler_action)
		{
			// Skip a refused action for the rest of this decision.
			t_slot_start decision_check = ((s_slot_handler_2 *)handler)->on_decision;

			if (!decision_check || decision_check(actor_index, current))
			{
				started = true;
			}
			else
			{
				handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
				current->state = _slot_failed;
				level--;
			}
		}
		else
		{
			// A group can keep its child or choose another.
			s_slot candidate_slot;
			memset(&candidate_slot, 0, sizeof(candidate_slot));
			short choice = ((short (__stdcall *)(long, short, s_slot *))((s_slot_handler_1 *)handler)->choose)(actor_index, level, &candidate_slot);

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
			if (next_handler->disabled_decision_stamp == g_actor_behavior_decision_stamp ||
				(next_handler->mask & g_actor_behavior_state_mask) != g_actor_behavior_state_mask ||
				!(g_actor_behavior_allowed_types[next_type >> (long)k_behavior_type_word_shift] &
					(1 << (next_type & k_behavior_type_bit_mask))))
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

			// A new child may need a parent higher up.
			short start_level = actor_behavior_get_insert_level(choice, (s_slot_owner_entry *)owner, level);

			if (start_level != NONE && actor_behavior_start_at_level(actor_index, choice, &candidate_slot, start_level))
			{
				level = start_level;
				continue;
			}
			next_handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
			/* With no level left, start_level is NONE and this writes in front of the first slot. */
			(start_level < k_behavior_stack_depth ? &owner->slots[start_level] : NULL)->state = _slot_failed;
		}
	}
	// Request timers advance only after an action accepts.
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

/* Keeps the best score from first to last - 1, stopping at selected_type or the first priority above 1.
   Only nodes allowed to interrupt and linked requests can challenge selected_type. Replacements skip the node
   and requests after it. Finding selected_type sets slot->child_index. skip_first skips scoring the first node
   and requests before or in place of it. */
// @retail 0x1a75f0
short actor_behavior_choose_best_child(long actor_index, s_action_node **nodes, short first, short last, s_slot *slot, long argument,
	short selected_type, bool has_requests, bool skip_first, short *out_score, short *out_index)
{
	short best_result = g_actor_behavior_result_none;
	short best_score = _behavior_priority_none;
	short best_index = NONE;
	short node_index;

	for (node_index = first; node_index < last; node_index++)
	{
		s_action_node *request = NULL;
		short result;
		short score;

		// Consider requests that precede or replace this child.
		if (has_requests)
		{
			request = nodes[node_index]->next;
			if (request)
			{
				bool replaced = false;

				do
				{
					if (request->order >= _linked_request_after)
						break;
					if (!skip_first || node_index != first)
					{
						actor_behavior_get_child_priority(actor_index, (s_action_request *)request, &result, &score, (s_action_context *)slot, argument);
						if (score > best_score)
						{
							best_result = result;
							best_score = score;
							best_index = node_index;
							if (score > _behavior_priority_minimum)
								goto done;
						}
					}
					if (request->order == _linked_request_replace)
						replaced = true;
					request = request->next;
				}
				while (request);
				// A replacement also rules out requests after this child.
				if (replaced)
					continue;
			}
		}

		s_action_node *node = nodes[node_index];

		// Stop at the selected behavior before considering later children.
		if (selected_type == node->type)
		{
			slot->child_index = node_index;
			goto done;
		}
		if ((!skip_first || node_index != first) && (selected_type == NONE || (byte)node->flags))
		{
			actor_behavior_get_child_priority(actor_index, (s_action_request *)node, &result, &score, (s_action_context *)slot, argument);
			if (score > best_score)
			{
				best_result = result;
				best_score = score;
				best_index = node_index;
				if (score > _behavior_priority_minimum)
					goto done;
			}
		}
		// Requests after a skipped child still get a turn.
		for (; request; request = request->next)
		{
			actor_behavior_get_child_priority(actor_index, (s_action_request *)request, &result, &score, (s_action_context *)slot, argument);
			if (score > best_score)
			{
				best_result = result;
				best_score = score;
				best_index = node_index;
				if (score > _behavior_priority_minimum)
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
short actor_behavior_choose_sequential(long actor_index, long candidate_slot, short level)
{
	short selected_type;
	short score;
	short count = 0;
	short chosen_index = NONE;
	long saved_actor_index = actor_index;
	s_slot *slot = actor_slot_get(saved_actor_index, level);
	short current_child_index = slot->child_index;
	short result = actor_behavior_evaluate_child(saved_actor_index, level, candidate_slot, &selected_type);

	if (result == g_actor_behavior_result_abort)
		result = g_actor_behavior_result_none;
	else if (result == g_actor_behavior_result_none)
	{
		bool has_requests;
		s_action_node **nodes = actor_behavior_get_children(saved_actor_index, slot->type, &has_requests, &count);

		if (current_child_index < count - 1)
			result = actor_behavior_choose_best_child(saved_actor_index, nodes, current_child_index == NONE ? 0 : current_child_index, count, slot, candidate_slot, NONE, has_requests, current_child_index != NONE, &score, &chosen_index);
		if (result != g_actor_behavior_result_none)
			slot->child_index = chosen_index;
	}
	return result;
}

/* The choice of a group that runs its children in turn: when one ends, the best of those behind it is next,
   or else the best of those in front of it. */
// @retail 0x1a78a0
short actor_behavior_choose_looping(long actor_index, long candidate_slot, short level)
{
	long saved_actor_index = actor_index;
	s_slot *slot = actor_slot_get(saved_actor_index, level);
	short current_child_index = slot->child_index;
	short count = 0;
	short chosen_index = NONE;
	short result = actor_behavior_evaluate_child(saved_actor_index, level, candidate_slot, (short *)&actor_index);

	if (result == g_actor_behavior_result_abort)
		result = g_actor_behavior_result_none;
	else if (result == g_actor_behavior_result_none)
	{
		bool has_requests;
		short score;
		s_action_node **nodes = actor_behavior_get_children(saved_actor_index, slot->type, &has_requests, &count);

		if (current_child_index < count - 1)
			result = actor_behavior_choose_best_child(saved_actor_index, nodes, current_child_index == NONE ? 0 : current_child_index, count, slot, candidate_slot, NONE, has_requests, current_child_index != NONE, &score, &chosen_index);
		if (result == g_actor_behavior_result_none && current_child_index > 0)
			result = actor_behavior_choose_best_child(saved_actor_index, nodes, 0, current_child_index, slot, candidate_slot, NONE, has_requests, false, &score, &chosen_index);
		if (result != g_actor_behavior_result_none)
			slot->child_index = chosen_index;
	}
	return result;
}

/* Chooses the next behavior of a group whose children compete by priority. An earlier child needs more than
   the minimum priority to override the running child's decision to continue or hand over to another behavior.
   The caller passes the new slot's address in candidate_slot, so it is read as a long. */
// @retail 0x1a79e0
short __stdcall actor_behavior_choose_prioritized(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	short count = 0;
	s_slot *slot = actor_slot_get(actor_index, level);
	short selected_type;
	short result = actor_behavior_evaluate_child(actor_index, level, *(long *)&candidate_slot, &selected_type);

	if (result == g_actor_behavior_result_abort)
		return g_actor_behavior_result_none;

	bool has_requests;
	short score;
	short chosen_index;
	s_action_node **nodes = actor_behavior_get_children(actor_index, slot->type, &has_requests, &count);
	short choice = actor_behavior_choose_best_child(actor_index, nodes,
		0, selected_type == NONE ? count : slot->child_index, slot, *(long *)&candidate_slot,
		selected_type, has_requests, false, &score, &chosen_index);

	if ((result == g_actor_behavior_result_none && score > _behavior_priority_none) || score > _behavior_priority_minimum)
	{
		slot->child_index = chosen_index;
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

PRIVATE __forceinline void vector3f_multiply_scalar(vector3f const *vector, real scalar, vector3f *result)
{
	result->i = vector->i * scalar;
	result->j = vector->j * scalar;
	result->k = vector->k * scalar;
}

// Gets the root object's velocity. For a walking biped on the ground it removes the part along the ground's normal. The
// original looks up the velocity of what the biped stands on but then does not use it: reference_velocity
// stays zero.
// @retail 0x1a68a0
void aim_assist_get_object_velocity(long object_index, vector3f *velocity)
{
	s_aim_object_header *header = OBJECT_HEADER(object_index);
	if (((1 << header->type) & k_object_biped_flag))
	{
		s_surface_unit_view *unit = (s_surface_unit_view *)header->object;
		if (unit->parent_index == NONE && !(unit->motion_state & k_object_motion_at_rest_flag) &&
			unit->movement_type == _biped_physics_walking && !biped_is_airborne(object_index))
		{
			struct s_support_velocity_scratch
			{
				vector3f reference_velocity;
				point3f sample_point;
				vector3f platform_velocity;
			};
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

/* Finds the object and marker of a stored aim target, and the marker's one or two transforms. A target
   without a marker (NONE) is the object itself, and the definition and transforms stay unset. */
// @retail 0x1a6bf0
bool aim_target_get_marker(s_unit_state_tail const *target, long *object_index,
	long *marker_index, s_target_marker **definition, transform4x3f *first,
	transform4x3f *second, bool *has_second)
{
	bool result = false;
	long target_object_index = target->target_object_index;

	if (target_object_index != NONE && object_try_get_bounded(target_object_index, NONE) && !(target->aim_flags_low & k_aim_requires_target))
	{
		*object_index = target_object_index;
		*marker_index = target->target_marker_index;
		if (*marker_index == NONE)
			result = true;
		else
		{
			long object_definition = OBJECT_HEADER(*object_index)->object->definition_index;
			long model_tag = ((s_object_definition *)g_tag_instances[object_definition & 0xffff].bytes)->model_tag_index;
			if (model_tag != NONE)
			{
				s_target_marker_table *model = (s_target_marker_table *)g_tag_instances[model_tag & 0xffff].bytes;
				if (*marker_index >= 0 && *marker_index < model->count)
				{
					s_object_marker markers[k_target_marker_limit];
					*definition = &model->markers[*marker_index];
					long marker_name = (*definition)->name;
					long marker_object = *object_index;
					long count = object_find_markers(marker_object, marker_name, markers, k_target_marker_limit, false);
					if (count)
					{
						*first = markers[0].matrix;
						result = true;
						if (count == k_target_marker_limit)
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

/* The scores measure assistance for each weapon and for turning the view.
   Bits 0 and 1 indicate whether a weapon can track the candidate in mode 1 or 2. */
struct s_sort_candidate_view
{
	long object_index;
	long marker_index;
	point3f point;
	real radius;
	vector3f facing;
	real maximum_facing_angle;
	bool is_nonhostile;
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

struct s_aim_assist_unit_weapons
{
	byte unknown00[0x212];
	char current_weapon_index;
	char secondary_weapon_index;
	byte unknown214[4];
	long weapons[k_unit_weapon_slot_count];
};

struct s_aim_assist_weapon_definition
{
	byte unknown00[0x12c];
	dword flags;
	byte unknown130[0x208 - 0x130];
	real primary_angle;
	real primary_range;
	real scaled_angle;
	real scaled_range;
	real outer_angle;
	byte unknown21c[0x294 - 0x21c];
	short mode;
};

#define WEIGHT_MAX(a, b) ((a) > (b) ? (a) : (b))

/* Reads the pool's data pointer again at each lookup. Written this way to match the original's code. */
#define WEIGHT_OBJECT_HEADER(index) (&((s_aim_object_header *)((s_record_pool volatile *)g_object_headers)->data)[(index) & 0xffff])

// Zoom narrows the primary weapon's aim angles and extends its ranges. The secondary fields keep the
// second weapon's unzoomed limits. Returns false without a primary weapon or when that weapon requires
// zoom for assistance and the player has not zoomed in.
// @retail 0x1a50a0
bool aim_assist_get_weapon_limits(long unit_index, short zoom_level, s_aim_assist_weapon_limits *weights)
{
	bool result = false;
	if (unit_index != NONE)
	{
		s_aim_assist_unit_weapons *unit = (s_aim_assist_unit_weapons *)WEIGHT_OBJECT_HEADER(unit_index)->object;
		short primary_slot = unit->current_weapon_index;
		if (primary_slot != NONE)
		{
			long weapon_index = unit->weapons[primary_slot];
			if (weapon_index != NONE)
			{
				s_aim_assist_weapon_definition *definition = (s_aim_assist_weapon_definition *)g_tag_instances[WEIGHT_OBJECT_HEADER(weapon_index)->object->definition_index & 0xffff].bytes;
				if (zoom_level != NONE || !(bool)((definition->flags >> k_weapon_aim_assist_requires_zoom_bit) & 1))
				{
					// Zoom narrows the aim angles and extends the ranges.
					real scale = weapon_zoom_level_to_scale(weapon_index, zoom_level);
					real inverse_scale = 1.0f / scale;
					weights->primary_angle = definition->primary_angle * inverse_scale;
					weights->primary_range = definition->primary_range * scale;
					weights->scaled_angle = definition->scaled_angle * inverse_scale;
					weights->scaled_range = definition->scaled_range * scale;
					real outer_angle = WEIGHT_MAX(definition->outer_angle, definition->primary_angle) * inverse_scale;
					weights->outer_angle = outer_angle;
					// An idle lock-on trigger takes precedence over active tracking.
					weights->flags = 0;
					weights->maximum_distance = 0.0f;
					if (weapon_is_ready_to_track(weapon_index))
					{
						if (definition->mode == _weapon_tracking_lock_on)
						{
							weights->flags = k_aim_limits_ready_to_lock_on_flag;
							weights->maximum_distance = weights->primary_range;
						}
					}
					else if (weapon_is_tracking_target(weapon_index))
					{
						if (definition->mode == _weapon_tracking_lock_on)
						{
							weights->flags = k_aim_limits_tracking_lock_on_flag;
							weights->maximum_distance = weights->primary_range;
						}
						else if (definition->mode == _weapon_tracking_homing)
						{
							weights->flags = k_aim_limits_tracking_homing_flag;
							weights->maximum_distance = weights->primary_range;
						}
					}
					// The second weapon can extend the reach of turn assistance.
					unit = (s_aim_assist_unit_weapons *)WEIGHT_OBJECT_HEADER(unit_index)->object;
					short secondary_slot = unit->secondary_weapon_index;
					if (secondary_slot != NONE && unit->weapons[secondary_slot] != NONE)
					{
						long secondary_index = unit->weapons[secondary_slot];
						definition = (s_aim_assist_weapon_definition *)g_tag_instances[WEIGHT_OBJECT_HEADER(secondary_index)->object->definition_index & 0xffff].bytes;
						scale = weapon_zoom_level_to_scale(secondary_index, zoom_level);
						inverse_scale = 1.0f / scale;
						// Its shots always use the unzoomed limits.
						weights->secondary_angle = definition->primary_angle;
						weights->secondary_range = definition->primary_range;
						weights->scaled_angle = WEIGHT_MAX(weights->scaled_angle, definition->scaled_angle * inverse_scale);
						weights->scaled_range = WEIGHT_MAX(weights->scaled_range, definition->scaled_range * scale);
						weights->outer_angle = WEIGHT_MAX(outer_angle, WEIGHT_MAX(definition->outer_angle, definition->primary_angle) * inverse_scale);
					}
					else
					{
						weights->secondary_angle = 0.0f;
						weights->secondary_range = 0.0f;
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
	struct
	{
		word : 2;
		word is_body_depleted : 1;
		word : 13;
	} vitality_bits;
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

bool aim_assist_vehicle_is_valid(long object_index, long excluded_index, short team, bool *is_nonhostile);
bool vehicle_check_riders_allegiance(long object_index, short team, bool *is_nonhostile);

// Rejects the excluded object and units with depleted bodies or unit_flags bit 21 set. A vehicle without
// a team must pass aim_assist_vehicle_is_valid.
// @retail 0x1a5910
bool __stdcall aim_assist_target_is_valid(long object_index, long excluded_index, short team, bool *is_nonhostile)
{
	bool result;
	*is_nonhostile = false;
	if (object_index != excluded_index)
		result = true;
	else
		result = false;
	if (result)
	{
		s_aim_object_header *header = OBJECT_HEADER(object_index);
		if ((1 << header->type) & k_object_unit_mask)
		{
			s_target_link_view *object = (s_target_link_view *)header->object;
			s_target_link_definition *definition;
			s_target_link_definition **definition_reference = &definition;
			/* Written this way to match the original's code. */
			*definition_reference = (s_target_link_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
			short object_team = object->team;
			result = !(bool)object->vitality_bits.is_body_depleted && !(bool)((definition->unit_flags >> k_unit_no_aim_assist_bit) & 1);
			if (result)
			{
				if (((1 << object->object_type) & k_object_vehicle_flag) && object_team == NONE)
					result = aim_assist_vehicle_is_valid(object_index, excluded_index, team, is_nonhostile);
				else
					*is_nonhostile = !game_is_team_hostile(team, object_team);
			}
		}
	}
	return result;
}

// Tells whether a vehicle without a team is a target: by its definition, by the parent it is a part of, or by
// the riders on it and on its parts. Bit 26 of object_flags marks an object that is a part of its parent.
// @retail 0x1a59f0
bool aim_assist_vehicle_is_valid(long object_index, long excluded_index, short team, bool *is_nonhostile)
{
	s_target_link_view *object = (s_target_link_view *)OBJECT_HEADER(object_index)->object;
	s_target_link_definition *definition = (s_target_link_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	*is_nonhostile = false;
	if ((bool)((definition->vehicle_flags >> k_vehicle_aim_assist_without_team_bit) & 1))
		return true;
	if (object->parent_index != NONE && (bool)((object->object_flags >> k_object_attached_part_bit) & 1))
	{
		long parent_index = object->parent_index;
		if ((1 << OBJECT_HEADER(parent_index)->type) & k_object_unit_mask)
			return aim_assist_target_is_valid(parent_index, excluded_index, team, is_nonhostile);
	}
	if (vehicle_check_riders_allegiance(object_index, team, is_nonhostile))
		return true;
	long child_index = object->first_child_index;
	while (child_index != NONE)
	{
		object = (s_target_link_view *)OBJECT_HEADER(child_index)->object;
		if ((bool)((object->object_flags >> k_object_attached_part_bit) & 1) && ((1 << object->object_type) & k_object_unit_mask))
		{
			if (vehicle_check_riders_allegiance(child_index, team, is_nonhostile))
				return true;
		}
		child_index = object->next_sibling_index;
	}
	return false;
}

/* The optimization is off here to match the original's code. */
#pragma optimize("g", off)
PRIVATE __forceinline s_aim_object_header *object_table_get_entry(long object_index)
{
	long table_index = object_index & 0xffff;
	byte *headers = (byte *)g_object_headers->data;
	return (s_aim_object_header *)(headers + table_index * sizeof(s_aim_object_header));
}
#pragma optimize("", on)

// Checks riders for allegiance, skipping nonhostile riders in boarding seats.
// @retail 0x1a5b00
bool vehicle_check_riders_allegiance(long object_index, short team, bool *is_nonhostile)
{
	long object_offset = (object_index & 0xffff) * sizeof(s_aim_object_header);
	s_target_seats_definition *definition = (s_target_seats_definition *)g_tag_instances[object_table_get_entry(object_index)->object->definition_index & 0xffff].bytes;
	bool result = false;
	s_unit_child_iterator iterator;
	*is_nonhostile = false;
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
				if (!(bool)((definition->seats[iterator.seat_index].flags >> _seat_boarding_bit) & 1))
				{
					result = true;
					*is_nonhostile = result;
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
// The point can lie inside the sphere at first or the capsule from first to second. Without a marker,
// only a biped qualifies, using its aim capsule.
// @retail 0x1a5e40
bool aim_assist_candidate_build(long object_index, bool is_nonhostile, long marker_index, s_target_marker const *marker,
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
		// Only bipeds supply an aim point without a marker.
		if (!((1 << object->type) & k_object_biped_flag))
			goto done;
		if (!aim_assist_get_biped_point(object_index, origin, direction, &candidate->point))
			goto done;
		s_candidate_unit_definition *definition = (s_candidate_unit_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
		if (definition->flags & k_biped_allows_lock)
			candidate->flags |= k_candidate_can_lock_on_flag;
		else
			candidate->flags &= ~k_candidate_can_lock_on_flag;
		if (!(definition->flags & k_biped_homing_mask))
			candidate->flags &= ~k_candidate_can_home_flag;
		else
			candidate->flags |= k_candidate_can_home_flag;
		candidate->maximum_distance = definition->maximum_distance;
		candidate->radius = object->radius;
		candidate->maximum_facing_angle = 0.0f;
		result = true;
	}
	else
	{
		// Two markers stretch the target sphere into a capsule.
		if (second)
		{
			vector3f axis;
			vector3d_from_points3d(&first->position, &second->position, &axis);
			capsule_find_point_nearest_line(&axis, direction, &candidate->point, origin, &first->position, marker->radius);
		}
		else
			sphere_find_point_nearest_line(direction, &candidate->point, &first->position, origin, marker->radius);
		if (marker->flags & (int)k_marker_allows_lock)
			candidate->flags |= k_candidate_can_lock_on_flag;
		else
			candidate->flags &= ~k_candidate_can_lock_on_flag;
		if (!(marker->flags & k_marker_homing_mask))
			candidate->flags &= ~k_candidate_can_home_flag;
		else
			candidate->flags |= k_candidate_can_home_flag;
		candidate->maximum_distance = marker->maximum_distance;
		candidate->radius = marker->radius;
		candidate->maximum_facing_angle = marker->maximum_facing_angle;
		candidate->facing = first->forward;
		result = true;
	}
	if (result)
	{
		// Measure the turn from the current aim to that point.
		vector3d_from_points3d(origin, &candidate->point, &candidate->offset);
		candidate->direction = candidate->offset;
		candidate->distance = vector3f_normalize_get_length(&candidate->direction);
		candidate->is_nonhostile = is_nonhostile;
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
bool aim_assist_candidate_score(s_sort_candidate_view *candidate, s_aim_assist_weapon_limits const *weights, real scale)
{
	bool result = true;
	// Some markers only count when facing the player.
	if (candidate->maximum_facing_angle > 0.0f)
	{
		vector3f reversed_direction;
		reversed_direction.i = 0.0f - candidate->direction.i;
		reversed_direction.j = 0.0f - candidate->direction.j;
		reversed_direction.k = 0.0f - candidate->direction.k;
		real cosine = dot3f(&candidate->facing, &reversed_direction);
		cosine = -1.0f > cosine ? -1.0f : cosine > 1.0f ? 1.0f : cosine;
		if (!(arccosine_clamped(cosine) <= candidate->maximum_facing_angle))
			result = false;
	}
	if (result)
	{
		if (scale != 0.0f)
		{
			// Only lock-on rejects the whole target beyond tracking range.
			if (weights->flags & k_aim_limits_tracking_lock_on_flag)
			{
				if (!(candidate->flags & k_candidate_can_lock_on_flag) || candidate->distance >
					(candidate->maximum_distance == 0.0f ? weights->maximum_distance : candidate->maximum_distance))
					result = false;
			}
			if ((candidate->flags & k_candidate_can_home_flag) && candidate->distance >
				(candidate->maximum_distance == 0.0f ? weights->maximum_distance : candidate->maximum_distance))
				candidate->flags &= ~k_candidate_can_home_flag;
			if (result)
			{
				// Rate each weapon's shots and the player's turn separately.
				if (!candidate->is_nonhostile)
				{
					candidate->score = aim_assist_get_falloff(candidate->angle, weights->primary_angle, candidate->distance, weights->primary_range);
					candidate->secondary_score = aim_assist_get_falloff(candidate->angle, weights->secondary_angle, candidate->distance, weights->secondary_range);
					candidate->scaled_score = scale * aim_assist_get_falloff(candidate->angle, weights->scaled_angle, candidate->distance, weights->scaled_range);
					if (candidate->score == 0.0f && candidate->secondary_score == 0.0f && candidate->scaled_score == 0.0f)
						result = false;
				}
				else
				{
					// Nonhostile targets require full primary strength but contribute no assistance.
					real score = aim_assist_get_falloff(candidate->angle, weights->primary_angle, candidate->distance, weights->primary_range);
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

// Tests the biped's aim capsule and any target markers, keeping up to 64 candidates that pass scoring.
// For units with unit_flags bit 19 set, the player control settings supply the aim assist scale.
// @retail 0x1a5c00
long aim_assist_add_object_candidates(s_aim_assist_weapon_limits const *weights, long object_index, bool is_nonhostile,
	point3f const *origin, vector3f const *direction, long count, s_sort_candidate_view *candidates)
{
	s_target_link_view *object = (s_target_link_view *)OBJECT_HEADER(object_index)->object;
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	real scale = 1.0f;
	if (((1 << object->object_type) & k_object_unit_mask) &&
		(bool)((object_get_targeting_definition(object_index)->unit_flags >> k_unit_uses_player_aim_assist_scale_bit) & 1))
		scale = ((s_candidate_scale_globals *)g_globals_tag)->player_control_settings->aim_assist_scale;
	if (count < k_aim_assist_candidate_limit)
	{
		s_sort_candidate_view *first_candidate = &candidates[count];
		if (aim_assist_candidate_build(object_index, is_nonhostile, NONE, NULL, NULL, NULL,
			origin, direction, first_candidate) && aim_assist_candidate_score(first_candidate, weights, scale))
			count++;
	}
	long model_tag = definition->model_tag_index;
	if (model_tag != NONE)
	{
		s_target_marker_table *model = (s_target_marker_table *)g_tag_instances[model_tag & 0xffff].bytes;
		for (long marker_index = 0; marker_index < model->count; marker_index++)
		{
			s_target_marker *marker = &model->markers[marker_index];
			long name = marker->name;
			s_object_marker markers[k_target_marker_limit];
			long marker_count = object_find_markers(object_index, name, markers, k_target_marker_limit, false);
			if (marker_count != 0)
			{
				s_object_marker *second = marker_count == k_target_marker_limit ? &markers[1] : NULL;
				if (count < k_aim_assist_candidate_limit && aim_assist_candidate_build(object_index, is_nonhostile, marker_index, marker,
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

/* The cone test uses the squared distance from the aim origin to the centre of the object. */
PRIVATE inline real aim_assist_distance_squared(vector3f const *delta)
{
	real result = delta->i * delta->i;
	result += delta->j * delta->j;
	result += delta->k * delta->k;
	return result;
}

// Adds the objects of a chain of siblings that touch the aiming cone to the candidates. The cone reaches as
// far as distance; cone_sine and cone_cosine are the sine and cosine of its angle. An object's children are
// looked at only when it counts as a target itself.
// @retail 0x1a56c0
long __stdcall aim_assist_add_object_tree(s_aim_assist_weapon_limits const *weights, long object_index,
	point3f const *origin, vector3f const *direction, real distance, real cone_sine,
	real cone_cosine, long excluded_index, short team, long count, s_sort_candidate_view *candidates)
{
	do
	{
		s_target_link_view *object = (s_target_link_view *)OBJECT_HEADER(object_index)->object;
		bool is_nonhostile = false;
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
				(radius * cone_sine * 2.0f + projection) * projection + radius * radius >=
				aim_assist_distance_squared(&delta) * cone_cosine * cone_cosine &&
				aim_assist_target_is_valid(object_index, excluded_index, team, &is_nonhostile))
			{
				count = aim_assist_add_object_candidates(weights, object_index, is_nonhostile, origin, direction, count, candidates);
				if (count >= k_aim_assist_candidate_limit)
					break;
				if (object->first_child_index != NONE)
				{
					count = aim_assist_add_object_tree(weights, object->first_child_index, origin, direction,
						distance, cone_sine, cone_cosine, excluded_index, team, count, candidates);
					if (count >= k_aim_assist_candidate_limit)
						break;
				}
			}
		}
		object_index = object->next_sibling_index;
	}
	while (object_index != NONE);
	return count;
}

short objects_find_in_clusters(long mask, short cluster_count, short const *clusters, short maximum, long *objects);

// Searches clusters reached by the cone from the origin's cluster (cluster_index). Also searches each
// player's unit or its topmost parent. The marks prevent adding the same root to the list twice.
// @retail 0x1a54a0
long __stdcall aim_assist_collect_candidates(s_aim_assist_weapon_limits const *weights, short cluster_index,
	point3f const *origin, vector3f const *direction, long excluded_index, short team, s_sort_candidate_view *candidates)
{
	long candidate_count = 0;
	short clusters[k_maximum_clusters];
	long object_indices[k_maximum_objects];

	// One search cone covers both weapons and the assistance that turns the view.
	real maximum_range = weights->primary_range >
		(weights->secondary_range > weights->scaled_range ? weights->secondary_range : weights->scaled_range) ?
		weights->primary_range :
		(weights->secondary_range > weights->scaled_range ? weights->secondary_range : weights->scaled_range);
	real cone_angle = weights->primary_angle >
		(weights->secondary_angle > weights->scaled_angle ? weights->secondary_angle : weights->scaled_angle) ?
		weights->primary_angle :
		(weights->secondary_angle > weights->scaled_angle ? weights->secondary_angle : weights->scaled_angle);
	if (!(maximum_range > 0.0f && cone_angle > 0.0f))
		goto done;
	{
		// Gather collidable objects from clusters the cone reaches.
		real cone_sine = sin(cone_angle);
		real cone_cosine = cos(cone_angle);
		long cluster_count = structure_flood_from_cone(cluster_index, cone_cosine, origin, direction,
			maximum_range, cone_sine, k_maximum_clusters, clusters, NULL);
		long object_count = objects_find_in_clusters(k_object_partition_colliding_mask,
			cluster_count, clusters, k_maximum_objects, object_indices);

		// Players riding together add their vehicle only once.
		s_record_pool_iterator player_iterator;
		g_object_masks_storage.active = true;
		player_iterator.data = g_player_records;
		player_iterator.datum_index = NONE;
		player_iterator.index = NONE;
		s_aim_player *player;
		while ((player = (s_aim_player *)data_iterator_next_calling(&player_iterator)) != 0)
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
		// Look for aim points on these objects and their children.
		long object_list_index = 0;
		if (object_count > 0)
		{
			do
			{
				candidate_count = aim_assist_add_object_tree(weights, object_indices[object_list_index], origin, direction,
					maximum_range, cone_sine, cone_cosine, excluded_index, team, candidate_count, candidates);
				if (candidate_count >= k_aim_assist_candidate_limit)
					break;
			}
			while (++object_list_index < object_count);
		}
	}
done:
	return candidate_count;
}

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
	return !collision_trace_line(k_collision_sight_line_mask, origin, &sight_line, excluded_root_index, target_root_index, (s_collision_test_result *)&collision);
}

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
bool __stdcall aim_assist_find_best_target(s_aim_assist_weapon_limits const *weights, point3f const *origin,
	vector3f const *direction, long excluded_index, short team, s_sort_candidate_view *best_candidate)
{
	bool found = false;
	s_sort_candidate_view candidates[k_aim_assist_candidate_limit];
	long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0, (point3f *)origin);
	if (leaf_index != NONE)
	{
		short origin_cluster = ((s_structure_leaf_table *)g_loaded_level_section)->bsp_leaf_entries[leaf_index].cluster_index;
		if (origin_cluster != NONE)
		{
			long candidate_count = aim_assist_collect_candidates(weights, origin_cluster, origin, direction, excluded_index, team, candidates);
			if (candidate_count > 0)
			{
				g_aim_assist_sort_settings = weights;
				qsort(candidates, candidate_count, sizeof(s_sort_candidate_view), (int (__cdecl *)(void const *, void const *))aim_assist_candidate_compare);
				for (long candidate_index = 0; candidate_index < candidate_count; candidate_index++)
				{
					s_sort_candidate_view *candidate = &candidates[candidate_index];
					if (aim_assist_line_is_clear(candidate->radius, origin, &candidate->point, excluded_index, candidate->object_index))
					{
						*best_candidate = candidates[candidate_index];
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
bool aim_assist_evaluate_target(s_unit_state_tail const *target, point3f const *origin, vector3f const *direction,
	long excluded_index, short team, s_sort_candidate_view *candidate)
{
	bool result = false;

	if (target->primary_aim_strength > 0.0f || target->secondary_aim_strength > 0.0f)
	{
		long object_index;
		long marker_index;
		s_target_marker *definition;
		transform4x3f first;
		transform4x3f second;
		bool has_second;

		if (aim_target_get_marker(target, &object_index, &marker_index, &definition, &first, &second, &has_second))
		{
			bool is_nonhostile = false;

			if (aim_assist_target_is_valid(object_index, excluded_index, team, &is_nonhostile) && aim_assist_object_can_be_target(object_index))
			{
				if (aim_assist_candidate_build(object_index, is_nonhostile, marker_index,
					marker_index != NONE ? definition : NULL,
					marker_index != NONE ? &first : NULL,
					marker_index != NONE && has_second ? &second : NULL,
					origin, direction, candidate))
				{
					if (!is_nonhostile)
					{
						candidate->score = target->primary_aim_strength;
						candidate->secondary_score = target->secondary_aim_strength;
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

struct s_target_player_view
{
	byte field_0[0x13c];
	long player_index;
};

/* Chooses the aim target of a local player in a first person or following view. turn_rates gets the yaw and
   pitch rates, in radians per second, that keep the view on the moving target, and in k how strongly to apply
   them. Turn rates can change even without a target object. */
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
	if (view_type == _camera_view_first_person || view_type == _camera_view_following)
	{
		// The player's weapon and zoom determine the search cone.
		long player_handle = NONE;

		if (user_index != NONE)
			player_handle = g_local_player_assignments->entries[user_index];

		s_aim_player *player = &((s_aim_player *)g_player_records->data)[player_handle & 0xffff];
		long aiming_object_index = unit_get_aiming_object(player->unit_index);
		short zoom_level = NONE;

		if (user_index != NONE)
			zoom_level = g_player_control_globals->entries[user_index].desired_zoom_level;

		s_aim_assist_weapon_limits weights;

		if (aim_assist_get_weapon_limits(aiming_object_index, zoom_level, &weights))
		{
			point3f const *camera_position = NULL;

			if (user_index != NONE && g_scenario_loaded_structure != NONE)
				camera_position = &g_camera_observer_cameras[user_index].view.position;

			long excluded_index = object_get_controlling_parent(aiming_object_index);
			long view_player_handle = NONE;

			if (user_index != NONE)
				view_player_handle = g_local_player_assignments->entries[user_index];

			// A vehicle seat can tilt the player's line of sight.
			s_view_angles const *view_angles = &g_player_control_globals->entries[user_index].angles;
			real pitch_cosine = (real)cos(view_angles->pitch);
			s_aim_player *view_player = &((s_aim_player *)g_player_records->data)[view_player_handle & 0xffff];
			vector3f aim_direction;

			aim_direction.i = (real)cos(view_angles->yaw) * pitch_cosine;
			aim_direction.j = (real)sin(view_angles->yaw) * pitch_cosine;
			aim_direction.k = (real)sin(view_angles->pitch);
			if (view_player->unit_index != NONE)
				unit_seat_transform_look_vector(view_player->unit_index, &aim_direction);

			// The best visible target supplies both weapons' scores.
			s_sort_candidate_view candidate;

			if (aim_assist_find_best_target(&weights, camera_position, &aim_direction, excluded_index, player->team, &candidate))
			{
				aim_target->primary_score = candidate.score;
				aim_target->secondary_score = candidate.secondary_score;
				turn_rates->k = (weights.flags & 2) ? 1.0f : candidate.scaled_score;
#if GAME_BUILD
				if (port_mouse_aims(player_handle))
					turn_rates->k = 0.0f;
#endif

				// Follow the target's motion relative to the player.
				vector3f own_velocity;
				vector3f target_velocity;

				aim_assist_get_object_velocity(player->unit_index, &own_velocity);
				aim_assist_get_object_velocity(candidate.object_index, &target_velocity);

				vector3f const *offset = &candidate.offset;
				vector3f relative_velocity;

				vector3d_from_points3d((point3f const *)&own_velocity, (point3f const *)&target_velocity, &relative_velocity);

				// Turn assistance stops when the target is overhead or underfoot.
				real planar_distance_squared = offset->i * offset->i + offset->j * offset->j;

				if (planar_distance_squared > k_minimum_aim_planar_distance_squared)
				{
					real planar_distance = (real)sqrt(planar_distance_squared);

					real planar_dot = offset->i * relative_velocity.i + offset->j * relative_velocity.j;

					turn_rates->i = (offset->i * relative_velocity.j - offset->j * relative_velocity.i) / planar_distance_squared;
					turn_rates->j = (relative_velocity.k * planar_distance - planar_dot / planar_distance * offset->k) /
						(offset->k * offset->k + planar_distance_squared);
				}
				else
				{
					turn_rates->i = 0.0f;
					turn_rates->j = 0.0f;
				}
				// Keep nonhostile targets even when neither shot gets assistance.
				if (aim_target->primary_score > 0.0f || aim_target->secondary_score > 0.0f || candidate.is_nonhostile)
				{
					aim_target->object_index = candidate.object_index;
					aim_target->marker_index = candidate.marker_index;
				}
				if (aim_target->object_index != NONE)
				{
					s_aim_object_header *target_header = OBJECT_HEADER(aim_target->object_index);

					if ((1 << target_header->type) & k_object_unit_mask)
						aim_target->player_index = ((s_target_player_view *)target_header->object)->player_index;
				}
			}
		}
	}
}

#include "vector_magnitudes.h"

static inline void vector3f_interpolate(vector3f const *start, vector3f const *end, real fraction, vector3f *result)
{
	real remaining = 1.0f - fraction;

	result->i = start->i * remaining + end->i * fraction;
	result->j = start->j * remaining + end->j * fraction;
	result->k = start->k * remaining + end->k * fraction;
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

// Blends the direction from point to the view ray's hit (128-unit trace) toward the target using the
// primary or secondary weapon score. Returns true at full strength unless the seated player's cone clips
// the shot. In distributed simulation modes, a target with a valid point aims directly at the stored point
// and returns true immediately. A false result can still change the direction.
// @retail 0x1a4c00
bool player_adjust_shot_direction(long player_index, s_unit_state_tail const *marker_target, bool primary, point3f *point, vector3f *direction)
{
	bool result = false;
	s_unit_state_tail const *target = marker_target;
	s_aim_player *player = &((s_aim_player *)g_player_records->data)[player_index & 0xffff];
	long unit_index = unit_get_aiming_object(player->unit_index);
	long mode = g_current_game->simulation_mode;

	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority && (target->aim_flags_low & k_aim_target_has_point_flag))
	{
		vector3d_from_points3d(point, &target->target_point, direction);
		vector3f_normalize_get_length(direction);
		result = true;
		goto done;
	}

	{
		real distance;
		s_aim_assist_weapon_limits weights;

		short zoom_level = ((s_unit_zoom_view *)OBJECT_HEADER(unit_index)->object)->magnification_step;
		if (!aim_assist_get_weapon_limits(unit_index, zoom_level, &weights))
			goto done;

		point3f position;
		vector3f camera_forward;

/* The call is kept out of line to match the original's code. */
#pragma inline_depth(0)
		camera_compute_pose(player->unit_index, &position, &camera_forward);
#pragma inline_depth()

		vector3f target_direction = *direction;
		real blend_strength = 0.0f;
		long target_index = NONE;

		{
			s_sort_candidate_view candidate;

			if (aim_assist_evaluate_target(target, &position, &camera_forward, player->unit_index, player->team, &candidate) && !candidate.is_nonhostile)
			{
				vector3d_from_points3d(point, &candidate.point, &target_direction);
				if (vector3f_normalize_get_length(&target_direction) == 0.0f)
					target_direction = *direction;
				blend_strength = primary ? candidate.score : candidate.secondary_score;
				target_index = candidate.object_index;
			}
		}
		vector3f aim_direction;
		{
			s_view_ray_collision collision;

			collision.material_type = NONE;
			{
				point3f unit_position;

				// Advance the view ray's origin along the camera's forward direction
				// by the distance from the camera to the aiming unit.
				object_get_world_position(unit_index, &unit_position);
				real dx = unit_position.x - position.x;
				real dy = unit_position.y - position.y;
				real dz = unit_position.z - position.z;
				distance = (real)sqrt(dz * dz + dy * dy + dx * dx);
			}
			{
				vector3f offset = camera_forward;

				vector3f_normalize_get_length(&offset);
				offset.i *= distance;
				offset.j *= distance;
				offset.k *= distance;
				position.x += offset.i;
				position.y += offset.j;
				position.z += offset.k;
			}

			vector3f ray;

			ray.i = camera_forward.i * k_shot_view_ray_length;
			ray.j = camera_forward.j * k_shot_view_ray_length;
			ray.k = camera_forward.k * k_shot_view_ray_length;
			collision_trace_line(k_collision_shot_mask, &position, &ray, object_get_root(unit_index), NONE, (s_collision_test_result *)&collision);
			vector3d_from_points3d(point, &collision.point, &aim_direction);
		}
		if (vector3f_normalize_get_length(&aim_direction) == 0.0f)
			aim_direction = *direction;

		bool accepted;
		{
			vector3f result_direction;
#if GAME_BUILD
			// A tracking-only shot skips aim correction but still records an accepted full-strength target
			// for actors that hear the shot.
			if (shot_tracks_only(player_index, target->aim_flags_low))
				result_direction = aim_direction;
			else
#endif
			vector3f_interpolate(&aim_direction, &target_direction, blend_strength, &result_direction);

			real length_squared = length_sq3f(&result_direction);

			if (length_squared != 0.0f)
			{
				scale_vector_by_double(&result_direction, 1.0f / sqrt(length_squared), &result_direction);
			}
			if (player_is_seated_or_has_no_unit(player_index))
			{
				accepted = !vector3f_limit_to_cone(&result_direction, direction, direction, (real)sin(weights.outer_angle), (real)cos(weights.outer_angle));
			}
			else
			{
				*direction = result_direction;
				accepted = true;
			}
		}
		if (blend_strength >= 1.0f && accepted)
		{
			result = true;
			player->last_shot_target_index = target_index;
			player->last_shot_target_time = g_game_time_globals->game_time;
		}
	}
done:
	return result;
}
