// @flags /O2 /arch:SSE /Gr
/* Path recovery (_behavior_path_recovery) tries to move an isolated actor to walkable ground.
   An actor counts as isolated if it stands outside the sectors (the patches of ground that paths use)
   or if a path search from its position finds fewer than eight nodes. Each node is a place in a sector.
   Searches for a place to shoot from (a firing position) can raise the isolation count
   when they find no finite route for such an actor. Repeated failures prompt the actor to try recovery.
   Empty searches leave the count alone. Even a route too long to use clears it.
   The actor tries a short move toward the nearest clearly visible tracked object (a prop),
   then up to eight headings around its facing. Start at actor_behavior_path_recovery_move, which decides what
   to try. actor_recovery_try_direction probes the ground one way and starts the move. The controls callback of
   this behavior is in actor_behavior_command_script.cpp. */

#include "collision_flags.h"
#include "base_definitions.h"
#include "actor_behavior.h"
#include "actor_shared_records.h"
#include "actor_path_movement.h"
#include "props.h"
#include "actor_path_maneuvers.h"
#include "vector_products.h"
#include <string.h>
#include "actor_behavior_path_recovery.h"
#include "vector_magnitudes.h"
#include "vector_basis_and_quaternion.h"
#include "actor_behavior_command_script.h"
#include "x87_round.h"
#include "path.h"
#include "path_sector_traces.h"
#include "ai_clump_iterators.h"
#include "object_scripted_changes.h"
#include "ai.h"
#include "ai_path_locations.h"
#include "layout_checks.h"
#include "collision_result.h"

/* The flags in s_recovery_state record which escapes the actor has tried. */
enum
{
	k_tried_nearest_prop_flag = 1,
	k_scanned_headings_flag = 4
};

enum
{
	k_recovery_probe_count = 4
};

// The headings in the order in which the actor tries them: straight ahead, three pairs from front to back, then
// straight back.
enum
{
	_heading_forward,
	_heading_forward_left,
	_heading_forward_right,
	_heading_left,
	_heading_right,
	_heading_back_left,
	_heading_back_right,
	_heading_back,
	k_recovery_heading_count
};

#define k_recovery_trace_distance 5.0f
#define k_probe_start_height 0.2f
#define k_probe_end_height 0.4f
#define k_probe_spacing 0.25f
#define k_maximum_probe_rise 0.1f
#define k_maximum_probe_drop 2.0f
#define k_recovery_extra_seconds 1.5f
#define k_recovery_extra_distance 0.5f
#define k_initial_prop_distance k_real_max
#define k_diagonal_component 0.70710677f
#define k_recovery_search_distance 20.0f

/* What the behavior remembers while it runs. It lies in the actor's s_slot, the record of one running behavior,
   after the header that every behavior has. */
struct s_recovery_state
{
	long flags;
	bool has_recovered;	/* a search has shown that the actor is no longer isolated */
	byte unused_slot_bytes[k_slot_local_bytes - (sizeof(long) + sizeof(bool))];
};

// Start and evaluate use the whole slot. Movement uses a pointer to the recovery state after the header.
struct s_recovery_slot
{
	s_slot_header header;
	s_recovery_state recovery;
};
CHECK_SIZE(s_recovery_slot, sizeof(s_slot));

short g_actor_path_recovery_priority = k_actor_priority_high;

// Writes the probe position to result by adding vector times distance to point.
static inline void actor_recovery_get_probe_point(point3f const *point, vector3f const *vector, real distance, point3f *result)
{
	result->x = vector->i * distance + point->x;
	result->y = vector->j * distance + point->y;
	result->z = vector->k * distance + point->z;
}

// Looks for walkable ground in this direction and starts a short move toward it. Returns true if the move starts.
// A sector is a patch of ground. It must be walkable and its first breakable surface, if any, must be intact.
// path is a search from the actor's own position, or null. A nonnull path also rules out sectors
// the search has reached, because the actor can already get to them.
// A later firing position search tests whether the actor is still isolated.
// @retail 0x1c19b0
bool __stdcall actor_recovery_try_direction(long actor_index, vector3f const *direction, s_path_search_state *path)
{
	s_actor_view *actor = actor_get(actor_index);
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	s_pathfinding_data *pathfinding = NULL;
	point3f origin;
	real height;
	real trace_distance;
	point3f start;
	short i;
	s_collision_trace_buffer collision;
	bool result = false;

	// The BSP is the loaded section of the level. Its pathfinding data describes the sectors.
	if (bsp->pathfinding_count > 0)
	{
		pathfinding = bsp->pathfinding;
	}
	height = actor->position.z;
	collision.result.material_type = NONE;
	trace_distance = 0.0f;
	origin = actor->position;

	// In a sector, trace up to five units ahead and up to one unit down to find the probe origin.
	if (actor->path_location.sector_index != NONE)
	{
		s_path_trace_result trace;

		path_trace_sectors(pathfinding, &actor->position, actor->path_location.sector_index, NONE, direction,
			k_recovery_trace_distance, NULL, &trace);
		origin = trace.point;
		trace_distance = trace.distance;
		if (collision_trace_line(k_collision_path_clearance_mask, &origin, g_real_math_down3d, actor->unit_index, NONE,
			&collision.result))
		{
			origin = collision.result.point;
		}
	}

	// Test progressively longer steps. A wall or steep change in height ends the scan.
	actor_recovery_get_probe_point(&origin, g_real_math_up3d, k_probe_start_height, &start);
	for (i = 0; i < k_recovery_probe_count; i++)
	{
		real probe_distance = (i + 1) * k_probe_spacing;
		point3f ahead;
		point3f end;
		vector3f delta;
		long sector_index;
		s_path_node_position location;

		actor_recovery_get_probe_point(&origin, direction, probe_distance, &ahead);
		actor_recovery_get_probe_point(&ahead, g_real_math_up3d, k_probe_end_height, &end);
		vector3d_from_points3d(&start, &end, &delta);
		if (collision_trace_line(k_collision_path_clearance_mask, &start, &delta, actor->unit_index, NONE, &collision.result))
		{
			break;
		}

		// The probe returns the sector index or NONE. It writes the ground point to location
		// on a hit and copies end there on a miss.
		sector_index = path_probe_ground_along_axis(g_real_math_up3d, &end, &location, &collision.result);
		// The collision point stays in world coordinates even when location is relative to an object.
		// Measure rise from the actor's height or the last probe, and drop from the fixed origin.
		if (!(height + k_maximum_probe_rise > collision.result.point.z) ||
			!(k_maximum_probe_drop > origin.z - collision.result.point.z))
		{
			break;
		}

		// Allow half a unit of travel past the first usable probe point.
		if (sector_index != NONE && (!path || path_find_search_node(path, sector_index) == NONE))
		{
			s_pathfinding_sector *sector = &pathfinding->sectors[sector_index];

			if ((sector->flags & k_pathfinding_sector_walkable_flag) &&
				(!(sector->flags & k_pathfinding_sector_breakable_flag) ||
				!pathfinding_sector_has_broken_surface(pathfinding, sector)))
			{
				// Allow one second per unit of the sector trace plus a fixed allowance for the probes.
				long ticks_per_unit = real_to_long(g_game_time_globals->ticks_per_second);
				long extra_ticks = real_to_long(g_game_time_globals->ticks_per_second * k_recovery_extra_seconds);

				result = actor_start_directional_move(actor_index, &actor->position, direction,
					(i + 1) * k_probe_spacing + trace_distance + k_recovery_extra_distance,
					(short)((real)ticks_per_unit * trace_distance + (real)extra_ticks));
				break;
			}
		}
		height = collision.result.point.z;
	}
	return result;
}

// Tries to move toward the nearest clearly visible prop that the actor tracks. Returns true if there is one, even if
// the move fails.
// @retail 0x1c1d50
bool __stdcall actor_recovery_try_nearest_prop(long actor_index, s_path_search_state *path)
{
	bool result = false;
	long closest_prop_ref_index = NONE;
	s_actor_view *actor = actor_get(actor_index);
	real closest_distance = k_initial_prop_distance;
	s_iterator iterator;
	s_prop_ref *prop_ref;

	actor_prop_iterator_begin(actor_index, &iterator);
	while ((prop_ref = actor_prop_iterator_step(&iterator)) != NULL)
	{
		if (prop_ref->tracking_index != NONE && prop_ref->visual_detection_level >= _detection_clear && closest_distance > prop_ref->distance)
		{
			closest_distance = prop_ref->distance;
			closest_prop_ref_index = iterator.index;
		}
	}
	if (closest_prop_ref_index != NONE)
	{
		s_prop_observation_view *observation = prop_node_observation(prop_node_get(closest_prop_ref_index));
		vector3f direction;

		// Aim horizontally toward the prop or fall back to the actor's full forward vector.
		// The first two coordinates of each 3D point form its horizontal position.
		vector2d_from_points2d((point2f const *)&actor->position, (point2f const *)&observation->position, &direction.xy);
		direction.k = 0.0f;
		if (vector3f_normalize_get_length(&direction) == 0.0f)
		{
			direction = actor->forward;
		}
		actor_recovery_try_direction(actor_index, &direction, path);
		result = true;
	}
	return result;
}

// Tries up to eight headings from front to back and always returns true, even if no move starts.
// The scan stops at the first heading that starts a move.
// @retail 0x1c1e70
bool actor_recovery_scan_headings(long actor_index, s_path_search_state *path)
{
	s_actor_view *actor = actor_get(actor_index);
	vector3f facing = actor->forward;
	vector3f perpendicular;
	vector3f directions[k_recovery_heading_count];
	short i;

	// Keep the escape directions level even on a slope.
	if (facing.k != 0.0f)
	{
		facing.k = 0.0f;
		if (vector3f_normalize_get_length(&facing) == 0.0f)
		{
			facing = *g_real_math_forward3d;
		}
	}
	perpendicular.i = -facing.j;
	perpendicular.j = facing.i;
	perpendicular.k = facing.k;

	// Equal forward and sideways components put the diagonals halfway between the axes.
	directions[_heading_forward] = facing;
	scripted_vector_scale(&facing, k_diagonal_component, &directions[_heading_forward_left]);
	vector3f_add_scaled(&directions[_heading_forward_left], &perpendicular, k_diagonal_component,
		&directions[_heading_forward_left]);
	scripted_vector_scale(&facing, k_diagonal_component, &directions[_heading_forward_right]);
	directions[_heading_forward_right].i = directions[_heading_forward_right].i - perpendicular.i * k_diagonal_component;
	directions[_heading_forward_right].j = directions[_heading_forward_right].j - perpendicular.j * k_diagonal_component;
	directions[_heading_forward_right].k = directions[_heading_forward_right].k - perpendicular.k * k_diagonal_component;

	directions[_heading_left] = perpendicular;
	directions[_heading_right].i = perpendicular.i * -1.0f;
	directions[_heading_right].j = perpendicular.j * -1.0f;
	directions[_heading_right].k = perpendicular.k * -1.0f;

	scripted_vector_scale(&facing, -k_diagonal_component, &directions[_heading_back_left]);
	vector3f_add_scaled(&directions[_heading_back_left], &perpendicular, k_diagonal_component, &directions[_heading_back_left]);
	scripted_vector_scale(&facing, -k_diagonal_component, &directions[_heading_back_right]);
	directions[_heading_back_right].i = directions[_heading_back_right].i - perpendicular.i * k_diagonal_component;
	directions[_heading_back_right].j = directions[_heading_back_right].j - perpendicular.j * k_diagonal_component;
	directions[_heading_back_right].k = directions[_heading_back_right].k - perpendicular.k * k_diagonal_component;
	directions[_heading_back].i = facing.i * -1.0f;
	directions[_heading_back].j = facing.j * -1.0f;
	directions[_heading_back].k = facing.k * -1.0f;

	// Try both sides before turning farther from the original heading.
	for (i = 0; i < k_recovery_heading_count; i++)
	{
		if (actor_recovery_try_direction(actor_index, &directions[i], path))
		{
			break;
		}
	}
	return true;
}

// Gives path recovery high priority on every check.
// @retail 0x1c20f0
short __stdcall actor_behavior_path_recovery_priority(long actor_index)
{
	return g_actor_path_recovery_priority;
}

// Decides whether recovery goes on. Returns NONE once the actor is no longer isolated, else the continue result.
// A firing position search that clears the isolation count ends recovery even if it selects no position.
// @retail 0x1c2100
short __stdcall actor_behavior_path_recovery_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_recovery_slot *state = (s_recovery_slot *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->recovery.has_recovered)
	{
		result = g_actor_behavior_result_none;
	}
	return result;
}

// Starts recovery and always returns true. Clears the flags that track which escape moves the actor has tried.
// The chooser already zeroed has_recovered in the candidate slot.
// @retail 0x1c2120
bool __stdcall actor_behavior_path_recovery_start(long actor_index, s_slot *slot)
{
	s_recovery_slot *state = (s_recovery_slot *)slot;

	state->recovery.flags = 0;
	return true;
}

// Checks whether the actor is still isolated and, if so, tries to move it to walkable ground. It does so only when
// the actor is free to move. Always returns true.
// The nearest clearly visible tracked prop comes first, then up to eight headings.
// Finding a prop postpones the scan until the next check even if the move fails.
// @retail 0x1c2130
bool __stdcall actor_behavior_path_recovery_move(long actor_index, s_slot *slot)
{
	s_recovery_state *state = &((s_recovery_slot *)slot)->recovery;
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->has_movement_override && !actor->is_airborne && actor->can_update_path)
	{
		bool has_reusable_path_data;
		byte *buffer;
		long owner_index;
		s_firing_position_request request;

		// Start the count at one so a search with no candidates leaves the actor isolated.
		// A search that rules out isolation clears the count even if it picks no winner.
		actor->isolated_search_count = 1;
		buffer = ai_scratch_buffer_get();
		has_reusable_path_data = false;
		memset(&request, 0, sizeof(request));
		request.allows_random_fallback = true;
		request.type = _firing_position_search_squad_area;
		// Only the isolation count matters here. The actor discards the position and its route.
		actor_find_firing_position(actor_index, &request, 0, &owner_index, buffer, &has_reusable_path_data);
		if (actor->isolated_search_count == 0)
		{
			state->has_recovered = true;
		}
		ai_scratch_buffer_release(buffer);

		if (!state->has_recovered)
		{
			s_path_settings settings;
			s_path_source source;
			bool has_search;
			bool tried_direction = false;

			// Exclude sectors reached by this search. If it fails, skip that exclusion.
			// The probes still check for walkable ground and broken surfaces.
			actor_update_path_location(actor_index);
			actor_build_path_settings(actor_index, &settings);
			actor_initialize_path_source(actor_index, &source);
			source.distance_limit_valid = true;
			source.distance_limit = k_recovery_search_distance;
			// Both escape tests read the search state from this scratch buffer.
			buffer = ai_scratch_buffer_get();
			path_search_initialize((s_path_search_state *)buffer, NULL, &settings, &source, 0);
			has_search = path_search_run(buffer);

			// After both attempts, spend one isolation check resetting the flags.
			if (!(state->flags & k_tried_nearest_prop_flag))
			{
				tried_direction = actor_recovery_try_nearest_prop(actor_index, has_search ?
					(s_path_search_state *)buffer : NULL);
				state->flags |= (long)k_tried_nearest_prop_flag;
			}
			if (!tried_direction && !(state->flags & k_scanned_headings_flag))
			{
				tried_direction = actor_recovery_scan_headings(actor_index, has_search ? (s_path_search_state *)buffer : NULL);
				state->flags |= (long)k_scanned_headings_flag;
			}
			if (!tried_direction)
			{
				state->flags = 0;
			}
			ai_scratch_buffer_release(buffer);
		}
	}
	return true;
}

/* The behavior's entry in the table of handlers in actor_behavior.cpp. */
s_slot_action_handler g_actor_behavior_path_recovery =
{
	{
		_behavior_path_recovery, _slot_action, k_any_alert_on_foot_or_driver_mask, k_initial_decision_stamp, 0,
		actor_behavior_path_recovery_priority, actor_behavior_path_recovery_evaluate,
			actor_behavior_path_recovery_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_path_recovery_move, 0, actor_behavior_path_recovery_update_controls
};
