// @flags /O2 /arch:SSE /Gr
/* ACTOR_PATH_FOLLOWING.CPP: an actor following its path (the points at +0x548),
   and the plane and limits it keeps to while moving */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "normalize3d.h"
#include "path_point_positions.h"
#include "actor_path_movement.h"
#include "slot_handler.h"

void ai_object_get_position(long object_index, point3f *position);
/* retail inlines the object's forward lookup in actor_transform_movement_input */
__forceinline void object_get_forward(long object_index, vector3f *forward);
bool __stdcall actor_plan_path(long actor_index, long unknown);

/* aims the actor at its current path point */
// @retail 0x1f2fe0
void actor_path_update_direction(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	point3f position;
	s_actor_path_point *point;

	actor->has_reached_waypoint = false;
	actor->is_moving = true;
	if (actor->is_flying)
	{
		if (actor->vehicle_index != NONE)
			ai_object_get_position(actor->vehicle_index, &position);
		else
			ai_object_get_position(actor->unit_index, &position);
	}
	else
	{
		position = actor->position;
	}

	point = &actor->path[actor->path_index];
	if (point->node.output_index == NONE)
	{
		vector3d_from_points3d(&position, &point->node.point, &actor->steering_vector);
	}
	else
	{
		point3f world;

		path_point_get_world_position(&point->node, &world);
		vector3d_from_points3d(&position, &world, &actor->steering_vector);
	}
}

/* moves on to the next path point; false at the end of the path */
// @retail 0x1f3100
bool actor_path_advance(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	if (actor->route_status == 1 && actor->has_valid_path)
	{
		if (actor->path_index < actor->path_count - 1)
		{
			actor->path_index++;
			actor_path_update_direction(actor_index);
			result = true;
		}
		else if (actor->is_path_complete)
		{
			actor_on_path_arrival(actor_index, true);
			actor->is_moving = false;
		}
		else
		{
			actor->route_status = 4;
			actor->is_moving = false;
		}
	}

	return result;
}

// Updates path planning and arrival, then aims at the current point or clears the movement request.
// @retail 0x1f3190
void actor_update_path_following(long actor_index)
{
	bool active = actor_moving_get(actor_index)->can_update_path;
	s_actor_moving *actor = actor_moving_get(actor_index);

	if (active && !actor->has_attempted_path_search)
	{
		if (actor_is_following_path(actor_index) || actor->route_status == 3)
			actor_plan_path(actor_index, 0);
	}

	actor_path_finish_on_arrival(actor_index);
	if (actor_moving_get(actor_index)->has_valid_path && actor_moving_get(actor_index)->route_status == 1)
	{
		actor_path_update_direction(actor_index);
	}
	else
	{
		actor->is_moving = false;
		actor->has_reached_waypoint = false;
		actor->has_valid_path = false;
	}
}

/* whether the actor has reached its target point (+0x4ec) */
// @retail 0x1f3230
bool actor_has_reached_destination(long actor_index, real radius)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	s_path_node_position *target = &actor->destination;
	point3f *position = &actor->position;
	vector3f delta;
	real distance_squared;

	if (target->output_index == NONE)
	{
		vector3d_from_points3d(&target->point, position, &delta);
		distance_squared = length_sq3f(&delta);
	}
	else
	{
		point3f point;

		path_point_get_world_position(target, &point);
		vector3d_from_points3d(&point, position, &delta);
		distance_squared = length_sq3f(&delta);
	}
	bool result = false;

	if (actor->vehicle_index == NONE && actor->can_pass_through)
	{
		if (actor->path_index == actor->path_count - 1)
		{
			vector3f segment;
			vector3f offset;

			if (actor->path_index - 1 >= 0)
				path_point_vector_between(&actor->path[actor->path_index - 1].node, target, &segment);
			else
				path_point_vector_between(&actor->path_start, target, &segment);
			path_point_vector_from_world(position, target, &offset);
			result = offset.i * segment.i + segment.j * offset.j + segment.k * offset.k < 0.0f;
		}
	}
	else if (radius * radius > distance_squared)
	{
		result = true;
	}
	else if (actor->can_pass_through)
	{
		radius += 0.5f;
		if (radius * radius > distance_squared)
		{
			s_moving_object *unit = moving_object_get(actor->unit_index);
			vector3f offset;

			path_point_vector_from_world(position, target, &offset);
			if (dot3f(&unit->velocity, &offset) < 0.0f)
				result = true;
		}
	}

	return result;
}

// Reports arrival when the active path is exhausted or the actor has reached its destination.
// @retail 0x1f3430
bool actor_path_finish_on_arrival(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	if (actor->has_valid_path && actor_moving_get(actor_index)->route_status == 1)
	{
		if (actor->path_index >= actor->path_count)
		{
			result = true;
		}
		else
		{
			real local_0 = actor_get_arrival_radius(actor_index);
			result = actor_has_reached_destination(actor_index, local_0);
		}
		if (result)
			actor_on_path_arrival(actor_index, true);
	}

	return result;
}

/* keeps the actor on the near side of a plane for some ticks */
// The final product reads the point's x before multiplying by the plane's i,
// preserving retail's scalar SSE operand order.
// @retail 0x1f34b0
bool actor_start_directional_move(long actor_index, point3f const *point, vector3f const *normal, real distance, short ticks)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	plane3f *plane = &actor->movement_plane;

	plane->n = *normal;
	plane->d = plane->k * point->z + plane->j * point->y + *(real const volatile *)&point->x * plane->i;
	actor->movement_distance_limit = distance;
	actor->movement_override_ticks = ticks;
	actor->has_movement_override = true;
	actor->is_stuck = false;
	return true;
}

// Supplies the movement direction until the actor passes the distance limit, runs out of time or gets stuck.
// @retail 0x1f3540
bool actor_get_movement_override(long actor_index, vector3f *normal)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	if (actor->has_movement_override)
	{
		result = true;
		if (plane_distance_to_point(&actor->movement_plane, &actor->position) > actor->movement_distance_limit ||
			actor->movement_override_ticks == 0 || actor->is_stuck)
			result = false;
		if (result)
		{
			*normal = actor->movement_plane.n;
			if (actor->movement_override_ticks > 0)
				actor->movement_override_ticks--;
		}
		else
		{
			actor->has_movement_override = false;
			actor->movement_override_ticks = 0;
		}
	}

	return result;
}

// Keeps the actor from moving for at least the requested number of ticks.
// @retail 0x1f3610
bool actor_extend_movement_pause(long actor_index, short value)
{
	s_actor_moving *actor = actor_moving_get(actor_index);

	if (actor->movement_pause_ticks < value)
		actor->movement_pause_ticks = value;
	return true;
}

void axes_from_forward_and_up(vector3f const *in, vector3f const *up, vector3f *forward, vector3f *left, vector3f *out);

// Converts a movement vector from the axes of the controlled object into the requested facing frame.
// @retail 0x1f3e40
void __stdcall actor_transform_movement_input(long object_index, vector3f const *forward, vector3f *vector)
{
	vector3f unused0;
	vector3f left;
	vector3f up;
	axes_from_forward_and_up(forward, g_real_math_up3d, &unused0, &left, &up);
	vector3f object_forward;
	object_get_forward(object_index, &object_forward);
	vector3f unused1;
	vector3f object_left;
	vector3f object_up;
	axes_from_forward_and_up(&object_forward, g_real_math_up3d, &unused1, &object_left, &object_up);
	vector3f world;
	real input_i = vector->i;
	world.i = g_real_math_zero_vector3d->i + object_forward.i * input_i;
	world.j = g_real_math_zero_vector3d->j + object_forward.j * input_i;
	world.k = g_real_math_zero_vector3d->k + object_forward.k * input_i;
	real input_j = vector->j;
	world.i += object_left.i * input_j;
	world.j += object_left.j * input_j;
	world.k += object_left.k * input_j;
	real input_k = vector->k;
	world.i += object_up.i * input_k;
	world.j += object_up.j * input_k;
	world.k += object_up.k * input_k;
	vector3f result;
	result.i = dot3f(forward, &world);
	result.j = dot3f(&left, &world);
	result.k = dot3f(&up, &world);
	*vector = result;
}


#include "unit_requests.h"
#include <string.h>
void *actor_get_idle_animation_settings(long actor_index);
bool unit_animation_get_current_names(long object_index, long *first, long *second);
long unit_animation_is_weapon_raised(long unit_index);
bool __stdcall unit_animation_base_change(long unit_index, long mode, long weapon_class, long weapon_type, long set, real blend, bool unknown, long flags);
long game_time_seconds_to_ticks(real seconds);

static __forceinline long real_to_long(real value);

// Times random idle animation requests and stops the current idle animation when conditions change.
// @retail 0x1f3640
void actor_update_idle_animation(long actor_index)
{
    s_actor_view *actor = actor_get(actor_index);
    bool result = false;
    bool active = false;
    byte *entry = (byte *)actor_get_idle_animation_settings(actor_index);
    if (!actor->is_swarm && entry)
    {
        if (*((bool *)actor + 0x6c0))
        {
            long first, second;
            if (unit_animation_get_current_names(actor->unit_index, &first, &second))
                active = second == 0x600005f;
        }
        if (*(long *)((byte *)actor + 0x858) != NONE)
            result = false;
        else if ((*(long *)((byte *)actor + 0x7fc) == 0x6000086 && (byte)unit_animation_is_weapon_raised(actor->unit_index)) || actor->alert_state >= 6)
            result = false;
        else
        {
            bool blocked = false;
            if (!active)
            {
                long unit_index = actor->unit_index;
                blocked = unit_animation_blocks_new_action(unit_index);
            }
            if (blocked)
                result = false;
            else if (*(long *)((byte *)actor + 0x6c8))
                result = false;
            else if (!active && *(short *)((byte *)actor + 0x686) > 0)
                result = false;
            else
            {
                result = (actor->is_moving && *((bool *)actor + 0x485)) ||
                    ((!actor->is_moving || active) && *((bool *)actor + 0x484));
            }
        }
        if (active && !result)
        {
            unit_animation_base_change(actor->unit_index, 0x7000101, 0x7000101, 0x7000101, 0x400000c, 0.2f, false, 0);
        }
        else
        {
            if (!*((bool *)actor + 0x6c0) && result)
            {
                real seconds = random_real_between(&g_random_seeds->deterministic_seed, 0, 0, *(real *)(entry + 4), *(real *)(entry + 8));
                real time = (real)g_game_time_globals->ticks_per_second * seconds;
                long ticks;
                ticks = real_to_long(time);
                *(long *)((byte *)actor + 0x6c4) = ticks;
            }
            if (result && !active && --*(long *)((byte *)actor + 0x6c4) <= 0)
            {
                real delay = random_real_between(&g_random_seeds->deterministic_seed, 0, 0, *(real *)(entry + 4), *(real *)(entry + 8));
                s_actor_view *current = actor_get(actor_index);
                if (current->vehicle_index == NONE)
                {
                    s_unit_request request;
                    memset(&request, 0, sizeof(request));
                    request.type = 0x19;
                    request.animation_impulse.animation = 0x600005f;
                    request.animation_impulse.mode = 2;
                    unit_request_dispatch(current->unit_index, &request);
                }
                *(long *)((byte *)actor + 0x6c4) = game_time_seconds_to_ticks(delay);
            }
        }
    }
    *((bool *)actor + 0x6c0) = result;
}
