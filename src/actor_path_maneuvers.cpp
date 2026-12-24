// @flags /O2 /arch:SSE /Gr
/* The special moves of an actor on and beside its path: picking a direction to evade, jumps, perches,
   cover poses, climbing and vaulting over obstacles, vertical movement and single animations. Also the
   test for a reached path point, the speed and the turns of a vehicle along its path, and the animation
   mode of the unit. */

#include "base_definitions.h"
#include "globals.h"
#include "actor_path_movement.h"
#include "object_tag_definitions.h"
#include "slot_handler.h"
#include "firing_position_ownership.h"
#include "unit_requests.h"
#include "props.h"
#include "real_math_types.h"
#include "vector_magnitudes.h"
#include "sound_playback.h"
#include <string.h>
#include <math.h>
#include <float.h>
#include "path_sector_traces.h"
#include "vector2f_products.h"
#include "vector_products.h"
#include "vector2f_normalize.h"

struct s_slot_entry_list;
struct s_collision_bsp_test_vector_result
{
    real t;
    plane3f const *plane;
    long surface_reference[3];
    byte surface_flags[2];
    short surface_index;
    long leaf_count;
    long leaves[0x100];
};
extern s_slot_entry_list *g_structure_collision_bsp;
extern vector3f *g_real_math_down3d;
bool collision_bsp_trace_segment(dword flags, s_slot_entry_list *bsp, s_collision_bsp_test_vector_result *result,
    real fraction, long count, byte const *mask, point3f const *origin, vector3f const *direction);

// Checks that an actor on the ground can move the distance in a direction, either across the path sectors
// or, if vertical_distance is positive, through open space with ground at most that far below the end
// (FLT_MAX asks for no ground). vertical_out tells that it is the second way. A flying actor gets false.
// @retail 0x1f5110
bool actor_can_evade_along_direction(long actor_index, point2f const *direction, real distance,
    real vertical_distance, bool *vertical_out, s_path_trace_result *trace)
{
    bool result = false;
    bool vertical = false;
    s_actor_moving *actor = actor_moving_get(actor_index);
    if (!actor->is_flying)
    {
        byte *structure = (byte *)g_loaded_level_section;
        s_pathfinding_data *pathfinding = NULL;
        if (*(long *)(structure + 0xc4) > 0)
            pathfinding = *(s_pathfinding_data **)(structure + 0xc8);
        actor_update_path_location(actor_index);
        vector3f horizontal = { direction->x, direction->y, 0.0f };
        if (pathfinding)
        {
            vector3f local;
            path_node_vector_from_world(actor->location.cluster_index, &horizontal, &local);
            long sector = actor->sector_index;
            if (!path_trace_sectors(pathfinding, (point3f *)&actor->location, sector,
                NONE, &local, distance, NULL, trace) && ((s_sector_trace_result *)trace)->sector_index != NONE)
            {
                result = true;
                goto done;
            }
        }
        if (vertical_distance > 0.0f)
        {
            point3f origin;
            point3f_midpoint((point3f const *)((byte *)actor + 0x22c), &actor->position, &origin);
            horizontal.i = direction->x * distance;
            horizontal.j = direction->y * distance;
            horizontal.k = 0.0f;
            s_collision_bsp_test_vector_result hit;
            s_slot_entry_list *bsp = g_structure_collision_bsp;
            if (!collision_bsp_trace_segment(0x1808c2d, bsp, &hit, FLT_MAX, 0, NULL, &origin, &horizontal))
            {
                result = true;
                vertical = true;
                if (vertical_distance < FLT_MAX)
                {
                    point3f end = { *(real volatile *)&horizontal.i + origin.x, *(real volatile *)&horizontal.j + origin.y, horizontal.k + origin.z };
                    vector3f down = { g_real_math_down3d->i * vertical_distance, g_real_math_down3d->j * vertical_distance, g_real_math_down3d->k * vertical_distance };
                    if (!collision_bsp_trace_segment(0x1808c2d, bsp, &hit, FLT_MAX, 0, NULL, &end, &down))
                        result = false;
                }
            }
        }
    }
done:
    if (vertical_out)
        *vertical_out = vertical;
    return result;
}

// Chooses the direction in which to evade. mode is 0 for left of the heading, 1 right, 2 along it, 3
// against it, or 4 for either side: the side to which the actor moves already, or a random one if it stands
// still, and the other side if that one is blocked. An actor that moves mostly along the heading gets no
// side. mode returns the direction chosen, or NONE.
// @retail 0x1f5390
bool actor_choose_evasion_direction(point2f const *heading, long actor_index, real distance,
    short *mode, real vertical_distance, bool *vertical_out, s_path_trace_result *trace)
{
    bool is_found = false;
    short attempts = 1;
    short selected = *mode;
    point2f direction;
    switch (selected)
    {
    case 0:
        direction.x = 0.0f - heading->y;
        direction.y = heading->x;
        break;
    case 1:
        direction.x = heading->y;
        direction.y = 0.0f - heading->x;
        break;
    case 2:
        direction.x = heading->x;
        direction.y = heading->y;
        break;
    case 3:
        direction.x = 0.0f - heading->x;
        direction.y = 0.0f - heading->y;
        break;
    case 4:
        {
            s_actor_moving *actor = actor_moving_get(actor_index);
            attempts = 2;
            if (*(byte *)((byte *)actor + 0x5d0))
            {
                vector2f perp = { 0.0f - heading->y, heading->x };
                real side = dot_product2d((vector2f const *)((byte *)actor + 0x5ec), &perp);
                if (side > 0.5f)
                {
                    selected = 0;
                    direction.x = 0.0f - heading->y;
                    direction.y = heading->x;
                }
                else if (side < -0.5f)
                {
                    selected = 1;
                    direction.x = heading->y;
                    direction.y = 0.0f - heading->x;
                }
                else
                    attempts = 0;
            }
            else
            {
                dword value;
                dword *seed = &g_random_seeds->deterministic_seed;
                value = *seed * 0x19660d + 0x3c6ef35f;
                *seed = value;
                if ((value & 0x80000000) > 0)
                {
                    selected = 0;
                    direction.x = 0.0f - heading->y;
                    direction.y = heading->x;
                }
                else
                {
                    selected = 1;
                    direction.x = heading->y;
                    direction.y = 0.0f - heading->x;
                }
            }
        }
        break;
    }
    for (short attempt = 0; attempt < attempts; attempt++, selected ^= 1)
    {
        if (actor_can_evade_along_direction(actor_index, &direction, distance, vertical_distance, vertical_out, trace))
        {
            is_found = true;
            goto done;
        }
        direction.x = 0.0f - direction.x;
        direction.y = 0.0f - direction.y;
    }
done:
    *mode = is_found ? selected : NONE;
    return is_found;
}

long character_movement_settings_get(long index);
real path_get_jump_speed(short type);

struct s_movement_speed_definition
{
	byte unknown00[0x1a];
	short type;
};

// Returns the launch speed for the jump height class of the character. A biped without a class uses the
// speed in its definition, anything else 1.5. fast tells that the class is 7 or more, which has no limit.
// @retail 0x1f8050
real actor_get_jump_launch_speed(long actor_index, bool *fast)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	s_moving_object *object = moving_object_get(actor->unit_index);
	s_movement_speed_definition *definition = (s_movement_speed_definition *)character_movement_settings_get(actor->tag_index);
	real result = 1.5f;
	if (fast)
		*fast = false;
	if (definition && definition->type > 0)
	{
		short type = definition->type;
		result = path_get_jump_speed((type < 6 ? type : 6) - 1);
		if (fast)
			*fast = type >= 7;
	}
	else if (*(byte *)((byte *)object + 0xaa) == 0)
	{
		result = *(real *)(g_tag_instances[object->tag_index & 0xffff].bytes + 0x1f8);
	}
	return result;
}

/* Writes the velocity of the jump the actor has pending to facing, unless the actor is in a vehicle, and
   clears the jump. The last argument is not used. */
// @retail 0x1f5560
bool actor_apply_jump_velocity(long actor_index, vector3f *facing, bool unused)
{
	s_actor_moving *actor = actor_moving_get(actor_index);

	if (actor->vehicle_index == NONE && actor->has_jump_velocity)
		vector3f_assign(facing, actor->jump_direction_x * actor->horizontal_jump_speed, actor->jump_direction_y * actor->horizontal_jump_speed, actor->vertical_jump_speed);
	actor->has_jump_velocity = false;
	return true;
}

// Remembers for five seconds the object at which the actor made or tried a special move; the path settings
// pass it on to the path searches.
// @retail 0x1f9450
void actor_remember_transition_object(long actor_index, long value)
{
	s_actor_moving *actor = actor_moving_get(actor_index);

	actor->transition_object_index = value;
	actor->transition_memory_ticks = g_game_time_globals->ticks_per_second * 5;
}

/* Asks the actor's unit, unless it is in a vehicle, to play an animation impulse (request 0x19), facing
   along the planar direction target if there is one. The animations listed below play in mode 1, all
   others in mode 2. */
// @retail 0x1f57f0
bool actor_request_animation(long actor_index, long animation, long const *target)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	if (actor->vehicle_index == NONE)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 0x19;
		request.animation_impulse.animation = animation;
		if (target)
		{
			request.animation_impulse.target[0] = target[0];
			request.animation_impulse.target[1] = target[1];
			request.animation_impulse.has_impulse_facing = true;
		}

		switch (animation)
		{
		case 0x9000011:
		case 0x9000012:
		case 0xa000010:
		case 0xa000013:
		case 0xd00002b:
		case 0xe00002a:
			request.animation_impulse.mode = 1;
			break;
		default:
			request.animation_impulse.mode = 2;
			break;
		}

		result = unit_request_dispatch(actor->unit_index, &request);
	}

	return result;
}

/* the parts of the actor's unit that say what supports it */
struct s_heading_unit
{
	byte unknown000[0x70];
	vector3f forward;
	byte unknown07c[0xaa - 0x7c];
	byte type;
	byte unknown0ab[0x344 - 0xab];
	short unknown344;
	short state_offset;
	byte unknown348[0x3dc - 0x348];
	byte movement_type;
	byte unknown3dd[0x3ec - 0x3dd];
	point3f tracked_position;
};

struct s_heading_unit_header
{
	byte unknown00[8];
	s_heading_unit *object;
};

/* the pose mode of the unit, the mode and the action of its base animation, and the point it is to perch
   on */
struct heading_motion
{
	short animation_state;
	long first;
	long second;
	point3f target;
};

extern vector3f *g_real_math_down3d;
real vector3f_normalize_get_length(vector3f *v);
bool unit_animation_get_current_names(long object_index, long *first, long *second);
point3f *path_point_get_world_position(s_path_node_position const *point, point3f *out);

static inline short heading_unit_get_state(s_heading_unit *unit)
{
	return *(short *)((byte *)unit + unit->state_offset + 0x36);
}

/* Gives the direction in which to look for the surface that supports the actor's biped: backward while
   it moves vertically or perches, or toward the perch it jumps to while that is fresh. For a biped that
   covers or peeks under animation control it writes its tracked position and down, but still returns
   false, as the original does. */
// @retail 0x1f55e0
bool actor_get_support_probe_direction(long actor_index, point3f *point, vector3f *direction)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	s_heading_unit *unit = ((s_heading_unit_header *)g_object_headers->data)[actor->unit_index & 0xffff].object;
	bool result = false;

	if (unit->type == 0)
	{
		heading_motion motion;

		motion.animation_state = heading_unit_get_state(unit);

		if (motion.animation_state == 6 || motion.animation_state == 7)
		{
			if (unit->movement_type == 4)
			{
				point3f *position = &unit->tracked_position;

				if (position)
				{
					*point = *position;
					*direction = *g_real_math_down3d;
				}
			}
		}
		else
		{
			unit_animation_get_current_names(actor->unit_index, &motion.first, &motion.second);
			if (unit->movement_type == 5 || motion.animation_state == 5 || motion.first == 0x50000cb)
			{
				direction->i = unit->forward.i * -1.0f;
				direction->j = unit->forward.j * -1.0f;
				direction->k = unit->forward.k * -1.0f;
				result = true;
			}
			else if (actor->is_airborne && g_game_time_globals->game_time < actor->perch_expiration_time)
			{
				path_point_get_world_position(&actor->perch_target, &motion.target);
				direction->i = motion.target.x - actor->position.x;
				direction->j = motion.target.y - actor->position.y;
				direction->k = motion.target.z - actor->position.z;
				if (vector3f_normalize_get_length(direction) > 0.0f)
				{
					result = true;
				}
			}
		}
	}

	return result;
}

bool __stdcall unit_animation_blocks_new_action(long unit_index);

/* Asks the actor's unit to peek from cover at a point (request 0x25) once the squared distance to it is
   at most 0.5. With face_prop set it only does so if the actor's target lies within 45 degrees of the
   facing. unknown is the type of the cover pose. The facing comes last to match the original's code. */
// @retail 0x1f4f40
bool actor_request_cover_pose(long actor_index, short unknown, s_path_node_position const *point, bool face_prop, vector3f const *facing)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	long unit_index = actor->unit_index;
	if (!unit_animation_blocks_new_action(unit_index))
	{
		point3f target;
		vector3f offset;

		path_point_get_world_position(point, &target);
		vector3d_from_points3d(&target, &actor->position, &offset);
		if (!(length_sq3f(&offset) > 0.5f))
		{
			if (face_prop)
			{
				point3f const *prop_position = &prop_state_get_from_ref(prop_ref_get(actor->prop_index))->position;
				vector3f direction;

				vector3d_from_points3d(&actor->position, prop_position, &direction);
				direction.k = 0.0f;
				if (!(vector3f_normalize_get_length(&direction) > 0.0f) || dot3f(facing, &direction) < 0.70710677f)
					goto done;
			}

			{
				s_unit_request request;

				request.type = 0x25;
				request.cover_pose.point = target;
				request.cover_pose.facing = *facing;
				request.cover_pose.cover_mode = unknown;
				result = unit_request_dispatch(actor->unit_index, &request);
			}
		}
	}

done:
	return result;
}

bool path_node_vector_to_world(short output_index, vector3f const *vector, vector3f *out);

static inline real heading_distance3d(point3f const *a, point3f const *b)
{
	vector3f v;

	v.i = b->x - a->x;
	v.j = b->y - a->y;
	v.k = b->z - a->z;
	return (real)sqrt(v.k * v.k + v.j * v.j + v.i * v.i);
}

/* Turns the actor to the perch it jumps to, as long as that is fresh, and asks the unit to take the perch
   (request 0x2d) once it is within 0.5 of it. Returns whether there is such a perch; unknown is the movement
   axis, which is set to 0. */
// @retail 0x1f58c0
bool actor_approach_perch(long actor_index, vector3f *facing, short *unknown)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	long unit_index = actor->unit_index;
	if (!unit_animation_blocks_new_action(unit_index) && g_game_time_globals->game_time < actor->perch_expiration_time)
	{
		point3f target;
		vector3f direction;

		result = true;
		path_point_get_world_position(&actor->perch_target, &target);
		vector3d_from_points3d(&actor->position, &target, &direction);
		if (vector3f_normalize_get_length(&direction) > 0.0f)
		{
			*facing = direction;
			*unknown = 0;
			actor->can_look_freely = false;
		}

		if (heading_distance3d(&actor->position, &target) < 0.5f)
		{
			s_unit_request request;

			request.type = 0x2d;
			request.perch_pose.animation_variant = 2;
			request.perch_pose.point = target;
			if (!path_node_vector_to_world(actor->perch_target.output_index, &actor->perch_normal, &request.perch_pose.vector))
				request.perch_pose.vector = actor->perch_normal;
			if (unit_request_dispatch(actor->unit_index, &request))
				actor->perch_expiration_time = NONE;
		}
	}

	return result;
}

bool unit_action_animation_has_requested(long unit_index, bool *alternate, long name);
bool unit_animation_has_action(long unit_index, long mode, long set);
bool unit_animation_get_start_matrix(long unit_index, long mode, long set, long lookup_flags, transform4x3f *matrix, bool any_weapon);

// Checks whether an actor outside a vehicle can play the named animation.
// @retail 0x1f57a0
bool actor_can_play_animation(long actor_index, long name)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;
	/* written this way to match the original's code */
	long const *name_reference = &name;

	if (actor->vehicle_index == NONE)
	{
		bool alternate;
		result = unit_action_animation_has_requested(actor->unit_index, &alternate, *name_reference);
	}
	return result;
}

// Returns how far below the top the animation that ends a vertical movement starts, or 0.92 without one.
// @retail 0x1f5a60
real actor_get_vertical_exit_height(long unit_index)
{
	real result = 0.92f;
	transform4x3f matrix;

	if (unit_animation_get_start_matrix(unit_index, 0x50000cb, 0x60000cd, 3, &matrix, false))
		result = 0.0f - matrix.position.z;
	return result;
}

// Checks whether the unit supports the default action in a given animation mode.
// @retail 0x1f5ef0
bool actor_has_animation_mode(long actor_index, long mode)
{
	bool result = false;
	s_actor_moving *actor = actor_moving_get(actor_index);

	if (actor->unit_index != NONE)
		result = unit_animation_has_action(actor->unit_index, mode, 0x400000c);
	return result;
}

/* Chooses the animation mode of the unit: the one the behavior asks for, else one that follows from its
   flags, an aggressive pursuit or the activity mode of the actor. An actor at rest that is an enemy of
   team 1 takes the default mode 0x6000086 instead of 0x4000089. */
// @retail 0x1f5f30
long actor_choose_animation_mode(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long result;

	if (actor->requested_animation_mode != NONE)
		result = actor->requested_animation_mode;
	else
	{
		result = 0x6000086;
		if (actor->animation_mode_flags[1])
			result = 0x7000039;
		else if (actor->animation_mode_flags[0])
			result = 0x4000089;
		else if (actor->is_pursuing_aggressively &&
			(*(long *)((byte *)actor + 0x7fc) == 0x700002c || actor_has_animation_mode(actor_index, 0x700002c)))
			result = 0x700002c;
		else
		{
			switch (actor->activity_mode)
			{
			case 1: result = 0x6000084; break;
			case 2: break;
			case 3: result = 0x6000085; break;
			case 4: result = 0x6000086; break;
			case 5: result = 0x4000089; break;
			}
		}
	}
	if (result == 0x4000089 && !actor->is_moving && actor->team != 1 && team_is_enemy(actor->team, 1))
		result = 0x6000086;
	return result;
}

/* the actor's path (+0x50c) as a direct step to a perch fills it in; mode is the type of the step */
struct s_actor_move_request
{
	bool active;
	byte unknown01[3];
	s_path_point target;
	long target_index;
	real distance;
	s_path_point start;
	bool is_path_complete;
	bool path_count;
	bool path_index;
	byte unknown2f;
	short mode;
	short value32;
	long next_index;
	short surface_index;
	byte unknown3a[2];
	s_path_point next_target;
	byte unknown4c[0xa0 - 0x4c];
	long blocking_object_index;
	short obstacle_type;
	byte unknowna6[0xc4 - 0xa6];
};

/* the place of a firing position and its path sector */
struct s_actor_move_target
{
	s_path_point point;
	long unknown10;
	long index;
};

/* Writes a path of one step (type 6) straight from the actor to a perch, without a search. Returns false
   when the reference names no position. */
// @retail 0x1f9490
bool actor_build_direct_perch_path(long actor_index, s_reference reference, s_actor_move_request *request)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	s_actor_move_target *target = (s_actor_move_target *)firing_position_resolve_reference(reference);
	bool result = false;

	if (target)
	{
		actor_update_path_location(actor_index);
		memset(request, 0, sizeof(*request));
		request->start = actor->location;
		request->target = target->point;
		request->target_index = target->index;
		request->distance = 0.0f;
		request->is_path_complete = true;
		request->path_count = true;
		request->path_index = false;
		request->value32 = 0;
		request->surface_index = NONE;
		request->next_target = target->point;
		request->next_index = target->index;
		request->mode = 6;
		request->blocking_object_index = NONE;
		request->obstacle_type = NONE;
		request->active = true;
		result = true;
	}
	return result;
}

/* the actor's path (+0x50c) with its points */
struct s_actor_path_waypoints
{
	byte field_0[0x1c];
	byte field_1c[0x11];
	char field_2d;
	char path_index;
	byte field_2f;
	s_actor_point_entry path[4];
};

// Checks whether an actor has reached its current path point. The last point is reached within the arrival
// radius; every other point, and the last one when it has a direction to pass in, once the object is less
// than 1.2 times its cull radius short of it along the way. Also tells whether the point is the last one
// and, where it is known, which direction to take from there.
// @retail 0x1f9760
bool actor_has_reached_waypoint(long actor_index, long object_index, point3f const *point, real distance,
	bool *last_out, bool *direction_valid_out, vector3f *direction_out)
{
	bool reached = false;
	s_actor_view *actor = actor_get(actor_index);
	s_object_definition const *definition = (s_object_definition const *)g_tag_instances[moving_object_get(object_index)->tag_index & 0xffff].bytes;
	s_actor_path_waypoints *path = (s_actor_path_waypoints *)((byte *)actor + 0x50c);
	char count = actor->path_count;
	char index = actor->path_index;
	bool last = index + 1 >= count;
	bool direction_valid = false;
	vector3f direction;
	vector3f approach;
	vector3f const *projection_direction = NULL;
	if (actor->has_direct_movement)
	{
		direction_valid = false;
		last = true;
	}
	else if (!last)
	{
		s_path_node_position *next = &path->path[path->path_index + 1].point;
		path_point_vector_between(&path->path[path->path_index].point, next, &direction);
		if (vector3f_normalize_get_length(&direction) > 0.0001f)
			direction_valid = true;
	}
	else
	{
		if (actor->has_facing_override || actor->has_pass_direction)
		{
			direction = *(vector3f *)((byte *)actor + 0x4d8);
			if (vector3f_normalize_get_length(&direction) != 0.0f)
				direction_valid = true;
		}
		if (actor_get_arrival_radius(actor_index) > distance)
			reached = true;
	}
	if (!last)
	{
		if (direction_valid)
		{
			s_path_node_position *previous = actor->path_index > 0 ? &actor->path_entries[actor->path_index - 1].point : (s_path_node_position *)actor->path_start;
			path_point_vector_between(previous, &actor->path_entries[actor->path_index].point, &approach);
			if (vector3f_normalize_get_length(&approach) > 0.0f)
				projection_direction = &approach;
		}
	}
	else if (!reached && direction_valid && actor->has_pass_direction)
		projection_direction = &direction;
	if (projection_direction)
	{
		vector3f const *origin = (vector3f const *)point;
		real remaining = dot3f(projection_direction, (vector3f *)&actor->path_entries[actor->path_index].point.point) - dot3f(origin, projection_direction);
		if (remaining < definition->cull_radius * 1.2f)
			reached = true;
	}
	*last_out = last;
	if (last && !actor->has_facing_override)
		*direction_valid_out = false;
	else
	{
		*direction_valid_out = direction_valid;
		*direction_out = direction;
	}
	return reached;
}

bool projectile_solve_ballistic_arc(real speed, real gravity_scale, point3f const *origin, point3f const *target,
	real *minimum_speed, real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction,
	real *speed_out, real *time_out, real *distance, real *vertical_speed, real *horizontal_speed);

// Tests whether a jump can reach the target, accepting any distance for unrestricted jumpers.
// @retail 0x1f8100
bool actor_can_jump_to_point(long actor_index, point3f const *origin, point3f const *target)
{
	bool fast;
	real speed = actor_get_jump_launch_speed(actor_index, &fast);
	if (fast)
		return true;
	vector3f direction;
	return projectile_solve_ballistic_arc(speed, 1.0f, origin, target, NULL, NULL, NULL, false, &direction,
		NULL, NULL, NULL, NULL, NULL);
}

real normalize2d(point2f *v);

/* Tries to launch the actor at a point along a high arc. It tries the given speed and then, if forced or
   if 1.25 times that speed is enough, the lowest speed that reaches the point plus 0.03, which it
   prefers. A perched unit (pose mode 5) leaps by a unit request. For any other unit the actor keeps a
   pending jump with its direction and speeds, at least 1.2 upward, unless first_type is set or 1.2 times
   the speed of jump height class 1 covers the launch. minimum comes in by address to match the
   original's code. */
static __forceinline bool actor_try_ballistic_launch(s_actor_view *actor, point3f const *target, real speed, bool force,
    bool first_type, real *minimum)
{
    vector3f direction;
    real vertical;
    real horizontal;
    real chosen_speed = speed;
    bool result = projectile_solve_ballistic_arc(speed, 1.0f, &actor->position, target, minimum, NULL, NULL, true,
        &direction, NULL, NULL, NULL, &vertical, &horizontal);
    if (force || speed * 1.25f > *minimum)
    {
        real retry_speed = *minimum + 0.03f;
        real retry_vertical;
        real retry_horizontal;
        if (projectile_solve_ballistic_arc(retry_speed, 1.0f, &actor->position, target, minimum, NULL, NULL, true,
            &direction, NULL, NULL, NULL, &retry_vertical, &retry_horizontal))
        {
            result = true;
            horizontal = retry_horizontal;
            vertical = retry_vertical;
            chosen_speed = retry_speed;
        }
    }
    if (result)
    {
        byte *unit = (byte *)object_get(actor->unit_index);
        if (*(short *)(unit + *(short *)(unit + 0x346) + 0x36) == 5)
        {
            s_unit_request request;
            request.type = 0x2e;
            *(point3f *)((byte *)&request + 4) = *target;
            return unit_request_dispatch(actor->unit_index, &request);
        }
        if (!first_type)
        {
            real base_speed = 0.0f;
            byte *globals = (byte *)g_globals_tag;
            if (globals && *(long *)(globals + 0xc8) > 0)
                base_speed = *(real *)(*(byte **)(globals + 0xcc) + 0x80);
            if (base_speed * 1.2f >= chosen_speed)
                return result;
            actor->has_pending_jump = true;
            actor->has_jump_direction = true;
            *(real *)((byte *)actor + 0x470) = horizontal;
            *(real *)((byte *)actor + 0x474) = vertical > 1.2f ? vertical : 1.2f;
            direction.k = 0.0f;
            if (normalize2d((point2f *)&direction) > 0.0f)
            {
                *(point2f *)((byte *)actor + 0x468) = *(point2f *)&direction;
            }
            else
            {
                vector3f facing = actor->forward;
                if (facing.k != 0.0f)
                {
                    facing.k = 0.0f;
                    if (normalize2d((point2f *)&facing) <= 0.0f)
                        facing = *g_real_math_forward3d;
                }
                *(point2f *)((byte *)actor + 0x468) = *(point2f *)&facing;
            }
            return result;
        }
    }
    return result;
}

// Chooses a launch speed and tries to launch the actor at the target. types has a bit for each of the six
// jump heights the link in the path calls for: the lowest one decides the speed, up to what the character
// can do. Without types, or when forced, the character's own speed is used.
// @retail 0x1f8160
bool actor_try_jump_to_point(long actor_index, signed char const *types, point3f const *target, bool force)
{
    s_actor_view *actor = actor_get(actor_index);
    real minimum = 0.0f;
    bool fast = false;
    bool valid = false;
    bool first_type = false;
    real speed = actor_get_jump_launch_speed(actor_index, &fast);
    if (!types)
        valid = true;
    else
    {
        s_movement_speed_definition *definition = (s_movement_speed_definition *)character_movement_settings_get(actor->character_index);
        if (definition)
        {
            short selected_type = (definition->type < 6 ? definition->type : 6) - 1;
            if (force)
            {
                /* the original joins the two sets here, so the test only fails when both are empty */
                if ((short)(((1 << (selected_type + 1)) - 1) | *types))
                {
                    first_type = (*types & 1) != 0;
                    valid = true;
                }
            }
            else
            {
                for (short i = 0; i < 6; i++)
                {
                    if (*types & (1 << i))
                    {
                        if (i <= selected_type)
                            selected_type = i;
                        real selected_speed = 0.0f;
                        byte *globals = (byte *)g_globals_tag;
                        if (selected_type >= 0 && selected_type < 6 && globals && *(long *)(globals + 0xc8) > 0)
                            selected_speed = *(real *)(*(byte **)(globals + 0xcc) + 0x80 + selected_type * 4);
                        speed = selected_speed;
                        first_type = i == 0;
                        valid = true;
                        break;
                    }
                }
            }
        }
    }
    if (fast)
        force = true;
    if (valid)
        valid = actor_try_ballistic_launch(actor, target, speed, force, first_type, &minimum);
    return valid;
}

long pathfinding_get_current_block(void);
void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);
real path_point_world_distance(s_path_node_position const *a, point3f const *b);
bool actor_is_following_path(long actor_index);

// Moves a unit that is in vertical movement (physics mode 5) up or down along its path, facing the surface
// it is on. Where the path leaves the surface it asks the unit to exit (request 0x23), and where the path
// goes on elsewhere, to take a perch pose (request 0x2d). blocked tells that the path point is reached.
// @retail 0x1f5ab0
void __stdcall actor_update_vertical_movement(long actor_index, vector3f const *input, vector3f *facing_out,
    short *type_out, vector3f *movement_out, bool *blocked)
{
    byte *actor = (byte *)actor_get(actor_index);
    real distance = 3.402823466e38f;
    byte *entry = NULL;
    byte *surface = NULL;
    vector3f movement;
    vector3f facing = *(vector3f *)(actor + 0x290);
    movement = *g_real_math_zero_vector3d;
    actor[0x6d1] = false;
    point3f position = *(point3f *)(actor + 0x238);
    if (*(long *)(actor + 0x18) != NONE)
    {
        byte *unit = (byte *)object_get(*(long *)(actor + 0x18));
        position.z = *(real *)(unit + *(short *)(unit + 0x116) + 0x30);
    }
    long const &unit_index = *(long *)(actor + 0x18);
    if (actor[0x5d0] && !actor[0x5d2] && *(signed char *)(actor + 0x53a) >= 0 && *(signed char *)(actor + 0x53a) < *(signed char *)(actor + 0x539))
    {
        if (actor_is_following_path(actor_index))
        {
            entry = actor + 0x53c + *(signed char *)(actor + 0x53a) * 0x1c;
            long surface_index = *(short *)(entry + 8);
            if (surface_index != NONE)
                surface = *(byte **)((byte *)pathfinding_get_current_block() + 0x3c) + surface_index * 0x14;
            distance = path_point_world_distance((s_path_node_position *)(entry + 0xc), &position);
        }
        vector3f direction = *input;
        if (vector3f_normalize_get_length(&direction) == 0.0f)
            direction = *g_real_math_up3d;
        if (surface)
        {
            facing = ((vector3f *)*(byte **)((byte *)pathfinding_get_current_block() + 0x2c))[*(word *)(surface + 8)];
            facing.k = 0.0f;
            if (vector3f_normalize_get_length(&facing) == 0.0f)
            {
                facing = *(vector3f *)(actor + 0x290);
                facing.k = 0.0f;
                if (vector3f_normalize_get_length(&facing) == 0.0f)
                    facing = *g_real_math_forward3d;
            }
        }
        else
        {
            object_get_facing_in_world(unit_index, &facing, NULL);
            facing.k = 0.0f;
            if (vector3f_normalize_get_length(&facing) == 0.0f)
            {
                facing = *(vector3f *)(actor + 0x290);
                facing.k = 0.0f;
                if (vector3f_normalize_get_length(&facing) == 0.0f)
                    facing = *g_real_math_forward3d;
            }
        }
        if (actor[0x5d0])
        {
            if (surface && *(short *)surface == 2)
            {
                if (*(short *)(surface + 0xa) == 2 && actor_get_vertical_exit_height(unit_index) > distance)
                {
                    point3f target;
                    path_point_get_world_position((s_path_node_position *)(entry + 0xc), &target);
                    s_unit_request request;
                    request.type = 0x23;
                    *(point3f *)((byte *)&request + 0x14) = target;
                    *(vector3f *)((byte *)&request + 8) = facing;
                    unit_request_dispatch(unit_index, &request);
                    *blocked = true;
                    goto done;
                }
                if (actor_get_arrival_radius(actor_index) > distance)
                {
                    *blocked = true;
                    goto done;
                }
            }
            else
            {
                s_unit_request request;
                request.type = 0x2d;
                *(short *)((byte *)&request + 4) = 2;
                *(point3f *)((byte *)&request + 8) = position;
                *(vector3f *)((byte *)&request + 0x14) = facing;
                unit_request_dispatch(unit_index, &request);
            }
        }
        if (!*blocked)
        {
            if (direction.k > 0.0f)
            {
                movement.j = movement.i = 0.0f;
                movement.k = 1.0f;
            }
            else if (direction.k < 0.0f)
            {
                movement.j = movement.i = 0.0f;
                movement.k = -1.0f;
            }
        }
    }
done:
    if (facing_out)
        *facing_out = facing;
    if (type_out)
        *type_out = 0;
    if (movement_out)
        *movement_out = movement;
}

real arccosine_clamped(real cosine);
#define MIN(a, b) ((a) > (b) ? (b) : (a))

/* Returns the share of its full speed at which a vehicle or a flying unit may move along its path: the smallest
   of four scales, times one for its present velocity and the speed scale of the goal. The four slow it down
   when it faces away from where it wants to go, before a turn, before the end of the path (to the speed for
   passing through, if it has one), and behind an object in its way. The settings are those for the vehicle:
   +0x1c is the distance within which it slows down, +0x5c, +0x58 and +0x54 are the lowest scales for facing,
   turn and end. The actor is looked up twice to match the original's code. */
// @retail 0x1f9e70
real actor_get_path_speed_scale(long actor_index, long object_index, point2f const *position,
    vector2f const *path_direction, vector2f const *facing, vector2f const *desired,
    vector2f const *next_direction, real distance, bool ignore_facing)
{
    s_actor_view *actor = actor_get(actor_index);
    s_actor_moving *moving = actor_moving_get(actor_index);
    s_slot_object_view *object = object_get(object_index);
    byte *settings = (byte *)actor_get_character_vehicle_entry(actor_index, object->tag_index);
    real speed_scale;
    real facing_scale = 1.0f;
    real turning_scale = 1.0f;
    real velocity_scale = 1.0f;
    real following_scale = 1.0f;
    speed_scale = actor->speed_scale != 0.0f ? actor->speed_scale : 1.0f;
    if (!ignore_facing)
    {
        real minimum = *(real *)(settings + 0x5c);
        real dot = facing->j * desired->j + facing->i * desired->i;
        if (dot < 0.0f)
            dot = 0.0f;
        facing_scale = (1.0f - minimum) * dot + minimum;
        vector2f velocity = *(vector2f const *)&object->velocity;
        planar_normalize(&velocity);
        velocity_scale = (dot_product2d_stepwise(desired, &velocity) + 2.0f) * 0.3333333432674408f;
    }
    real radius = *(real *)(settings + 0x1c);
    if (next_direction && radius * 2.0f > distance)
    {
        real minimum = *(real *)(settings + 0x58);
        real angle = arccosine_clamped((real)CLAMP_TO_RANGE(desired->j * next_direction->j +
            desired->i * next_direction->i, -1.0, 1.0)) * 0.31830987334251404f;
        real fraction = 1.0f - (angle > 1.0f ? 1.0f : angle);
        real scale = (1.0f - minimum) * fraction * fraction + minimum;
        turning_scale = (1.0f - scale) * distance / (radius * 2.0f) + scale;
    }
    real approach_scale = 1.0f;
    if (!moving->can_pass_through)
    {
        real x = actor->path_destination.point.x - position->x;
        real y = actor->path_destination.point.y - position->y;
        real remaining = (real)sqrt(y * y + x * x);
        if (radius > remaining)
        {
            real minimum = *(real *)(settings + 0x54);
            approach_scale = (1.0f - minimum) / radius * remaining + minimum;
        }
    }
    else if (actor->pass_through_speed != 0.0f)
    {
        real x = actor->path_destination.point.x - position->x;
        real y = actor->path_destination.point.y - position->y;
        real remaining = (real)sqrt(y * y + x * x);
        if (radius > remaining)
        {
            real minimum = actor->pass_through_speed / speed_scale;
            approach_scale = (1.0f - minimum) / radius * remaining + minimum;
        }
    }
    if (moving->has_valid_path && moving->route_status == 1 && actor->obstacle_action == 7 &&
        actor->blocking_object_index != NONE)
    {
        s_slot_object_view *other = object_get(actor->blocking_object_index);
        real x = object->bounds_center.x - other->bounds_center.x;
        real y = object->bounds_center.y - other->bounds_center.y;
        real z = object->bounds_center.z - other->bounds_center.z;
        real gap = (real)sqrt(z * z + y * y + x * x) - (other->bounds_radius + *(real *)(settings + 0x14));
        if (!(gap > 0.0f))
            gap = 0.0f;
        if (*(real *)(settings + 0x1c) > gap)
        {
            real closing = dot_product2d((vector2f const *)&object->velocity, path_direction) -
                dot_product2d(path_direction, (vector2f const *)&other->velocity);
            if (closing > 0.0f)
            {
                real fraction = (*(real *)(settings + 0x1c) - gap) / *(real *)(settings + 0x1c);
                fraction = fraction < 0.0f ? 0.0f : fraction > 1.0f ? 1.0f : fraction;
                following_scale = (real)pow(1.0f - fraction, closing * 0.5f);
            }
            if (gap < 2.0f)
            {
                real limit = 1.0f - (2.0f - gap) * 0.5f;
                if (following_scale > limit)
                    following_scale = limit;
            }
        }
    }
    real scale = MIN(facing_scale, MIN(turning_scale, approach_scale));
    scale = MIN(scale, following_scale) * velocity_scale;
    return scale * speed_scale;
}


#include "object_markers.h"
#include "actor_path_settings.h"
bool path_can_climb_height(point3f const *start, point3f const *end, s_path_settings const *settings);
bool path_can_vault_height(point3f const *start, point3f const *end, s_path_settings const *settings);
bool path_choose_climb_marker(long actor_index, long object_index, real distance, s_object_marker *out, point3f *point);
bool path_choose_vault_marker(long actor_index, long object_index, real distance, s_object_marker *out, point3f *point);

/* Takes the actor over the obstacle in its path by climbing (type 5) or vaulting (type 3) at one of the markers
   on the object. Near the marker it first turns the actor on the spot. Once the actor faces it, the unit is
   asked for the move, and with allow_jump set the actor jumps if the unit can't do it. An object where this
   fails is remembered for five seconds, as actor_remember_transition_object does. Returns false when there is
   no marker to use or it is still too far away, and true otherwise, even if the move fails. */
// @retail 0x1f7c70
bool __stdcall actor_try_obstacle_transition(long actor_index, short type, bool allow_jump, vector3f *direction_out, short *type_out, vector3f *movement_out)
{
    s_actor_view *actor = actor_get(actor_index);
    long object_index = actor->blocking_object_index;
    bool result = false;
    byte *character = (byte *)character_movement_settings_get(actor->character_index);
    bool failed = false;
    transform4x3f animation;
    s_object_marker marker;
    point3f target;
    real minimum;
    switch (type)
    {
    case 5:
        if (!unit_animation_get_start_matrix(actor->unit_index, 0x5000534, 0x5000049, 3, &animation, false) ||
            !path_choose_climb_marker(actor_index, object_index, *(real *)(character + 4), &marker, &target))
            goto failed;
        minimum = 0.8660253882408142f;
        break;

    case 3:
        if (!unit_animation_get_start_matrix(actor->unit_index, 0x5000281, 0x5000049, 3, &animation, false) ||
            !path_choose_vault_marker(actor_index, object_index, *(real *)(character + 4), &marker, &target))
            goto failed;
        minimum = 0.95f;
        break;

    default:
        goto failed;
    }

    {
        vector3f direction;
        vector3d_from_points3d(&actor->position, &target, &direction);
        direction.k = 0.0f;
        real distance = vector3f_normalize_get_length(&direction);

        if (distance > 0.0f &&
            animation.position.x * -1.3f > distance &&
            dot3f(&actor->forward, &direction) > 0.0f)
        {
            if (fabs(dot3f(&marker.matrix.left, &direction)) < minimum)
                goto failed;

            if (dot3f(&actor->forward, &direction) > 0.99f)
            {
                result = false;
                actor_remember_transition_object(actor_index, object_index);

                s_path_settings settings;
                actor_build_path_settings(actor_index, &settings);

                s_unit_request request;
                bool can_move = false;

                switch (type)
                {
                case 5:
                    if (path_can_climb_height(&actor->position, &target, &settings))
                    {
                        request.type = 0x2b;
                        can_move = true;
                    }
                    break;

                case 3:
                    if (path_can_vault_height(&actor->position, &target, &settings))
                    {
                        request.type = 0x2a;
                        can_move = true;
                    }
                    break;
                }

                if (can_move)
                {
                    *(vector3f *)((byte *)&request + 0x10) = direction;
                    *(point3f *)((byte *)&request + 4) = target;
                    result = unit_request_dispatch(actor->unit_index, &request);

                    if (result)
                    {
                        actor->blocking_object_index = NONE;
                        actor->obstacle_action = NONE;
                        goto completed;
                    }
                }

                if (allow_jump && actor_try_jump_to_point(actor_index, 0, &target, true))
                {
                    actor->blocking_object_index = NONE;
                    actor->obstacle_action = NONE;
                }

                if (!result)
                    failed = true;
            }
            else
            {
                *direction_out = direction;
                *type_out = 0;
                *movement_out = *g_real_math_zero_vector3d;
                *((bool *)actor + 0x6d2) = true;
                *((bool *)actor + 0x6d1) = false;
                actor->is_moving = false;
            }

completed:
            result = true;
            if (failed)
                goto failed;

            return result;
        }

        goto done;
    }

failed:
    *movement_out = *g_real_math_zero_vector3d;
    actor = actor_get(actor_index);
    *(long *)((byte *)actor + 0x300) = object_index;
    *(short *)((byte *)actor + 0x304) = g_game_time_globals->ticks_per_second * 5;

done:
    return result;
}

struct s_pathfinding_data;
struct s_obstacle_list;
struct s_path_location;
struct s_avoidance_trace
{
    real distance;
    long sector;
    long edge;
    short obstacle;
    short group;
};
bool __stdcall avoidance_trace_clearance(s_pathfinding_data const *pathfinding, s_obstacle_list const *obstacles,
    short ignored_obstacle, point2f const *origin, long sector, long target_sector, point2f const *direction,
    real radius, real distance, bool first, bool stop_at_goal, bool ignore_flagged,
    s_path_location const *location, s_avoidance_trace *trace);
real normalize2d(point2f *v);

static inline void point_along_vector2d(point2f const *point, vector2f const *vector, real t, point2f *result)
{
    result->x = vector->i * t + point->x;
    result->y = vector->j * t + point->y;
}

static inline bool avoidance_trace_obstacles(s_pathfinding_data const *pathfinding, s_obstacle_list const *obstacles,
    short ignored_obstacle, point2f const *origin, long sector, long target_sector, point2f const *direction,
    real radius, real distance, bool first, bool stop_at_goal, bool ignore_flagged, s_avoidance_trace *trace)
{
    return avoidance_trace_clearance(pathfinding, obstacles, ignored_obstacle, origin, sector, target_sector,
        direction, radius, distance, first, stop_at_goal, ignore_flagged, 0, trace);
}

PRIVATE inline real movement_normalize2d(point2f *v)
{
    real length = (real)sqrt(v->x * v->x + v->y * v->y);
    if (!(fabs(length) < 0.0001f))
    {
        real inverse = 1.0f / length;
        v->x *= inverse;
        v->y *= inverse;
    }
    else
        length = 0.0f;
    return length;
}

// Returns the angle in radians by which a vehicle steers aside on its way to target, to come round there
// within its turn radius and leave along facing. type is 0 for the last path point and 1 for others. The
// angle is 0 when the vehicle is too near or an obstacle is in the way, and negative for a turn to the
// left.
// @retail 0x1f99d0
real actor_get_turn_adjustment(long actor_index, long object_index, short type, point2f const *target,
    point2f const *origin, point2f const *facing, s_obstacle_list const *obstacles)
{
    point2f const *const *origin_reference = &origin;
    point2f const *start_point = *origin_reference;
    s_actor_view *actor = actor_get(actor_index);
    byte *entry = (byte *)actor_get_character_vehicle_entry(actor_index, object_get(object_index)->tag_index);
    real result = 0.0f;
    real radius = *(real *)(entry + 0x28);
    point2f direction;
    vector2d_from_points2d(start_point, target, &direction);
    movement_normalize2d(&direction);
    vector2f side = { 0.0f - direction.y, direction.x };
    bool left = dot_product2d((vector2f const *)facing, &side) > 0.0f;
    point2f center;
    if (type == 0)
    {
        vector2f perpendicular = { 0.0f - facing->y, facing->x };
        if (left)
            point_along_vector2d(target, &perpendicular, radius, &center);
        else
            point_along_vector2d(target, &perpendicular, 0.0f - radius, &center);
    }
    else if (type == 1)
    {
        point2f difference;
        vector2d_from_points2d(facing, &direction, &difference);
        normalize2d(&difference);
        point_along_vector2d(target, (vector2f const *)&difference, -radius, &center);
    }
    else goto done;
    point2f adjusted;
    if (left)
        point_along_vector2d(&center, &side, 0.0f - radius, &adjusted);
    else
        point_along_vector2d(&center, &side, radius, &adjusted);
    real lateral = dot_product2d((vector2f const *)&adjusted, &side) - dot_product2d((vector2f const *)start_point, &side);
    real forward = adjusted.y * direction.y;
    forward += adjusted.x * direction.x;
    forward -= dot_product2d_stepwise((vector2f const *)start_point, (vector2f const *)&direction);
    real forward_minimum = radius * 0.11f;
    if (forward > forward_minimum)
    {
        real fraction = forward > radius * 1.3f ? 1.0f : (forward - forward_minimum) / (radius * 1.189999938f);
        real offset = (fraction * 1.5f - 1.0f) * lateral;
        point2f waypoint;
        point_along_vector2d(&adjusted, &side, offset, &waypoint);
        point2f desired;
        vector2d_from_points2d(start_point, &waypoint, &desired);
        real distance = movement_normalize2d(&desired);
        vector3f local_direction = { desired.x, desired.y, 0.0f };
        point3f local_origin = { start_point->x, start_point->y, actor->position.z };
        path_node_vector_from_world(actor->location.point.output_index, &local_direction, &local_direction);
        path_node_point_from_world(actor->location.point.output_index, &local_origin, &local_origin);
        long sector = *(long *)((byte *)actor + 0x28c);
        if (sector != NONE)
        {
            s_avoidance_trace trace;
            if (avoidance_trace_obstacles((s_pathfinding_data *)pathfinding_get_current_block(), obstacles, NONE, (point2f *)&local_origin, sector, NONE,
                (point2f *)&local_direction, *(real *)(entry + 0x14), distance, false, false, false, &trace))
                goto done;
        }
        real cosine = dot_product2d((vector2f const *)&desired, (vector2f const *)&direction);
        cosine = (real)(cosine > 1.0f ? 1.0 : cosine);
        result = arccosine_clamped(cosine);
        if (left) result = 0.0f - result;
    }
done:
    return result;
}

struct s_collision_test_result;
struct s_obstacle_collision
{
    long type;
    real fraction;
    byte field_8[0x24 - 8];
    short material;
    byte field_26[0x5c - 0x26];
};
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
    long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);
void unit_get_body_marker_position(long unit_index, point3f *position);
bool firing_position_get_world_facing(vector3f *direction, s_reference reference);
real normalize2d(point2f *vector);
long object_get_root(long object_index);

PRIVATE __forceinline real actor_approach_dot_product(point2f const *direction, point2f const *offset)
{
    real dot_product = 0.0f;
    dot_product = direction->x * offset->x + direction->y * offset->y;
    return dot_product;
}

// Checks whether the actor can go straight to a perch: it is within 3.5 of the perch, more than 1.2 in
// front of it, and nothing is in between, or only something within about 0.3 of the perch.
// @retail 0x1f9580
bool actor_can_approach_perch_directly(long actor_index, s_reference reference)
{
    (void)&reference;
    s_actor_moving *actor = actor_moving_get(actor_index);
    s_path_node_position *target = (s_path_node_position *)firing_position_resolve_reference(reference);
    bool result = false;
    if (target && (*(word *)((byte *)target + 0xe) & 0x20) && actor->unit_index != NONE)
    {
        point3f origin, destination;
        unit_get_body_marker_position(actor->unit_index, &origin);
        path_point_get_world_position(target, &destination);
        vector3f perch_to_actor;
        vector3d_from_points3d(&destination, &origin, &perch_to_actor);
        real distance_squared = perch_to_actor.i * perch_to_actor.i + perch_to_actor.j * perch_to_actor.j + perch_to_actor.k * perch_to_actor.k;
        if (distance_squared < 12.25f)
        {
            vector3f facing;
            firing_position_get_world_facing(&facing, reference);
            point2f direction;
            direction.x = facing.i;
            direction.y = facing.j;
            if (normalize2d(&direction) > 0.0f)
            {
                point2f planar_offset;
                planar_offset.x = origin.x - destination.x;
                planar_offset.y = origin.y - destination.y;
                if (actor_approach_dot_product(&direction, &planar_offset) > 1.2f && actor->unit_index != NONE)
                {
                    s_obstacle_collision collision;
                    collision.material = NONE;
                    vector3f ray;
                    vector3d_from_points3d(&origin, &destination, &ray);
                    if (!collision_trace_line(0x1808c2d, &origin, &ray, object_get_root(actor->unit_index),
                        NONE, (s_collision_test_result *)&collision) || collision.fraction >= 1.0f ||
                        (1.0f-collision.fraction)*(1.0f-collision.fraction)*distance_squared < 0.1f)
                        result = true;
                }
            }
        }
    }
    return result;
}
