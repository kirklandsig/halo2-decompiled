// @flags /O2 /Ob1 /arch:SSE /Gr
#include "base_definitions.h"
#include "ai_clumps.h"
#include "globals.h"
#include "slot_handler.h"
#include "actor_path_movement.h"
#include "firing_position_ownership.h"
#include "actor_shared_records.h"
#include "actor_path_settings.h"
#include <math.h>
#include <string.h>

#define OWNER_STATE(index) ((s_slot_owner_entry *)(g_actors->data + ((index) & 0xffff) * sizeof(s_slot_owner_entry)))

// Checks whether the actor has a path, including one just completed.
// @retail 0x1f8640
byte actor_has_valid_route(long index)
{
	return OWNER_STATE(index)->has_valid_path;
}

// Checks whether the actor has a valid path and is still moving along it.
// @retail 0x1f8660
bool actor_is_following_path(long index)
{
	bool result = false;
	s_slot_owner_entry *s = OWNER_STATE(index);
	byte flag = s->has_valid_path;
	if (flag && s->path_status == 1)
		result = true;
	return result;
}

// Clears the movement goal, path state, obstacle target and retry counters.
// @retail 0x1f86a0
void actor_reset_movement_goal(long index)
{
	s_slot_owner_entry *s = OWNER_STATE(index);
	s->has_valid_path = 0;
	s->blocking_object_index = NONE;
	s->obstacle_action = NONE;
	s->path_exclusion_mask = 0;
	s->saved_link_count = 0;
	s->movement_goal_type = 0;
	s->path_status = 0;
}

/* inline: link-time code generation expands it at actor_behavior_cover_wait_evaluate's state test and keeps the
   out-of-line copy for the other callers */
// @retail 0x1f86f0
inline bool actor_has_arrived(long index)
{
	return OWNER_STATE(index)->path_status == 2;
}

// Checks whether the last attempt to reach the movement goal failed.
// @retail 0x1f8720
bool actor_has_failed_to_arrive(long index)
{
	return OWNER_STATE(index)->path_status == 3;
}

// Counts a failed route attempt, discards the path and marks the move as failed.
// @retail 0x1f8750
void actor_record_path_failure(long index)
{
	s_slot_owner_entry *s = OWNER_STATE(index);
	s->path_failure_count++;
	s->has_valid_path = 0;
	s->path_status = 3;
}

/* a request the movement code passes to the actor's unit (unit_request_dispatch) */
struct s_moving_unit_request
{
	long type;
	union
	{
		struct
		{
			point3f point;
			vector3f facing;
		} face;
		struct
		{
			short perch_pose;
			byte unknown6[2];
			point3f point;
			vector3f vector;
		} turn;
	};
};

bool squad_has_firing_position(long actor_index, s_reference reference, bool unknown);
long character_general_settings_get(long index);

/* the actor has arrived */
// @retail 0x1f8780
void actor_on_path_arrival(long actor_index, bool unknown)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	long type = 0;

	actor->has_valid_path = true;
	actor->route_status = 2;
	if (!actor->has_reached_firing_position)
	{
		short goal = actor->goal_type;

		if ((goal == 4 || goal == 6 || goal == 5) &&
			squad_has_firing_position(actor_index, actor->unknown4b8_reference, false))
		{
			real radius = actor_get_arrival_radius(actor_index);

			s_path_node_position *local_1 = (s_path_node_position *)firing_position_resolve_reference(actor->unknown4b8_reference);
			if (path_point_world_distance(local_1, &actor->position) <= radius + 0.2)
				actor->has_reached_firing_position = true;
		}
		else if (actor->is_cover_goal)
		{
			actor->has_reached_firing_position = true;
		}
	}

	if (unknown)
	{
		s_moving_object_header *header = &((s_moving_object_header *)g_object_headers->data)[actor->unit_index & 0xffff];

		if (header->type == 0)
			type = header->object[0x3dc];
		switch (type)
		{
		case 2:
		{
			s_moving_unit_request request;

			if (actor->goal_type == 6)
			{
				request.type = 0x2d;
				request.turn.perch_pose = 0;
				if (!firing_position_get_perch_target(actor->unknown4b8_reference, &request.turn.point, &request.turn.vector))
					goto local_0;
			}
			else if (actor->goal_type == 4)
			{
				long character = character_general_settings_get(actor->tag_index);

				if (!character || (*(byte *)character & 2) ||
					!(firing_position_resolve_reference(actor->unknown4b8_reference)->flags & 0x40))
				{
					break;
				}
				request.type = 0x2f;
				if (!firing_position_get_landing_target(actor->unknown4b8_reference, &request.face.point, &request.face.facing))
					goto local_0;
				request.face.facing = actor->forward;
			}
			else
			{
				break;
			}

			if (unit_request_dispatch(actor->unit_index, (s_unit_request *)&request))
			{
				actor->has_reached_firing_position = true;
				break;
			}
local_0:
			{
				actor->has_valid_path = false;
				actor->route_status = 3;
			}
			break;
		}
		}
	}
}
/* the length of the rest of the actor's path */
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Sums the distances from the actor through the remaining path points in world space.
// @retail 0x1f8940
real actor_get_remaining_path_length(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	real length = 0.0f;

	if (actor->has_valid_path && actor->route_status == 1)
	{
		real total = 0.0f;
		point3f previous = actor_moving_get(actor_index)->position;
		short i = actor->path_index;

		if (i < actor->path_count)
		{
			do
			{
				s_actor_path_point *point = &actor->path[i];
				point3f position;

				if (point->node.output_index == NONE ||
					!path_node_point_to_world(point->node.output_index, &point->node.point, &position))
				{
					position = point->node.point;
				}
				vector3f offset;
				offset.i = previous.x - position.x;
				offset.j = previous.y - position.y;
				offset.k = previous.z - position.z;
				real squared = offset.k * offset.k + offset.i * offset.i;
				squared += offset.j * offset.j;
				total += (real)sqrt(squared);
				previous = position;
				i++;
			}
			while (i < actor->path_count);
			length = total;
		}
	}

	return length;
}
#pragma function(_ReadWriteBarrier)
/* the part of the vehicle's entry that sets the radius of the actor's path source */
struct s_path_radius_element
{
	byte unknown00[0x14];
	real radius;
};

long character_movement_settings_get(long index);

static inline void path_source_set_point(s_path_source *source, s_path_point const *point, long unknown24)
{
	source->has_point = true;
	source->point = *point;
	source->start_node_index = unknown24;
}

/* where the actor's paths start: its position, or its vehicle's */
// @retail 0x1f90f0
void actor_initialize_path_source(long actor_index, s_path_source *source)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	real radius = ((s_path_radius_block *)character_movement_settings_get(actor->tag_index))->radius;
	long object_index = actor->unit_index;
	real unknown4c;

	if (actor->is_driver)
	{
		s_path_radius_element *element;

		element = (s_path_radius_element *)actor_get_character_vehicle_entry(actor_index, moving_object_get(actor->vehicle_index)->tag_index);
		object_index = actor->vehicle_index;
		if (element && element->radius > 0.0f)
			radius = element->radius;
	}

	if (actor->alert_state >= 3 && actor->threat_level >= 3)
		unknown4c = 1.0f;
	else
		unknown4c = 5.0f;

	path_source_initialize(source, radius, actor->can_cross_broken_surfaces, object_index, unknown4c);
	if (actor->is_flying)
	{
		s_path_point point;

		point.point = actor->position;
		point.cluster_index = NONE;
		path_source_set_point(source, &point, NONE);
	}
	else
	{
		actor_update_path_location(actor_index);
		path_source_set_point(source, &actor->location, actor->sector_index);
	}
}

real vector3f_normalize_get_length(vector3f *v);
void axes_from_forward_and_up(vector3f const *in, vector3f const *up, vector3f *forward, vector3f *left, vector3f *out);

/* the vector in the frame of the forward direction (forward, left, up), as
   a unit vector; flat frames ignore the vertical */
// @retail 0x1f8510
void __stdcall actor_get_local_movement_direction(bool full_frame, vector3f const *vector, vector3f const *forward, vector3f *out)
{
	if (full_frame)
	{
		vector3f left;
		vector3f up;
		vector3f normalized_forward;

		axes_from_forward_and_up(forward, g_real_math_up3d, &normalized_forward, &left, &up);
		out->i = dot3f(forward, vector);
		out->j = dot3f(vector, &left);
		out->k = dot3f(vector, &up);
		vector3f_normalize_get_length(out);
	}
	else
	{
		vector3f left;

		left.i = 0.0f - forward->j;
		left.j = forward->i;
		out->i = vector->i * forward->i + forward->j * vector->j;
		out->j = vector->i * left.i + left.j * vector->j;
		out->k = 0.0f;
		vector3f_normalize_get_length(out);
	}
}

struct s_actor_path_plan
{
	short mode;
	byte unknown02[2];
	real unknown04;
	real unknown08;
	union
	{
		s_path_node_position point;
		s_reference reference;
		long index;
	} target;
	long source_node;
	real unknown20;
	real radius;
	byte unknown28[0x38 - 0x28];
	long root_index;
	byte unknown3c[4];
	s_path_node_position destination;
	long destination_node;
	real destination_radius;
};

struct s_actor_move_request;
struct s_path_result_view;
struct s_actor_flight_request;
struct s_flight_reachability_cache;
struct s_flight_path_result;
/* a unit action state, returned by value through the caller's temporary */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};
s_unit_action_state unit_action_get_pose_mode(long unit_index);
long character_movement_settings_get(long character_index);
void __stdcall prop_update_path_location(long prop_index);
bool actor_build_direct_perch_path(long actor_index, s_reference reference, s_actor_move_request *request);
bool actor_can_approach_perch_directly(long actor_index, s_reference reference);
void ai_object_get_position(long object_index, point3f *position);
long object_get_root(long object_index);
bool __stdcall path_build_flight_route(s_actor_flight_request *request, long actor_index, point3f const *position,
    s_path_node_position const *target, s_reference reference, s_flight_reachability_cache *context,
    long root_index, s_flight_path_result *result);
void path_set_destination(s_path_search_state *state, s_path_node_position const *point, long node_index, real radius);
bool path_finalize_actor_route(long actor_index, s_path_search_state *state, s_path_result_view *result);
void path_source_configure_influence(s_path_source *source, point3f const *point, real radius,
    long object_index, real weight, bool unknown);

struct s_actor_path_plan_view
{
	byte unknown00[0x4ac];
	s_actor_path_plan frame;
};
/* sets the frame's destination from its target (modes 2 to 7): false when the target is gone or the mode is
   unknown; *direct is set when the mode asks for the direct route */
static __forceinline bool goal_from_target_kind(long actor_index, s_actor_view *actor, short *route_mode, bool *direct)
{
	switch (((s_actor_path_plan_view *)actor)->frame.mode)
	{
	case 2:
		((s_actor_path_plan_view *)actor)->frame.destination = ((s_actor_path_plan_view *)actor)->frame.target.point;
		((s_actor_path_plan_view *)actor)->frame.destination_node = ((s_actor_path_plan_view *)actor)->frame.source_node;
		((s_actor_path_plan_view *)actor)->frame.destination_radius = 0.0f;
		break;
	case 3:
		((s_actor_path_plan_view *)actor)->frame.destination = ((s_actor_path_plan_view *)actor)->frame.target.point;
		((s_actor_path_plan_view *)actor)->frame.destination_node = NONE;
		((s_actor_path_plan_view *)actor)->frame.destination_radius = 0.0f;
		*direct = true;
		break;
	case 4:
	{
		s_firing_position_definition_view *target = firing_position_resolve_reference(((s_actor_path_plan_view *)actor)->frame.target.reference);
		if (!target)
			return false;
		((s_actor_path_plan_view *)actor)->frame.destination = *(s_path_node_position *)target;
		((s_actor_path_plan_view *)actor)->frame.destination_node = *(long *)((byte *)target + 0x14);
		((s_actor_path_plan_view *)actor)->frame.destination_radius = 0.0f;
		break;
	}
	case 5:
	{
		s_firing_position_definition_view *target = firing_position_resolve_reference(((s_actor_path_plan_view *)actor)->frame.target.reference);
		if (!target)
			return false;
		((s_actor_path_plan_view *)actor)->frame.destination = *(s_path_node_position *)target;
		((s_actor_path_plan_view *)actor)->frame.destination_node = NONE;
		((s_actor_path_plan_view *)actor)->frame.destination_radius = 0.0f;
		*direct = true;
		break;
	}
	case 6:
	{
		s_firing_position_definition_view *target = firing_position_resolve_reference(((s_actor_path_plan_view *)actor)->frame.target.reference);
		if (!target)
			return false;
		byte *movement = (byte *)character_movement_settings_get(actor->character_index);
		if (!movement)
			return false;
		if (*movement & 0x10)
		{
			((s_actor_path_plan_view *)actor)->frame.destination = *(s_path_node_position *)target;
			((s_actor_path_plan_view *)actor)->frame.destination_node = *(long *)((byte *)target + 0x14);
			((s_actor_path_plan_view *)actor)->frame.destination_radius = 0.0f;
			if (*movement & 0x20)
				*direct = true;
			else if (*route_mode == 0 && actor_can_approach_perch_directly(actor_index, ((s_actor_path_plan_view *)actor)->frame.target.reference))
				*route_mode = 2;
		}
		break;
	}
	case 7:
	{
		long prop_index = ((s_actor_path_plan_view *)actor)->frame.target.index;
		s_prop_node_view *node = prop_node_get(prop_index);
		prop_update_path_location(prop_index);
		s_prop_state_view *state = prop_node_state(node);
		if (*route_mode == 1)
		{
			((s_actor_path_plan_view *)actor)->frame.destination.point = *(point3f *)((byte *)state + 0x10);
			((s_actor_path_plan_view *)actor)->frame.destination.output_index = NONE;
		}
		else
			((s_actor_path_plan_view *)actor)->frame.destination = state->location;
		((s_actor_path_plan_view *)actor)->frame.destination_node = *(long *)((byte *)state + 0x44);
		((s_actor_path_plan_view *)actor)->frame.destination_radius = ((s_actor_path_plan_view *)actor)->frame.radius;
		break;
	}
	default:
		return false;
	}
	return true;
}

/* plans an actor's movement: stops an actor that may not move, leaves a path it is already on, and otherwise
   sets the frame's destination, finds a route to it in the chosen mode and reports whether one was found */
// @retail 0x1f8a70
bool __stdcall actor_plan_path(long actor_index, long unknown)
{
	bool result;
	if (actor_get(actor_index)->is_passenger)
	{
		result = false;
		actor_reset_movement_goal(actor_index);
	}
	else
	{
		s_actor_view *actor = actor_get(actor_index);
		if (*((byte *)actor + 0x480))
			result = true;
		else if (actor->route_status == 2 && actor_has_reached_destination(actor_index, actor_get_arrival_radius(actor_index) * 3.0f))
		{
			actor_on_path_arrival(actor_index, false);
			result = true;
		}
		else if (actor->goal_type == 0 || actor->goal_type == 1)
		{
			actor_reset_movement_goal(actor_index);
			result = true;
		}
		else
		{
			bool route_found;
			short route_mode = actor->is_flying != 0;
			{
				if (unit_action_get_pose_mode(actor->unit_index).value == 5)
				{
					byte *properties = (byte *)character_general_settings_get(actor->character_index);
					byte *movement = (byte *)character_movement_settings_get(actor->character_index);
					if (properties && !(*properties & 2) && movement && (*movement & 0x20))
						route_mode = 1;
				}
			}
			{
				s_actor_view *reset = actor_get(actor_index);
				reset->has_valid_path = false;
				reset->blocking_object_index = NONE;
				reset->obstacle_action = NONE;
			}
			actor->route_status = 0;
			*((bool *)actor + 0x5d2) = false;
			s_path_search_state *path = (s_path_search_state *)unknown;
			bool direct = false;
			if (!goal_from_target_kind(actor_index, actor, &route_mode, &direct))
			{
				route_found = false;
			}
			else
			{
				if (direct)
					route_mode = 1;
				long route = route_mode;
				bool valid;
				if (route != 0)
					valid = route > 0 && route <= 2;
				else if (((s_actor_path_plan_view *)actor)->frame.destination_radius != 0.0f)
					valid = true;
				else
					valid = ((s_actor_path_plan_view *)actor)->frame.destination_node != NONE;
				if (!valid)
				{
					route_found = false;
				}
				else
				{
					switch (route)
					{
					case 2:
						route_found = actor_build_direct_perch_path(actor_index, ((s_actor_path_plan_view *)actor)->frame.target.reference, (s_actor_move_request *)((byte *)actor + 0x50c));
						break;
					case 1:
					{
						s_reference reference = g_firing_position_none;
						long root_index = NONE;
						if (((s_actor_path_plan_view *)actor)->frame.mode == 4 || ((s_actor_path_plan_view *)actor)->frame.mode == 5 || ((s_actor_path_plan_view *)actor)->frame.mode == 6)
							reference = ((s_actor_path_plan_view *)actor)->frame.target.reference;
						else if (((s_actor_path_plan_view *)actor)->frame.mode == 7)
							root_index = object_get_root(prop_node_get(((s_actor_path_plan_view *)actor)->frame.target.index)->object_index);
						if (((s_actor_path_plan_view *)actor)->frame.root_index != NONE)
							root_index = ((s_actor_path_plan_view *)actor)->frame.root_index;
						point3f position;
						if (actor->vehicle_index != NONE)
						ai_object_get_position(actor->vehicle_index, &position);
					else
						ai_object_get_position(actor->unit_index, &position);
						s_flight_reachability_cache *context = path ? (s_flight_reachability_cache *)((byte *)path + 0x140d4) : NULL;
						route_found = path_build_flight_route((s_actor_flight_request *)&((s_actor_path_plan_view *)actor)->frame, actor_index, &position, &((s_actor_path_plan_view *)actor)->frame.destination,
							reference, context, root_index, (s_flight_path_result *)((byte *)actor + 0x50c));
						break;
					}
					case 0:
						if (path)
						{
							path_set_destination(path, &((s_actor_path_plan_view *)actor)->frame.destination, ((s_actor_path_plan_view *)actor)->frame.destination_node, ((s_actor_path_plan_view *)actor)->frame.destination_radius);
							route_found = path_finalize_actor_route(actor_index, path, (s_path_result_view *)((byte *)actor + 0x50c));
						}
						else
						{
							s_path_source source;
							s_path_settings settings;
							route_found = false;
							actor_initialize_path_source(actor_index, &source);
							if (((s_actor_path_plan_view *)actor)->frame.root_index != NONE)
								source.ignored_object_index = ((s_actor_path_plan_view *)actor)->frame.root_index;
							if (actor->hazard_type > 0 && !actor->is_hazard_attached)
								path_source_configure_influence(&source, &actor->hazard_position, actor->hazard_radius, actor->hazard_object_index, 10.0f, true);
							actor_build_path_settings(actor_index, &settings);
							byte *buffer = ai_scratch_buffer_get();
							s_path_search_state *state = (s_path_search_state *)buffer;
							path_search_initialize(state, (s_path_location *)((byte *)actor + 0x5b4), &settings, &source, 0);
							path_set_destination(state, &((s_actor_path_plan_view *)actor)->frame.destination, ((s_actor_path_plan_view *)actor)->frame.destination_node, ((s_actor_path_plan_view *)actor)->frame.destination_radius);
							if (path_search_run(buffer))
							{
								route_found = path_finalize_actor_route(actor_index, state, (s_path_result_view *)((byte *)actor + 0x50c));
								if (!route_found && actor->is_goal_obstructed[0] && ((s_actor_path_plan_view *)actor)->frame.mode == 4)
									actor_remember_firing_position(actor_index, ((s_actor_path_plan_view *)actor)->frame.target.reference, false);
							}
							else
								*(s_path_location *)((byte *)actor + 0x5b4) = *(s_path_location *)(buffer + 0x70);
							ai_scratch_buffer_release(buffer);
						}
						break;
					default:
						route_found = false;
						break;
					}
					actor->has_attempted_path_search = true;
				}
			}
			if (route_found)
			{
				actor->route_status = 1;
				actor->isolated_search_count = 0;
			}
			else
				actor_record_path_failure(actor_index);
			result = route_found;
		}
	}
	return result;
}

