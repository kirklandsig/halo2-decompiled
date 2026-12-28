// @flags /O2 /Ob1 /arch:SSE /Gr
/* The parts of a path an actor does not walk: jumps, climbs, vertical moves, vaults and leaps.
   Start at path_build_transition_endpoints. It finds where a jump, climb or vertical move between two
   sectors starts and ends. A sector is a ground or wall polygon in the path search.
   Other functions check jump, climb and vault limits or choose a marker on an obstacle for a vault,
   leap or climb. A marker is a named place on an object's model.
   path_build_animation_start_transform finds where the unit, the actor's body, stands when an animation
   starts. path_align_animation_starts matches the starting poses of two animations. */
#include "string_handles.h"
#include "base_definitions.h"
#include "ai_globals_definition.h"
#include "globals.h"
#include "actor_shared_records.h"
#include "path_point_positions.h"
#include "normalize3d.h"
#include "dot_product_jki.h"
#include <float.h>
#include "path_transitions.h"
#include "vector_magnitudes.h"
#include "character_tag_accessors.h"
#include "unit_animation_access.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "projectiles.h"
#include "path_sector_traces.h"

/* The start animation lookup tries "any" before idle. These flags from animation_state.h are
   k_animation_set_tries_default_set_flag (2) and k_animation_set_is_unused_flag (1). */
enum
{
	k_animation_start_lookup_flags = 3
};

/* An s_pathfinding_surface records a way from one sector to another. These are the types that this file finds
   endpoints for. A climb plays _animation_climb. A vertical move climbs in _animation_mode_vertical, where the
   animation carries the unit.
   Type 6 is a jump onto a perch, a place where an actor takes _unit_pose_perch.
   actor_path_maneuvers.h has the same names for path.cpp and for the steps of an actor's route. */
enum
{
	_path_surface_jump = 1,
	_path_surface_vertical = 2,
	_path_surface_climb = 5,
	_path_surface_perch_jump = 6
};

/* String handles for object markers used to vault, leap and climb. */
enum
{
	_marker_vault_0 = 0x0f000526,
	_marker_vault_1 = 0x11000527,
	_marker_leap_0 = 0x0f00052a,
	_marker_leap_1 = 0x1100052b,
	_marker_leap_2 = 0x1000052c,
	_marker_climb_1 = 0x1100052f,
	_marker_climb_2 = 0x10000530
};

/* The character can use vault markers selected by bits 0 and 1, leap markers by bits 5 to 7 and climb
   markers by bits 11 and 12. Only the low word of s_character_movement_view::marker_flags is needed here.
   path.h names the climb markers. path_collect_outgoing_links allows climb type 0 when bit 10 and the surface
   both allow it. */
#define k_vault_marker_0_flag 1
#define k_vault_marker_1_flag 2
#define k_vault_marker_flags_mask 3
#define k_leap_marker_0_flag 0x20
#define k_leap_marker_1_flag 0x40
#define k_leap_marker_2_flag 0x80
#define k_climb_marker_flags_shift 10
#define k_climb_marker_shifted_mask 6

/* Geometry thresholds for upright markers, marker spans and vertical fallback traces. */
#define k_upright_marker_cosine_threshold 0.95f
#define k_minimum_segment_length_squared 0.0001f
#define k_vertical_fallback_trace_distance 0.2f

/* Storage for the result of a ground probe. It holds the whole record, as path_probe_ground_along_axis
   reads fields near its end. */
struct s_transition_collision
{
	s_collision_test_result result;
};

// Returns true if the jump type can carry the actor from start to end and between the alternate
// points if both are supplied. Tests the high arc at the type's launch speed, or straight aim
// with nonpositive gravity or when horizontal distance and rise are both at most 0.0001 units.
// A drop must also be below the type's limit, if it has one.
// @retail 0x26f150
bool path_is_jump_feasible(short jump_type, point3f const *start, point3f const *alternate_start,
	point3f const *end, point3f const *alternate_end)
{
	// The speed lookup stays expanded here to match the original code.
	real speed = 0.f;
	if (jump_type >= 0 && jump_type < k_jump_height_count && g_globals_tag && g_globals_tag->ai_globals_count > 0)
	{
		speed = g_globals_tag->ai_globals->jump_speeds[jump_type];
	}
	if (start->z > end->z || (alternate_start && alternate_end && alternate_start->z > alternate_end->z))
	{
		real maximum_drop = 0.f;
		// The larger drop must be below this jump type's limit in jump_heights. Zero disables the limit.
		if (jump_type >= 0 && jump_type < k_jump_height_count && g_globals_tag && g_globals_tag->ai_globals_count > 0)
		{
			maximum_drop = g_globals_tag->ai_globals->jump_heights[jump_type];
		}
		real drop = start->z - end->z;
		if (alternate_start && alternate_end && !(drop > alternate_start->z - alternate_end->z))
		{
			drop = alternate_start->z - alternate_end->z;
		}
		if (maximum_drop != 0.f && !(maximum_drop > drop))
		{
			return false;
		}
	}
	vector3f direction;
	bool result = projectile_solve_ballistic_arc(speed, 1.f, start, end, NULL, NULL, NULL, true,
		&direction, NULL, NULL, NULL, NULL, NULL);
	if (result && alternate_start && alternate_end)
	{
		result = projectile_solve_ballistic_arc(speed, 1.f, alternate_start, alternate_end, NULL, NULL, NULL,
			true, &direction, NULL, NULL, NULL, NULL, NULL);
	}
	return result;
}

// Returns the launch speed for jump types 0 to 5, or zero for any other type or missing AI globals.
// @retail 0x26f290
real path_get_jump_speed(short jump_type)
{
	real speed = 0.f;
	s_tag_header_globals *globals = g_globals_tag;
	if (jump_type >= 0 && jump_type < k_jump_height_count && globals && globals->ai_globals_count > 0)
	{
		speed = globals->ai_globals->jump_speeds[jump_type];
	}
	return speed;
}

// Returns true if the change in height from start to end is within the range of an allowed climb type.
// Only types 1 and 2 (bits 11 and 12 of the marker flags) are tested. The mask excludes type 0 (bit 10).
// @retail 0x26f2d0
bool path_can_climb_height(point3f const *start, point3f const *end, s_path_settings const *settings)
{
	bool result = false;
	long climb_flags = ((dword)settings->marker_flags >> k_climb_marker_flags_shift) & k_climb_marker_shifted_mask;
	for (short climb_type = 0; climb_type < k_climb_type_count; climb_type++)
	{
		if ((climb_flags & (1 << climb_type)) && climb_type >= 0 && climb_type < k_climb_type_count &&
			g_globals_tag && g_globals_tag->ai_globals_count > 0)
		{
			real_bounds bounds =
			{
				g_globals_tag->ai_globals->climb_height_bounds[climb_type].lo,
				g_globals_tag->ai_globals->climb_height_bounds[climb_type].hi
			};
			real height = end->z - start->z;
			result = height >= bounds.lo && height <= bounds.hi;
			if (result)
			{
				break;
			}
		}
	}
	return result;
}

// Returns true if the end height minus the start height is within the range of an allowed vault type.
// Bits 0 and 1 of the marker flags select the types to test.
// @retail 0x26f360
bool path_can_vault_height(point3f const *start, point3f const *end, s_path_settings const *settings)
{
	bool result = false;
	long vault_flags = settings->marker_flags & k_vault_marker_flags_mask;
	s_tag_header_globals *globals = g_globals_tag;
	for (short vault_type = 0; vault_type < k_vault_type_count; vault_type++)
	{
		if ((vault_flags & (1 << vault_type)) && vault_type >= 0 && vault_type < k_vault_type_count &&
			globals && globals->ai_globals_count > 0)
		{
			real_bounds bounds =
			{
				globals->ai_globals->vault_height_bounds[vault_type].lo,
				globals->ai_globals->vault_height_bounds[vault_type].hi
			};
			real height = end->z - start->z;
			result = height >= bounds.lo && height <= bounds.hi;
			if (result)
			{
				break;
			}
		}
	}
	return result;
}

// Returns true if the marker's forward axis is within about 18 degrees of straight up.
// @retail 0x26f8f0
bool path_marker_is_upright(s_object_marker const *marker)
{
	bool result = false;
	if (g_real_math_up3d->k * marker->matrix.forward.k + g_real_math_up3d->j * marker->matrix.forward.j +
		marker->matrix.forward.i * g_real_math_up3d->i > k_upright_marker_cosine_threshold)
	{
		result = true;
	}
	return result;
}

// Collects visible vault markers allowed by bits 0 and 1 and returns their count.
// object_find_markers can take them from the object's parent or holder instead.
// A failed lookup writes a fallback marker that does not count, even at zero capacity.
// @retail 0x26f930
short path_collect_vault_markers(long object_index, s_object_marker *markers, short capacity, word flags)
{
	short count = 0;
	if (flags & k_vault_marker_0_flag)
	{
		count = object_find_markers(object_index, _marker_vault_0, markers, capacity, false);
	}
	if (count < capacity && (flags & k_vault_marker_1_flag))
	{
		count += object_find_markers(object_index, _marker_vault_1, markers + count, capacity - count, false);
	}
	return count;
}

// Collects visible leap markers allowed by bits 5 to 7 and returns their count.
// Their source and the fallback are as in path_collect_vault_markers.
// @retail 0x26fbf0
short path_collect_leap_markers(long object_index, s_object_marker *markers, short capacity, word flags)
{
	short count = 0;
	if (flags & k_leap_marker_0_flag)
	{
		count = object_find_markers(object_index, _marker_leap_0, markers, capacity, false);
	}
	if (count < capacity && (flags & k_leap_marker_1_flag))
	{
		count += object_find_markers(object_index, _marker_leap_1, markers + count, capacity - count, false);
	}
	if (count < capacity && (flags & k_leap_marker_2_flag))
	{
		count += object_find_markers(object_index, _marker_leap_2, markers + count, capacity - count, false);
	}
	return count;
}

// Collects visible climb markers allowed by bits 11 and 12 and returns their count.
// Their source and the fallback are as in path_collect_vault_markers.
// @retail 0x26fe20
short path_collect_climb_markers(long object_index, s_object_marker *markers, short capacity, word flags)
{
	short count = 0;
	if (flags & k_climb_marker_1_flag)
	{
		count = object_find_markers(object_index, _marker_climb_1, markers, capacity, false);
	}
	if (count < capacity && (flags & k_climb_marker_2_flag))
	{
		count += object_find_markers(object_index, _marker_climb_2, markers + count, capacity - count, false);
	}
	return count;
}

// Writes the point displaced by t times the vector.
static inline void point_along_vector(point3f const *point, vector3f const *vector, real t, point3f *result)
{
	result->x = vector->i * t + point->x;
	result->y = vector->j * t + point->y;
	result->z = vector->k * t + point->z;
}

// Writes the nearest allowed point on the marker's span to out and always returns true.
// The span starts at the marker and runs along its up axis for the length of its scale.
// A nonpositive scale gives the marker's position. The point keeps the margin from both ends
// if the span is longer than twice the margin.
// @retail 0x270130
bool path_project_onto_marker(s_object_marker const *marker, point3f const *position, real margin, point3f *out)
{
	if (marker->scale > 0.f)
	{
		vector3f delta;
		vector3d_from_points3d(&marker->matrix.position, position, &delta);
		real distance = dot3f(&delta, &marker->matrix.up);
		if (distance < 0.f)
		{
			distance = 0.f;
		}
		else if (distance > marker->scale)
		{
			distance = marker->scale;
		}
		if (marker->scale > margin * 2.f)
		{
			if (margin > distance)
			{
				distance = margin;
			}
			else if (distance > marker->scale - margin)
			{
				distance = marker->scale - margin;
			}
		}
		else
		{
			/* A short span allows either endpoint. The repeated clamp matches the original's code. */
			if (distance < 0.f)
			{
				distance = 0.f;
			}
			else if (distance > marker->scale)
			{
				distance = marker->scale;
			}
		}
		point_along_vector(&marker->matrix.position, &marker->matrix.up, distance, out);
	}
	else
	{
		*out = marker->matrix.position;
	}
	return true;
}

/* Each of the three searches chooses among the first 32 markers collected for the allowed kinds.
   The collectors fill the array in marker kind order. The search tests whether a marker is upright
   only after collection, so a tilted marker takes up a slot too.
   The movement lookup returns an address as a long. The collectors take just the low word
   of the movement flags. */

// Returns true if it finds and copies the upright leap marker whose origin is nearest to the actor.
// Returns false if none qualifies. Only after choosing does it project the actor onto the span,
// if a point was requested.
// @retail 0x26fc80
bool path_choose_leap_marker(long actor_index, long object_index, real margin, s_object_marker *leap_marker_out, point3f *point)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	s_character_movement_view const *movement =
		(s_character_movement_view const *)character_movement_settings_get(actor->character_index);
	if (movement)
	{
		s_object_marker markers[k_maximum_transition_markers];
		real best_distance_squared = FLT_MAX;
		short best_marker_index = NONE;
		short marker_count = path_collect_leap_markers(object_index, markers, k_maximum_transition_markers,
			*(word const *)&movement->marker_flags);
		for (short marker_index = 0; marker_index < marker_count; marker_index++)
		{
			s_object_marker *marker = &markers[marker_index];
			real alignment = dot3f(&marker->matrix.forward, g_real_math_up3d);
			if (alignment > k_upright_marker_cosine_threshold)
			{
				vector3f delta;
				vector3d_from_points3d(&marker->matrix.position, &actor->position, &delta);
				real distance_squared = length_sq3f(&delta);
				if (best_distance_squared > distance_squared)
				{
					best_distance_squared = distance_squared;
					best_marker_index = marker_index;
				}
			}
		}
		if (best_marker_index != NONE)
		{
			s_object_marker *selected_marker = leap_marker_out;
			*selected_marker = markers[best_marker_index];
			if (point && !path_project_onto_marker(selected_marker, &actor->position, margin, point))
			{
				*point = selected_marker->matrix.position;
			}
			result = true;
		}
	}
	return result;
}

// Scales the vector along a marker to get the displacement from one end to the other.
static __forceinline void path_scale_vector(vector3f const *vector, real scale, vector3f *result)
{
	result->i = vector->i * scale;
	result->j = vector->j * scale;
	result->k = vector->k * scale;
}

/* Returns the squared distance from the point to the nearest point of the segment. A segment with squared
   length at most 0.0001 counts as a single point at its start. */
static __forceinline real path_point_to_segment_distance_squared(point3f const *start, vector3f const *segment, point3f const *point)
{
	real squared_distance;
	real length_squared = segment->k * segment->k + segment->j * segment->j + segment->i * segment->i;
	if (length_squared > k_minimum_segment_length_squared)
	{
		/* Written this way to match the original's code. */
		vector3f delta;
		vector3f *delta_pointer = &delta;
		delta_pointer->i = point->x - start->x;
		delta_pointer->j = point->y - start->y;
		delta_pointer->k = point->z - start->z;
		real t = (delta_pointer->k * segment->k + delta_pointer->j * segment->j + delta_pointer->i * segment->i) / length_squared;
		real clamped;
		if (t < 0.f)
		{
			clamped = 0.f;
		}
		else if (t > 1.f)
		{
			clamped = 1.f;
		}
		else
		{
			clamped = t;
		}
		t = 0.f - clamped;
		delta_pointer->i += segment->i * t;
		delta_pointer->j += segment->j * t;
		delta_pointer->k += segment->k * t;
		squared_distance = delta_pointer->k * delta_pointer->k + delta_pointer->j * delta_pointer->j + delta_pointer->i * delta_pointer->i;
	}
	else
	{
		vector3f offset;
		offset.i = start->x - point->x;
		offset.j = start->y - point->y;
		offset.k = start->z - point->z;
		squared_distance = offset.k * offset.k + offset.j * offset.j + offset.i * offset.i;
	}
	return squared_distance;
}

// Returns true if it copies the upright climb marker whose span is nearest to the actor.
// The margin applies only to the optional point after selection.
// @retail 0x26fe90
bool path_choose_climb_marker(long actor_index, long object_index, real margin, s_object_marker *out, point3f *point)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	s_character_movement_view const *movement =
		(s_character_movement_view const *)character_movement_settings_get(actor->character_index);
	if (movement)
	{
		s_object_marker markers[k_maximum_transition_markers];
		real best_distance_squared = FLT_MAX;
		short best_marker_index = NONE;
		short marker_count = path_collect_climb_markers(object_index, markers, k_maximum_transition_markers,
			*(word const *)&movement->marker_flags);
		for (short marker_index = 0; marker_index < marker_count; marker_index++)
		{
			if (dot3f(&markers[marker_index].matrix.forward, g_real_math_up3d) > k_upright_marker_cosine_threshold)
			{
				vector3f segment;
				path_scale_vector(&markers[marker_index].matrix.up, markers[marker_index].scale, &segment);
				real distance_squared = path_point_to_segment_distance_squared(
					&markers[marker_index].matrix.position, &segment, &actor->position);
				if (best_distance_squared > distance_squared)
				{
					best_distance_squared = distance_squared;
					best_marker_index = marker_index;
				}
			}
		}
		if (best_marker_index != NONE)
		{
			*out = markers[best_marker_index];
			if (point && !path_project_onto_marker(out, &actor->position, margin, point))
			{
				*point = out->matrix.position;
			}
			result = true;
		}
	}
	return result;
}

// Returns true if it copies the upright vault marker with the lowest weighted distance
// from the actor to its projection by path_project_onto_marker.
// The weight ranges from 1 along the marker's left axis to 3 perpendicular to it.
// @retail 0x26f990
bool path_choose_vault_marker(long actor_index, long object_index, real margin, s_object_marker *out, point3f *point)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	s_character_movement_view const *movement =
		(s_character_movement_view const *)character_movement_settings_get(actor->character_index);
	if (movement)
	{
		s_object_marker markers[k_maximum_transition_markers];
		short best_marker_index = NONE;
		real best_distance = FLT_MAX;
		point3f best_point;
		short marker_count = path_collect_vault_markers(object_index, markers, k_maximum_transition_markers,
			*(word const *)&movement->marker_flags);
		for (short marker_index = 0; marker_index < marker_count; marker_index++)
		{
			if (dot3f(&markers[marker_index].matrix.forward, g_real_math_up3d) > k_upright_marker_cosine_threshold)
			{
				point3f projected_point;
				path_project_onto_marker(&markers[marker_index], &actor->position, margin, &projected_point);
				vector3f delta;
				vector3d_from_points3d(&projected_point, &actor->position, &delta);
				real weighted_distance = normalize3d(&delta);
				real left_alignment = dot3f(&delta, &markers[marker_index].matrix.left);
				weighted_distance *= (real)(3.f / (1.f + 2.f * fabs(left_alignment)));
				if (best_distance > weighted_distance)
				{
					best_distance = weighted_distance;
					best_marker_index = marker_index;
					best_point = projected_point;
				}
			}
		}
		if (best_marker_index != NONE)
		{
			*out = markers[best_marker_index];
			if (point)
			{
				*point = best_point;
			}
			result = true;
		}
	}
	return result;
}

// Returns true if it writes the unit's world transform at the start of the requested animation.
// mode, such as crouched or flying, and set, the action, name the animation. position and the
// horizontal unit vector forward place its origin in the world. If the animation is unavailable,
// the lookup tries idle.
// @retail 0x270240
bool path_build_animation_start_transform(long unit_index, long mode, long set, point3f const *position,
	vector3f const *forward, transform4x3f *out)
{
	bool result = false;
	/* Written this way to match the original's code. */
	struct
	{
		transform4x3f local;
		transform4x3f world;
	} matrices;
	if (unit_animation_get_start_matrix(unit_index, mode, set, k_animation_start_lookup_flags, &matrices.local, false))
	{
		matrix4x3_from_position_and_axes(&matrices.world, position, forward, g_real_math_up3d);
		matrix4x3_concatenate(&matrices.world, &matrices.local, out);
		result = true;
	}
	return result;
}

// Returns true if it places the second animation so both start at the same position and facing.
// position and the horizontal unit vector forward place the first. Either animation can fall back to idle.
// All outputs are optional. On a missed probe, location gets the placement and ground_sector_out gets NONE.
// @retail 0x2702a0
bool path_align_animation_starts(long actor_index, long mode, long set, long target_mode, long target_set,
	point3f const *position, vector3f const *forward, point3f *out_position,
	s_path_node_position *location, vector3f *out_forward, long *ground_sector_out)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	/* Kept in one struct to match the original's code. */
	struct
	{
		transform4x3f local;
		transform4x3f inverse;
		transform4x3f source;
	} matrices;
	if (path_build_animation_start_transform(actor->unit_index, mode, set, position, forward, &matrices.source) &&
		unit_animation_get_start_matrix(actor->unit_index, target_mode, target_set,
			k_animation_start_lookup_flags, &matrices.local, false))
	{
		// Undo the second animation's local start offset to find its placement in the world.
		// The concatenation replaces the local transform in matrices.local with that world placement.
		matrix4x3_invert(&matrices.local, &matrices.inverse);
		matrix4x3_concatenate(&matrices.source, &matrices.inverse, &matrices.local);
		if (out_position)
		{
			*out_position = matrices.local.position;
		}
		if (out_forward)
		{
			*out_forward = matrices.local.forward;
		}
		if (location || ground_sector_out)
		{
			// Read into a volatile local to match the original's code; unused.
			s_structure_bsp_tag *level_section = g_loaded_level_section;
			s_pathfinding_data *volatile unused_pathfinding = NULL;
			if (level_section->pathfinding_count > 0)
			{
				unused_pathfinding = level_section->pathfinding;
			}
			s_transition_collision collision;
			collision.result.material_type = NONE;
			long ground_sector_index = path_probe_ground_along_axis(g_real_math_up3d, &matrices.local.position, location, &collision.result);
			if (ground_sector_out)
			{
				*ground_sector_out = ground_sector_index;
			}
		}
		result = true;
	}
	return result;
}

// Returns true if it finds the starting pose for the animation or idle, or uses the supplied pose
// without an actor. With an actor, supply a horizontal unit vector for forward.
// All outputs are optional. A missed ground probe still succeeds and gives the start and sector NONE.
// @retail 0x270400
bool path_get_animation_start_location(long actor_index, long mode, long set, point3f const *position,
	vector3f const *forward, point3f *out_position, s_path_node_position *location, vector3f *out_forward, long *ground_sector_out)
{
	/* Written this way to match the original's code. */
	point3f const *const *position_reference = &position;
	bool result = false;
	transform4x3f matrix;
	if (actor_index != NONE)
	{
		s_actor_view *actor = actor_get(actor_index);
		if (path_build_animation_start_transform(actor->unit_index, mode, set, *position_reference, forward, &matrix))
		{
			if (out_position)
			{
				*out_position = matrix.position;
			}
			if (out_forward)
			{
				*out_forward = matrix.forward;
			}
			if (location || ground_sector_out)
			{
				// Read into a volatile local to match the original's code; unused.
				s_structure_bsp_tag *level_section = g_loaded_level_section;
				s_pathfinding_data *volatile unused_pathfinding = NULL;
				if (level_section->pathfinding_count > 0)
				{
					unused_pathfinding = level_section->pathfinding;
				}
				s_transition_collision collision;
				collision.result.material_type = NONE;
				long ground_sector_index = path_probe_ground_along_axis(g_real_math_up3d, &matrix.position, location, &collision.result);
				if (ground_sector_out)
				{
					*ground_sector_out = ground_sector_index;
				}
			}
			result = true;
		}
	}
	else
	{
		if (out_position)
		{
			*out_position = **position_reference;
		}
		if (out_forward)
		{
			*out_forward = *forward;
		}
		if (ground_sector_out || location)
		{
			// Read into a volatile local to match the original's code; unused.
			s_structure_bsp_tag *level_section = g_loaded_level_section;
			s_pathfinding_data *volatile unused_pathfinding = NULL;
			if (level_section->pathfinding_count > 0)
			{
				unused_pathfinding = level_section->pathfinding;
			}
			s_transition_collision collision;
			collision.result.material_type = NONE;
			long ground_sector_index = path_probe_ground_along_axis(g_real_math_up3d, *position_reference, location, &collision.result);
			if (ground_sector_out)
			{
				*ground_sector_out = ground_sector_index;
			}
		}
		result = true;
	}
	return result;
}

// Returns true if it writes both endpoints and sectors of a jump, climb or vertical move.
// The parent is the search node before the move. parent_point is where the route enters its sector.
// entry receives the start and out the destination. An endpoint's binding_index names the object node
// that it is relative to, or NONE for world space. Vertical moves keep the parent sector at the end.
// The starting sector can be NONE even on success, for example after a missed ground probe.
// @retail 0x26f3f0
bool path_build_transition_endpoints(long actor_index, s_path_node_position const *entry, s_path_search_state *state,
	s_pathfinding_data *pathfinding, long surface_index, s_path_node_position const *parent_point, long parent_sector_index,
	long *start_sector_out, s_path_node_position *out, long *end_sector_out)
{
	/* The caller passes the entry point of its own search node, which is meant to be changed here. */
	s_path_node_position *start_out = const_cast<s_path_node_position *>(entry);
	// The move type determines which vertex indices the surface holds.
	s_path_surface_link_view *surface = (s_path_surface_link_view *)&pathfinding->surfaces[surface_index];
	// Volatile to match the original's code.
	bool volatile result = false;
	switch (surface->type)
	{
	case _path_surface_jump:
	case _path_surface_perch_jump:
		/* Jumps use the same fraction along the takeoff and landing segments. The parent point projects onto
		   the takeoff segment at least one radius from each end, or halfway if it is too short.
		   If either segment is shorter than 0.0001 units, each point comes from its segment's first vertex. */
		/* The vertex words are unsigned. Widening them to long can never give NONE. */
		if (parent_point && (long)surface->takeoff_start_vertex_index != NONE && (long)surface->takeoff_end_vertex_index != NONE &&
			(long)surface->landing_start_vertex_index != NONE && (long)surface->landing_end_vertex_index != NONE)
		{
			point3f const *takeoff_start = &pathfinding->vertices[surface->takeoff_start_vertex_index];
			point3f const *takeoff_end = &pathfinding->vertices[surface->takeoff_end_vertex_index];
			point3f const *landing_start = &pathfinding->vertices[surface->landing_start_vertex_index];
			point3f const *landing_end = &pathfinding->vertices[surface->landing_end_vertex_index];
			vector3f takeoff_direction;
			vector3f landing_direction;
			vector3d_from_points3d(takeoff_start, takeoff_end, &takeoff_direction);
			real takeoff_length = vector3f_normalize_get_length(&takeoff_direction);
			if (takeoff_length > 0.f)
			{
				vector3d_from_points3d(landing_start, landing_end, &landing_direction);
				real landing_length = vector3f_normalize_get_length(&landing_direction);
				if (landing_length > 0.f)
				{
					// Project the parent point onto the takeoff segment. One too short for both margins gives its midpoint.
					real parent_projection = dot3f_jki((vector3f const *)&parent_point->point, &takeoff_direction);
					real takeoff_origin_projection = dot3f_jki((vector3f const *)takeoff_start, &takeoff_direction);
					real inverse_takeoff_length = 1.f / takeoff_length;
					real fraction = (parent_projection - takeoff_origin_projection) * inverse_takeoff_length;
					if (takeoff_length > state->source.radius * 2.f)
					{
						real margin = inverse_takeoff_length * state->source.radius;
						if (margin > fraction)
						{
							fraction = margin;
						}
						else if (fraction > 1.f - margin)
						{
							fraction = 1.f - margin;
						}
					}
					else
					{
						fraction = 0.5f;
					}
					// Place the takeoff and landing endpoints at the matching fraction along each segment.
					real takeoff_distance = fraction * takeoff_length;
					real landing_distance = fraction * landing_length;
					point_along_vector(takeoff_start, &takeoff_direction, takeoff_distance, &start_out->point);
					point_along_vector(landing_start, &landing_direction, landing_distance, &out->point);
					start_out->binding_index = parent_point->binding_index;
					out->binding_index = surface->destination_binding_index;
					*start_sector_out = parent_sector_index;
					*end_sector_out = surface->jump_destination_sector;
					result = true;
					return result;
				}
			}
			// Degenerate takeoff or landing segment: use the first vertex of each segment.
			start_out->point = *takeoff_start;
			start_out->binding_index = parent_point->binding_index;
			*start_sector_out = parent_sector_index;
			out->point = *landing_start;
			out->binding_index = surface->destination_binding_index;
			*end_sector_out = surface->jump_destination_sector;
			result = true;
		}
		return result;
	case _path_surface_climb:
		/* The second vertex places the climb animation or idle, which faces against the stored direction.
		   The move starts where a downward probe at the animation's start finds ground, or at that start if
		   the probe misses. Without an actor or either animation it starts at the parent point. */
		{
			point3f const *position = &pathfinding->vertices[surface->second_vertex];
			vector3f direction;
			direction.xyz = pathfinding->vertices[surface->climb_direction_vertex];
			vector3f_scale(&direction, -1.f, &direction);
			if (actor_index != NONE && path_get_animation_start_location(actor_index, _animation_climb, _animation_enter,
				position, &direction, NULL, start_out, NULL, start_sector_out))
			{
				out->point = *position;
				out->binding_index = parent_point->binding_index;
				*end_sector_out = surface->destination_sector;
				result = true;
				return result;
			}
			*start_out = *parent_point;
			*start_sector_out = parent_sector_index;
			out->point = *position;
			out->binding_index = parent_point->binding_index;
			*end_sector_out = surface->destination_sector;
			result = true;
		}
		return result;
	case _path_surface_vertical:
		/* The first vertex places the entry animation or idle, facing along the direction stored in the second
		   vertex. The move starts where a downward probe at the animation's start finds ground, or at that
		   start if the probe misses. Without an actor the probe is made at the destination itself. If neither
		   animation is available, the move starts where a trace of 0.2 units from the destination along
		   that direction ends. */
		{
			point3f const *vertices = state->pathfinding->vertices;
			point3f const *direction_point = &vertices[surface->second_vertex];
			point3f const *position = &vertices[surface->first_vertex];
			out->point = *position;
			out->binding_index = parent_point->binding_index;
			*end_sector_out = parent_sector_index;
			if (!path_get_animation_start_location(actor_index, _animation_mode_vertical, _animation_enter_vertical, position,
				(vector3f const *)direction_point, NULL, start_out, NULL, start_sector_out))
			{
				s_path_trace_result trace;
				path_trace_sectors(state->pathfinding, position, parent_sector_index, NONE,
					(vector3f const *)direction_point, k_vertical_fallback_trace_distance, NULL, &trace);
				start_out->point = trace.point;
				start_out->binding_index = parent_point->binding_index;
				*start_sector_out = trace.sector_index;
			}
			result = true;
		}
		return result;
	}
	return result;
}
