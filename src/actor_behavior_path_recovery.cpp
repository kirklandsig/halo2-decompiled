// @flags /O2 /arch:SSE /Gr
/* The path recovery behavior (type 0x81), requested for an actor whose searches for a position keep finding
   nothing within reach. It makes a short move over clear ground, toward the nearest prop the actor perceives
   or along one of eight headings around its facing. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_shared_records.h"
#include "actor_path_movement.h"
#include "ai_clumps.h"
#include "vector_products.h"
#include <string.h>

/* The behavior's state with its slot header. Bit 0 of flags says that the nearest prop was tried, bit 2 that
   the headings were. s_slot_81_data is the same state without the header. */
struct s_slot_81
{
	s_slot_header header;
	long flags;
	bool has_recovered;
	byte unknown11[0x40 - 0x11];
};

struct s_slot_81_data
{
	long flags;
	bool has_recovered;
	byte unknown05[0x34 - 5];
};

typedef char assert_slot_81_data_size[(sizeof(s_slot_81_data) == 0x34) ? 1 : -1];

/* The part of a prop's state read here. */
struct s_prop_state_point_81
{
	long unknown00;
	point3f position;
};

/* The part of g_loaded_level_section that holds its pathfinding data. */
struct s_structure_bsp_pathfinding_view
{
	byte unknown00[0xc4];
	long pathfinding_count;
	s_pathfinding_data *pathfinding;
};

/* The result of a collision trace, wrapped in a structure of its own. */
struct s_collision_trace_buffer
{
	s_collision_test_result result;
};

/* The priority that this behavior always reports. */
short g_actor_path_recovery_priority = 3;

real vector3f_normalize_get_length(vector3f *v);
extern vector3f *g_real_math_down3d;
void __stdcall actor_behavior_81_update48(long object_index, long unused);

static __forceinline long real_to_long(real value);

/* The point reached from point by going t times the vector. */
static inline void actor_recovery_get_probe_point(point3f const *point, vector3f const *vector, real t, point3f *result)
{
	result->x = vector->i * t + point->x;
	result->y = vector->j * t + point->y;
	result->z = vector->k * t + point->z;
}

// Follows the direction for up to 5 units, then probes one unit further in quarter steps for ground that
// rises less than 0.1 and drops less than 2 units. The first valid sector that the path search did not reach
// starts a move there, limited to one second per unit followed plus one and a half.
// @retail 0x1c19b0
bool __stdcall actor_recovery_try_direction(long actor_index, vector3f const *direction, s_path_search_state *path)
{
	s_actor_view *actor = actor_get(actor_index);
	s_structure_bsp_pathfinding_view *bsp = (s_structure_bsp_pathfinding_view *)g_loaded_level_section;
	s_pathfinding_data *pathfinding = NULL;
	point3f origin;
	real height;
	real distance;
	point3f start;
	short i;
	s_collision_trace_buffer collision;
	bool result = false;

	if (bsp->pathfinding_count > 0)
	{
		pathfinding = bsp->pathfinding;
	}
	height = actor->position.z;
	collision.result.surface_type_index = NONE;
	distance = 0.0f;
	origin = actor->position;
	if (actor->location.sector_index != NONE)
	{
		s_path_trace_result trace;

		path_trace_sectors(pathfinding, &actor->position, actor->location.sector_index, NONE, direction, 5.0f, NULL, &trace);
		origin = trace.point;
		distance = trace.distance;
		if (collision_trace_line(0x1808c2d, &origin, g_real_math_down3d, actor->unit_index, NONE, &collision.result))
		{
			origin = collision.result.point;
		}
	}
	actor_recovery_get_probe_point(&origin, g_real_math_up3d, 0.2f, &start);
	for (i = 0; i < 4; i++)
	{
		real scale = (i + 1) * 0.25f;
		point3f ahead;
		point3f end;
		vector3f delta;
		long node_index;
		s_path_node_position location;

		actor_recovery_get_probe_point(&origin, direction, scale, &ahead);
		actor_recovery_get_probe_point(&ahead, g_real_math_up3d, 0.4f, &end);
		vector3d_from_points3d(&start, &end, &delta);
		if (collision_trace_line(0x1808c2d, &start, &delta, actor->unit_index, NONE, &collision.result))
		{
			break;
		}
		node_index = path_probe_ground_along_axis(g_real_math_up3d, &end, (long *)&location, &collision.result);
		if (!(height + 0.1f > collision.result.point.z) || !(2.0f > origin.z - collision.result.point.z))
		{
			break;
		}
		if (node_index != NONE && (!path || path_find_search_node(path, node_index) == NONE))
		{
			s_pathfinding_node *node = &pathfinding->nodes[node_index];

			if ((node->flags & 1) && (!(node->flags & 2) || !pathfinding_sector_has_broken_surface(pathfinding, node)))
			{
				long ticks = real_to_long(g_game_time_globals->ticks_per_second);
				long ticks_extra = real_to_long(g_game_time_globals->ticks_per_second * 1.5f);

				result = actor_start_directional_move(actor_index, &actor->position, direction,
					(i + 1) * 0.25f + distance + 0.5f, (short)((real)ticks * distance + (real)ticks_extra));
				break;
			}
		}
		height = collision.result.point.z;
	}
	return result;
}

struct s_node_view;
void actor_prop_iterator_begin(long actor_index, s_iterator *iterator);
s_node_view *actor_advance_contact_walk(s_iterator *iterator);

// Tries a move toward the nearest prop with a visibility of at least 2. Returns whether there is such a prop,
// even if no move started.
// @retail 0x1c1d50
bool __stdcall actor_recovery_try_nearest_prop(long actor_index, s_path_search_state *path)
{
	bool result = false;
	long closest_index = NONE;
	s_actor_view *actor = actor_get(actor_index);
	real closest = 3.4028235e38f;
	s_iterator iterator;
	s_prop_node_view *node;

	actor_prop_iterator_begin(actor_index, &iterator);
	while ((node = (s_prop_node_view *)actor_advance_contact_walk(&iterator)) != NULL)
	{
		if (node->view_index != NONE && node->visibility >= 2 && closest > node->distance)
		{
			closest = node->distance;
			closest_index = iterator.index;
		}
	}
	if (closest_index != NONE)
	{
		s_prop_state_point_81 *prop = (s_prop_state_point_81 *)prop_node_state(prop_node_get(closest_index));
		vector3f direction;

		vector2d_from_points2d((point2f const *)&actor->position, (point2f const *)&prop->position, (point2f *)&direction);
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

void scripted_vector_scale(vector3f const *vector, real scale, vector3f *result);

// Tries up to eight headings from front to back until one starts a move. Always returns true.
// @retail 0x1c1e70
bool actor_recovery_scan_headings(long actor_index, s_path_search_state *path)
{
	s_actor_view *actor = actor_get(actor_index);
	vector3f facing = actor->forward;
	vector3f perpendicular;
	vector3f directions[8];
	short i;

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
	directions[0] = facing;
	scripted_vector_scale(&facing, 0.70710677f, &directions[1]);
	vector3f_add_scaled(&directions[1], &perpendicular, 0.70710677f, &directions[1]);
	scripted_vector_scale(&facing, 0.70710677f, &directions[2]);
	directions[2].i = directions[2].i - perpendicular.i * 0.70710677f;
	directions[2].j = directions[2].j - perpendicular.j * 0.70710677f;
	directions[2].k = directions[2].k - perpendicular.k * 0.70710677f;
	directions[3] = perpendicular;
	directions[4].i = perpendicular.i * -1.0f;
	directions[4].j = perpendicular.j * -1.0f;
	directions[4].k = perpendicular.k * -1.0f;
	scripted_vector_scale(&facing, -0.70710677f, &directions[5]);
	vector3f_add_scaled(&directions[5], &perpendicular, 0.70710677f, &directions[5]);
	scripted_vector_scale(&facing, -0.70710677f, &directions[6]);
	directions[6].i = directions[6].i - perpendicular.i * 0.70710677f;
	directions[6].j = directions[6].j - perpendicular.j * 0.70710677f;
	directions[6].k = directions[6].k - perpendicular.k * 0.70710677f;
	directions[7].i = facing.i * -1.0f;
	directions[7].j = facing.j * -1.0f;
	directions[7].k = facing.k * -1.0f;
	for (i = 0; i < 8; i++)
	{
		if (actor_recovery_try_direction(actor_index, &directions[i], path))
		{
			break;
		}
	}
	return true;
}

// Returns the fixed priority for path recovery.
// @retail 0x1c20f0
short __stdcall actor_behavior_path_recovery_priority(long actor_index)
{
	return g_actor_path_recovery_priority;
}

// Ends path recovery once a search for a position finds something within reach again.
// @retail 0x1c2100
short __stdcall actor_behavior_path_recovery_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_81 *state = (s_slot_81 *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->has_recovered)
	{
		result = g_actor_behavior_result_none;
	}
	return result;
}

// Clears the flags that track which escape moves the actor has tried.
// @retail 0x1c2120
bool __stdcall actor_behavior_path_recovery_start(long actor_index, s_slot *slot)
{
	s_slot_81 *state = (s_slot_81 *)slot;

	state->flags = 0;
	return true;
}

// Repeats the search for a position. If that still finds nothing within reach, it tries the nearest prop, and
// the headings if there is no such prop or it was tried already. After both, the next call starts over.
// @retail 0x1c2130
bool __stdcall actor_behavior_path_recovery_move(long actor_index, s_slot *slot)
{
	s_slot_81_data *state = (s_slot_81_data *)slot->local_variables;
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->has_movement_override && !actor->is_airborne && actor->can_update_path)
	{
		bool flag;
		byte *buffer;
		long unknown;
		s_firing_position_request request;

		actor->isolated_search_count = 1;
		buffer = ai_scratch_buffer_get();
		flag = false;
		memset(&request, 0, sizeof(request));
		request.allows_random_fallback = true;
		request.type = 4;
		actor_find_firing_position(actor_index, &request, 0, &unknown, buffer, &flag);
		if (actor->isolated_search_count == 0)
		{
			state->has_recovered = true;
		}
		ai_scratch_buffer_release(buffer);
		if (!state->has_recovered)
		{
			s_path_settings settings;
			s_path_source source;
			bool valid;
			bool found = false;

			actor_update_path_location(actor_index);
			actor_build_path_settings(actor_index, &settings);
			actor_initialize_path_source(actor_index, &source);
			source.distance_limit_valid = true;
			source.distance_limit = 20.0f;
			buffer = ai_scratch_buffer_get();
			path_search_initialize((s_path_search_state *)buffer, NULL, &settings, &source, 0);
			valid = path_search_run(buffer);
			if (!(state->flags & 1))
			{
				found = actor_recovery_try_nearest_prop(actor_index, valid ? (s_path_search_state *)buffer : NULL);
				state->flags |= 1;
			}
			if (!found && !(state->flags & 4))
			{
				found = actor_recovery_scan_headings(actor_index, valid ? (s_path_search_state *)buffer : NULL);
				state->flags |= 4;
			}
			if (!found)
			{
				state->flags = 0;
			}
			ai_scratch_buffer_release(buffer);
		}
	}
	return true;
}

s_slot_handler_2 g_actor_behavior_path_recovery =
{
	{
		0x81, 2, 0xfff, -2, 0,
		actor_behavior_path_recovery_priority, actor_behavior_path_recovery_evaluate, actor_behavior_path_recovery_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_path_recovery_move, 0, (t_slot_proc)actor_behavior_81_update48
};
