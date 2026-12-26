// @flags /O2 /arch:SSE /Gr
/* Lookups in the pathfinding data of the structure: the sector at a point or under a collision hit, the edges
   of a sector, and sectors that lie on breakable surfaces. Also the movement of flying characters: their
   velocity, steering, bank and recovery after a fall. */

#include "angles.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "real_math_types.h"
#include "pathfinding_surfaces.h"
#include <math.h>
#include "slot_handler.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "biped_lunge_and_ragdoll.h"
#include "vector_basis_and_quaternion.h"
#include "breakable_surface_groups.h"
#include "structure_cluster_portals.h"
#include "vector_dominant_axis.h"
#include "polygon_clip_and_projection.h"
#include "ai_assault_and_references.h"
#include "render_light_setup.h"
#include "unit_object_type.h"
#include "character_physics_records.h"
#include "object_tag_definitions.h"

#define k_tree2d_node_flag 0x80000000
#define k_tree2d_index_mask 0x7fffffff

#define k_sector_up_positive_z_flag 0x10
#define k_sector_up_negative_z_flag 0x20
#define k_sector_up_positive_y_flag 0x40
#define k_sector_up_negative_y_flag 0x80
#define k_sector_up_positive_x_flag 0x100
#define k_sector_up_negative_x_flag 0x200

#define k_collision_surface_breakable_flag 8

#define k_flight_recovery_seconds 1.5f
#define k_pi 3.1415927410125732f

enum e_pathfinding_surface_type
{
	_pathfinding_surface_edge = 0,
	_pathfinding_surface_breakable = 7
};

enum
{
	k_edge_iterator_maximum_steps = 2000
};

enum e_flight_direction
{
	_flight_direction_idle = 1,
	_flight_direction_right = 2,
	_flight_direction_left = 3,
	_flight_direction_forward = 4,
	_flight_direction_back = 5
};

enum e_contact_surface_type
{
	_contact_surface_structure = 1,
	_contact_surface_structure_instance = 3,
	_contact_surface_object = 4
};

/* The flight fields of s_biped_movement_input in character_physics_records.h.
   character_physics_set_flight_input writes target as velocity along forward, left and up,
   and rate as the acceleration or deceleration in the field called speed. */
struct s_motion_adjustment
{
	byte unknown00[0x20];
	real scale;
	byte unknown24[0xf4 - 0x24];
	vector3f forward;
	byte unknown100[0x124 - 0x100];
	vector3f current;
	byte unknown130[8];
	vector3f target;
	real rate;
};

struct s_motion_adjustment_result
{
	byte unknown00[0xc];
	vector3f velocity;
};

// Scales the requested flight velocity and converts it to world space. The velocity changes by at most
// the acceleration times the tick duration. Each call also counts down one tick of flight recovery.
// @retail 0x1fa810
void __stdcall character_physics_compute_flight_velocity(long *ticks, s_motion_adjustment_result *out, s_motion_adjustment const *state)
{
	vector3f left;
	vector3f up;
	vector3f forward;
	axes_from_forward_and_up(&state->forward, g_real_math_up3d, &forward, &left, &up);
	vector3f target;
	vector3f_scale(&state->target, state->scale, &target);
	vector3f desired;
	vector3f_scale(&state->forward, target.i, &desired);
	desired.i += target.j * left.i;
	desired.j += target.j * left.j;
	desired.k += target.j * left.k;
	desired.i += target.k * up.i;
	desired.j += target.k * up.j;
	desired.k += target.k * up.k;
	vector3f offset;
	offset.i = desired.i - state->current.i;
	offset.j = desired.j - state->current.j;
	offset.k = desired.k - state->current.k;
	vector3f normalized = offset;
	real length = normalize3d(&normalized);
	real step = g_game_time_globals->seconds_per_tick * state->rate;
	vector3f motion;
	if (length > step)
		vector3f_scale(&normalized, step, &motion);
	else
		motion = offset;
	vector3f_add(&motion, &state->current, &out->velocity);
	*ticks = *ticks - 1 < 0 ? 0 : *ticks - 1;
}

/* a node of a 2d tree: the line i * x + j * y = d, and the children in front of it and behind it. A child
   with the top bit set is another node, one without it is a sector, and NONE is nothing. */
struct s_tree2d_node
{
	real i;
	real j;
	real d;
	long front;
	long back;
};

/* the 2d trees of the pathfinding data: leaves holds the root of the tree of each structure surface, nodes
   the nodes of all trees */
struct s_tree2d
{
	byte unknown00[0x10];
	long leaf_count;
	long *leaves;
	long node_count;
	s_tree2d_node *nodes;
};

/* the sector that holds the point, found by walking the tree down from index (a child as in s_tree2d_node),
   or NONE */
// @retail 0x1fa590
long pathfinding_find_sector_leaf(long index, point2f const *point, s_tree2d const *tree)
{
	while (index != NONE)
	{
		s_tree2d_node *node;

		if (!(index & k_tree2d_node_flag))
			return index;

		index &= k_tree2d_index_mask;
		if (index < 0 || index >= tree->node_count)
			break;

		node = &tree->nodes[index];
		if (node->i * point->x + node->j * point->y - node->d > 0.0)
			index = node->front;
		else
			index = node->back;
	}

	return NONE;
}

// Gets the place of the tree root of a structure surface, or null when there is no such surface.
// With an object hit (object_index != NONE) the result is null too.
// @retail 0x1fa5e0
long *pathfinding_get_surface_root(s_tree2d const *tree, long index, long object_index)
{
	long *result = 0;

	if (object_index == NONE && index >= 0 && index < tree->leaf_count)
		result = &tree->leaves[index];
	return result;
}

/* Sets the up direction of a sector from the first matching direction flag; leaves vector unchanged if none
   is set. */
// @retail 0x1fa600
inline void pathfinding_get_sector_up(vector3f *vector, long flags)
{
	if (flags & k_sector_up_positive_z_flag)
	{
		vector->i = 0.0f;
		vector->j = 0.0f;
		vector->k = 1.0f;
	}
	else if (flags & k_sector_up_negative_z_flag)
	{
		vector->i = 0.0f;
		vector->j = 0.0f;
		vector->k = -1.0f;
	}
	else if (flags & k_sector_up_positive_y_flag)
	{
		vector->i = 0.0f;
		vector->j = 1.0f;
		vector->k = 0.0f;
	}
	else if (flags & k_sector_up_negative_y_flag)
	{
		vector->i = 0.0f;
		vector->j = -1.0f;
		vector->k = 0.0f;
	}
	else if (flags & k_sector_up_positive_x_flag)
	{
		vector->i = 1.0f;
		vector->j = 0.0f;
		vector->k = 0.0f;
	}
	else if (flags & k_sector_up_negative_x_flag)
	{
		vector->i = -1.0f;
		vector->j = 0.0f;
		vector->k = 0.0f;
	}
}

/* a collision surface of the structure: flag 8 marks one that can break, and bit is its place in the mask of
   intact surfaces */
struct s_surface_flags
{
	byte unknown0[4];
	byte flags;
	byte bit;
	byte unknown6[2];
};

struct s_structure_view
{
	byte unknown00[0x2c];
	s_surface_flags *flags;
};

/* the loaded structure, as read here: first is the address of the pathfinding data, and count is 0 when
   there is none */
struct s_structure_pathfinding_view
{
	byte unknown00[0x18];
	s_structure_view *structure;
	byte unknown1c[0xc4 - 0x1c];
	long count;
	long first;
};

// Checks whether the breakable surface that a sector lies on is broken. Only the first breakable surface
// record in the sector's chain counts. Its object_index selects the instance's intact mask,
// or the structure's mask for NONE.
// @retail 0x1fa6b0
bool pathfinding_sector_has_broken_surface(s_pathfinding_data const *pathfinding, s_pathfinding_node const *node)
{
	bool result = false;
	long index;

	for (index = node->first_surface; index != NONE; index = pathfinding->surfaces[index].next)
	{
		s_pathfinding_surface *record = &pathfinding->surfaces[index];

		if (record->type == _pathfinding_surface_breakable)
		{
			s_surface_flags *flags = &((s_structure_pathfinding_view *)g_loaded_level_section)->structure->flags[record->index];

			if (flags->flags & k_collision_surface_breakable_flag)
			{
				dword bit = flags->bit;
				dword *bits = (dword *)breakable_surface_intact_mask(record->object_index);

				result = (bits[bit >> 5] & (1 << (bit & 31))) == 0;
			}
			break;
		}
	}

	return result;
}

// Visits the edges in edge surface records before walking the sector's edge ring. The iterator gives
// the direction and the vertex reached along each edge. Returns null at the end or after the step limit.
// @retail 0x1fa720
s_pathfinding_edge *pathfinding_edge_iterator_next(s_edge_iterator *iterator)
{
	s_pathfinding_edge *edge = 0;

	while (iterator->surface_index != NONE)
	{
		s_pathfinding_surface *surface;

		iterator->previous_surface_index = iterator->surface_index;
		iterator->edge_index = (word)NONE;
		surface = &iterator->pathfinding->surfaces[iterator->previous_surface_index];
		iterator->surface_index = surface->next;
		if (surface->type == _pathfinding_surface_edge)
		{
			iterator->edge_index = (word)surface->index;
			edge = &iterator->pathfinding->edges[iterator->edge_index];
			iterator->forward = edge->surface == iterator->surface;
			goto found;
		}
	}

	if (iterator->next_edge_index != (word)NONE)
	{
		iterator->edge_index = iterator->next_edge_index;
		iterator->previous_surface_index = NONE;
		edge = &iterator->pathfinding->edges[iterator->edge_index];
		iterator->forward = edge->surface == iterator->surface;
		iterator->next_edge_index = edge->next_edges[iterator->forward];
		if (iterator->next_edge_index == iterator->first_edge_index)
			iterator->next_edge_index = (word)NONE;
found:
		if (iterator->forward)
			iterator->vertex = edge->vertices[0];
		else
			iterator->vertex = edge->vertices[1];
	}

	if (++iterator->count > k_edge_iterator_maximum_steps)
		edge = 0;
	return edge;
}

// Gets the address of the pathfinding data of the current structure, or 0 if it has none.
// @retail 0x1fa7f0
long pathfinding_get_current_block(void)
{
	s_structure_pathfinding_view *globals = (s_structure_pathfinding_view *)g_loaded_level_section;
	long result = 0;

	if (globals->count > 0)
		result = globals->first;
	return result;
}

/* Flight controls use i for forward movement and j for movement to the left. */
struct s_flight_control_input
{
	byte unknown00[0xdc];
	vector3f control;
};

/* the calculated move: orientation is the direction of the movement animation */
struct s_flight_direction_result
{
	long unknown0;
	long orientation;
};

// Chooses the direction of the flight animation from the stronger of the two horizontal controls.
// @retail 0x1faeb0
void character_physics_select_flight_direction(s_flight_control_input const *input, s_flight_direction_result *result)
{
	result->orientation = _flight_direction_idle;
	if (fabs(input->control.i) < fabs(input->control.j))
	{
		if (input->control.j < -0.0001f)
			result->orientation = _flight_direction_right;
		else if (input->control.j > 0.0001f)
			result->orientation = _flight_direction_left;
	}
	else
	{
		if (input->control.i < -0.0001f)
			result->orientation = _flight_direction_back;
		else if (input->control.i > 0.0001f)
			result->orientation = _flight_direction_forward;
	}
}

/* the recovery of a flying character: the ticks left, and the angular velocity of its turn upright */
struct s_character_flight_recovery
{
	long ticks;
	vector3f vector;
};

// Gives a flying character 1.5 seconds to right itself after a fall, starting without angular velocity.
// @retail 0x1faf30
void character_physics_start_flight_recovery(s_character_flight_recovery *timer)
{
	timer->ticks = real_to_long((real)g_game_time_globals->ticks_per_second * k_flight_recovery_seconds);
	timer->vector = *g_real_math_zero_vector3d;
}

/* the sectors of one collision part of an object: the key of the part, and its first and last sector */
struct s_contact_surface_range
{
	long key;
	long first;
	long last;
	long unknown0c;
};

/* an object or a structure instance with sectors of its own: first and last are those of an instance, ranges
   those of the parts of an object */
struct s_contact_surface_owner
{
	long unknown00;
	long first;
	long last;
	long range_count;
	s_contact_surface_range *ranges;
	byte unknown14[8];
};

/* the pathfinding data, as read here: mapping starts with the owner of each structure instance */
struct s_contact_surface_table
{
	long count;
	byte unknown04[0x30 - 4];
	long owner_count;
	s_contact_surface_owner *owners;
	byte unknown38[8];
	long mapping_count;
	short (*mapping)[2];
};

struct s_bsp3d;

// Finds the sector at a collision hit, or NONE. The full BSP key selects an object's sector range.
// For that range or a structure instance, surface_index counts from its first sector. For the structure itself,
// the point projects along the plane's dominant axis for a search in the surface's 2D tree.
// @retail 0x1fa3a0
long pathfinding_find_contact_sector(long structure_index, long surface_index, long object_index,
	long bsp_key, point3f const *point)
{
	/* The references to node_index and the tree root match the original's code. */
	long const *bsp_key_reference = &bsp_key;
	long result = NONE;
	long type = object_index != NONE ? _contact_surface_object :
		(structure_index != NONE ? _contact_surface_structure_instance : _contact_surface_structure);
	byte *globals = (byte *)g_loaded_level_section;
	long table_count = *(long *)(globals + 0xc4);
	s_contact_surface_table *table = NULL;
	if (table_count > 0)
		table = *(s_contact_surface_table **)(globals + 0xc8);
	if (table)
	{
		switch (type)
		{
		case _contact_surface_object:
		{
			short owner_index = path_get_object_owner_index(object_index);
			if (owner_index >= 0 && owner_index < table->owner_count)
			{
				s_contact_surface_owner *owner = &table->owners[owner_index];
				for (short i = 0; i < owner->range_count; i++)
				{
					s_contact_surface_range *range = &owner->ranges[i];
					if (range->key == *bsp_key_reference)
					{
						result = range->first;
						if (result == NONE || surface_index < 0 || surface_index > range->last - result)
							result = NONE;
						else
						{
							result += surface_index;
							if (result < 0 || result >= table->count)
								result = NONE;
						}
						break;
					}
				}
			}
		}
		break;
		case _contact_surface_structure_instance:
			if (structure_index >= 0 && structure_index < table->mapping_count)
			{
				short owner_index = table->mapping[structure_index][0];
				if (owner_index >= 0 && owner_index < table->owner_count)
				{
					s_contact_surface_owner *owner = &table->owners[owner_index];
					long first = owner->first;
					if (first == NONE)
						result = NONE;
					else if (surface_index < 0 || surface_index > owner->last - first)
						result = NONE;
					else
					{
						result = first + surface_index;
						if (result < 0 || result >= table->count)
							result = NONE;
					}
				}
			}
			break;
		case _contact_surface_structure:
		{
			s_collision_surface_list *bsp = g_structure_collision_bsp;
			if (bsp && surface_index != NONE)
			{
				long *surface_root = pathfinding_get_surface_root((s_tree2d *)table, surface_index, object_index);
				if (surface_root)
				{
					byte *surfaces = *(byte **)((byte *)bsp + 0x2c);
					plane3f plane;
					short axis = vector3f_get_dominant_axis((vector3f *)bsp3d_get_plane((s_bsp3d *)bsp,
						*(short *)(surfaces + surface_index * (long)sizeof(s_surface_flags)), &plane));
					byte side = ((real *)&plane)[axis] > 0.0f;
					point2f projected;
					point3f_project_along_axis((real const *)point, axis, side, (real *)&projected);
					long root_index = *surface_root;
					long const &root_reference = root_index;
					result = pathfinding_find_sector_leaf(root_reference, &projected, (s_tree2d *)table);
				}
			}
		}
		break;
		}
	}
	return result;
}

// The angular velocity below which a flying character counts as at rest: 2 degrees a second, in radians.
real g_character_physics_flight_rest_turn_rate = g_character_flight_rest_threshold;

/* Turns a flying biped or creature toward the requested facing, adjusted for vertical input.
   At near rest with negligible input, it keeps its heading if the facing dot product exceeds threshold.
   Forward input banks the flyer into the requested turn. Sidestepping also banks it.
   The last parameter holds the bank angle in radians, positive to the right. Always returns true. */
// @retail 0x1faf80
bool character_physics_steer_flight(long object_index, void const *settings_pointer, vector3f *facing, vector3f const *control,
	real threshold, real *turn)
{
	s_slot_object_view *object = object_get(object_index);
	s_biped_movement_flying const *settings = (s_biped_movement_flying const *)settings_pointer;
	vector3f desired;
	real speed_squared = object->velocity.i * object->velocity.i + object->velocity.j * object->velocity.j +
		object->velocity.k * object->velocity.k;
	real limit_squared = g_character_physics_flight_rest_turn_rate * g_character_physics_flight_rest_turn_rate;
	if (speed_squared < 0.25f &&
		((s_object_common_datum *)object)->angular_velocity.i * ((s_object_common_datum *)object)->angular_velocity.i +
		((s_object_common_datum *)object)->angular_velocity.j * ((s_object_common_datum *)object)->angular_velocity.j +
		((s_object_common_datum *)object)->angular_velocity.k * ((s_object_common_datum *)object)->angular_velocity.k < limit_squared &&
		control->i * control->i + control->j * control->j + control->k * control->k < 0.0001f &&
		object->forward.k * facing->k + object->forward.j * facing->j + object->forward.i * facing->i > threshold)
		desired = object->forward;
	else
	{
		real vertical = settings->pitch_ratio * control->k;
		desired = *facing;
		if (vertical != 0.0f)
		{
			desired.k += vertical;
			if (vector3f_normalize_get_length(&desired) == 0.0f)
				desired = *facing;
		}
	}
	vector3f const *up = &((s_object_common_datum *)object)->up;
	vector3f *forward = &object->forward;
	/* The operand order matches the original's code. */
	vector3f right;
	right.i = forward->j * up->k - ((s_object_common_datum *)object)->up.j * forward->k;
	right.j = up->i * forward->k - up->k * forward->i;
	right.k = up->j * forward->i - up->i * forward->j;
	real bank_scale = (facing->k * right.k + facing->j * right.j + facing->i * right.i) * 3.3333332538604736f;
	bank_scale *= control->i;
	bank_scale -= control->j;
	/* Only the right bank target is capped at 1.5 times the configured angle. */
	if (bank_scale > 1.5f)
		bank_scale = 1.5f;
	real target = settings->bank_angle * bank_scale;
	/* A reversal uses the full apply time. As the bank approaches its target from the same
	   side, the timing shifts toward the decay time. */
	real fraction;
	if (*turn * target <= 0.0f)
		fraction = 1.0f;
	else if ((target >= 0.0f ? target : -target) > 0.001f)
	{
		real ratio = *turn / target;
		fraction = 1.0f - (ratio > 1.0f ? 1.0f : ratio);
	}
	else
		fraction = 0.0f;
	real bank_duration_ticks = ((1.0f - fraction) * settings->bank_decay_time + settings->bank_apply_time * fraction) *
		(real)g_game_time_globals->ticks_per_second;
	if (bank_duration_ticks > 0.0f)
		target = (target - *turn) / bank_duration_ticks + *turn;
	*turn = target;
	real limits[4] = { -k_pi, k_pi, -k_half_pi, k_half_pi };
	/* Zero angular acceleration makes the turn immediate. */
	if (settings->angular_acceleration_maximum == 0.0f)
		*forward = desired;
	else
		unit_turn_direction_within_limits(NULL, forward, &desired, g_game_time_globals->seconds_per_tick,
			&((s_object_common_datum *)object)->angular_velocity, limits,
			settings->angular_velocity_maximum, settings->angular_acceleration_maximum);
	return true;
}

// During recovery, ticks points to an s_character_flight_recovery. The flyer turns upright and ends
// recovery when the rotation for this tick is zero. Otherwise the bank angle determines its up direction.
// @retail 0x1faa20
void character_physics_orient_flyer(vector3f *forward, vector3f *up, byte const *state, long *ticks)
{
	if (*ticks > 0)
	{
		*up = ((s_biped_movement_input const *)state)->up;
		*forward = ((s_biped_movement_input const *)state)->forward;
		vector3f const *global_up = g_real_math_up3d;
		s_biped_movement const *settings = ((s_biped_movement_input const *)state)->definition;
		real limits[4] = { -k_pi, k_pi, -k_pi, k_pi };
		vector3f *velocity = &((s_character_flight_recovery *)ticks)->vector;
		unit_turn_direction_within_limits(NULL, up, global_up, g_game_time_globals->seconds_per_tick, velocity, limits,
			settings->flying_physics.angular_velocity_maximum, settings->flying_physics.angular_acceleration_maximum);
		vector3f axis = *velocity;
		real length = vector3f_normalize_get_length(&axis);
		real angle = length * g_game_time_globals->seconds_per_tick;
		real cosine = (real)cos(angle);
		real sine = (real)sin(angle);
		rotate_direction(up, &axis, sine, cosine);
		vector3f offset;
		vector3f_scale(up, dot3f(up, forward), &offset);
		forward->i -= offset.i;
		forward->j -= offset.j;
		forward->k -= offset.k;
		if (vector3f_normalize_get_length(forward) == 0.0f)
		{
			*up = *g_real_math_up3d;
			*forward = *g_real_math_forward3d;
		}
		if (angle == 0.0f)
			*ticks = 0;
	}
	else
	{
		vector3f axis;
		cross3f(forward, g_real_math_up3d, &axis);
		vector3f base;
		cross3f(&axis, forward, &base);
		if (vector3f_normalize_get_length(&base) == 0.0f)
		{
			base = *g_real_math_forward3d;
			axis = *g_real_math_left3d;
		}
		real cosine = (real)cos(((s_biped_movement_input const *)state)->bank_angle);
		real sine = (real)sin(((s_biped_movement_input const *)state)->bank_angle);
		vector3f_scale(&base, cosine, &base);
		vector3f_normalize_get_length(&axis);
		up->i = axis.i * sine + base.i;
		up->j = axis.j * sine + base.j;
		up->k = axis.k * sine + base.k;
		vector3f_normalize_get_length(forward);
		vector3f offset;
		vector3f_scale(forward, dot3f(up, forward), &offset);
		up->i -= offset.i;
		up->j -= offset.j;
		up->k -= offset.k;
		vector3f_normalize_get_length(up);
	}
}
