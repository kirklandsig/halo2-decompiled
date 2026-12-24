// @flags /O2 /arch:SSE /Gr
/* Setting an actor's movement goal and asking for a path to it. The goal types are 0 none, 1 stay in
   place, 2 a point in a path sector, 3 a point reached directly, 4 a firing position, 5 a firing
   position reached directly, 6 a perch and 7 a prop. Setting the same point or firing position again
   only plans the path anew when that is due. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "actor_path_movement.h"
#include "path_point_positions.h"
#include "actor_movement_goals.h"
#include "real_math_types.h"
#include "firing_position_ownership.h"
#include <string.h>
#include "props.h"

void actor_reset_movement_goal(long index);
bool __stdcall actor_plan_path(long actor_index, long unknown);
void __stdcall actor_claim_firing_position(long actor_index, s_reference reference);

struct s_actor_cover_pose
{
    byte field_0[0x5c];
    short type;
    byte field_5e[2];
    point3f point;
    vector3f direction;
};
struct s_actor_cover_marker
{
    byte field_0[0x54];
    point2f direction;
    byte field_5c[4];
    point3f point;
    byte field_6c[4];
};
struct s_dynamic_firing_points_view
{
    short salt;
    short type;
    byte field_4[8];
    s_path_node_position point;
    byte field_1c[0x34 - 0x1c];
    long sector;
    byte field_38[0x484 - 0x38];
};
bool __stdcall firing_position_find_cover_start(long actor_index, s_path_node_position const *origin, long sector,
    short type, bool alternate, point3f const *point, vector3f const *direction,
    s_path_node_position *out, long *sector_out);
bool path_build_animation_start_transform(long object_index, long mode, long set, point3f const *point,
    vector3f const *direction, transform4x3f *out);
bool path_find_reachable_sector(point3f const *origin, point3f const *target, long sector, long *sector_out);
point3f *object_get_world_position(long object_index, point3f *point);
real vector3f_normalize_get_length(vector3f *vector);

// Fits a cover pose (type 1 to 3) to a firing position and sends the actor to the point where the animation
// for it starts. The position is one of the scenario's or, with bit 0x8000 set, one of a dynamic set, whose
// markers source holds. Returns the point, facing and type of the pose; available_out is set as soon as the
// pose fits, even if there is no path.
// @retail 0x1f4a20
bool actor_set_cover_pose_goal(s_actor_cover_pose const *entries, long actor_index, s_reference reference, s_actor_cover_marker const *source,
    bool alternate, s_path_node_position *pose_point_out, vector3f *direction_out,
    signed char *type_out, bool *available_out)
{
    s_actor_view *actor = actor_get(actor_index);
    bool result = false;
    actor_update_path_location(actor_index);
    s_firing_position_definition_view *target = firing_position_resolve_reference(reference);
    s_path_node_position origin;
    s_path_node_position destination;
    vector3f direction;
    long sector;
    signed char type;
    if (!(reference.block_or_type & 0x8000))
    {
        if (!entries->type)
            goto done;
        if (!firing_position_find_cover_start(actor_index, (s_path_node_position *)target, *(long *)((byte *)target + 0x14),
            entries->type, alternate, &entries->point, &entries->direction, &destination, &sector))
            goto done;
        origin.point = entries->point;
        origin.output_index = ((s_path_node_position *)target)->output_index;
        type = (signed char)entries->type;
        if (!path_node_vector_to_world(((s_path_node_position *)target)->output_index, &entries->direction, &direction))
            goto done;
    }
    else
    {
        if (!source)
            goto done;
        s_dynamic_firing_points_view *record = (s_dynamic_firing_points_view *)(g_ai_dynamic_firing_points->data + (reference.block_or_type & 0x7fff) * sizeof(s_dynamic_firing_points_view));
        if (record->type != 1)
            goto done;
        point3f const *point = &source[reference.entry_index].point;
        path_node_point_from_world(record->point.output_index, point, &origin.point);
        origin.output_index = record->point.output_index;
        if (entries->type != 1 && entries->type != 2 && entries->type != 3)
            goto done;
        type = (signed char)entries->type;
        direction.i = -1.0f * source[reference.entry_index].direction.x;
        direction.j = -1.0f * source[reference.entry_index].direction.y;
        direction.k = 0.0f;
        if (!(vector3f_normalize_get_length(&direction) > 0.0f))
            goto done;
        long mode = NONE;
        switch (type)
        {
        case 1: mode = alternate ? 0x10000229 : 0x110001b4; break;
        case 2: mode = alternate ? 0x1100022a : 0x120001b5; break;
        case 3: mode = alternate ? 0x0b0006c4 : 0x0c0006c3; break;
        }
        point3f adjusted;
        if (actor_index != NONE)
        {
            transform4x3f matrix;
            s_actor_view *path_actor = actor_get(actor_index);
            if (!path_build_animation_start_transform(path_actor->unit_index, mode, 0x5000049, point, &direction, &matrix))
                goto done;
            adjusted = matrix.position;
        }
        else
            adjusted = *point;
        path_node_point_from_world(record->point.output_index, &adjusted, &destination.point);
        destination.output_index = record->point.output_index;
        if (!path_find_reachable_sector(&record->point.point, &destination.point, record->sector, &sector))
            goto done;
    }
    *available_out = true;
    /* an actor that already covers or peeks (pose modes 6 and 7) in the same place and way stays there */
    if (actor->location.point.output_index == ((s_path_node_position *)target)->output_index)
    {
        s_slot_object_view *unit = object_get(actor->unit_index);
        short animation = *(short *)((byte *)unit + *(short *)((byte *)unit + 0x346) + 0x36);
        if (animation == 6 || animation == 7)
        {
            point3f world;
            point3f position;
            path_point_get_world_position(&origin, &world);
            object_get_world_position(actor->unit_index, &position);
            unit = object_get(actor->unit_index);
            vector3f forward;
            long parent_index = *(long *)((byte *)unit + 0x14);
            if (parent_index == NONE)
                forward = *(vector3f *)((byte *)unit + 0x70);
            else
            {
                signed char node = *(signed char *)((byte *)unit + 0x18);
                s_slot_object_view *parent = object_get(parent_index);
                transform4x3f const *matrix = (transform4x3f const *)((byte *)parent + *(short *)((byte *)parent + 0x116)) + node;
                vector3f const *vector = (vector3f const *)((byte *)unit + 0x70);
                real x = vector->i;
                real y = vector->j;
                real z = vector->k;
                forward.i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
                forward.j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
                forward.k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
            }
            real x = world.x - position.x;
            real y = world.y - position.y;
            real z = world.z - position.z;
            if (0.1f * 0.1f > z * z + y * y + x * x &&
                (forward.j * direction.j + forward.i * direction.i) + forward.k * direction.k > 0.99f)
                destination = actor->location.point;
        }
    }
    if (actor_set_point_goal(actor_index, &destination, sector, NONE, false))
    {
        actor->is_cover_goal = true;
        result = true;
        *pose_point_out = origin;
        *direction_out = direction;
        *type_out = type;
        actor_claim_firing_position(actor_index, reference);
    }
done:
    return result;
}

/* the movement goal of an actor, from +0x4ac */
struct s_actor_movement_goal
{
	short goal_type;
	bool can_pass_through;
	byte field_3;
	real pass_through_speed;
	real speed_scale;
	s_path_node_position field_c;
	long field_1c;
	real arrival_radius_override;
	real prop_radius;
	bool has_pass_direction;
	bool has_facing_override;
	byte field_2a[0x38 - 0x2a];
	long target_object_index;
	bool is_cover_goal;
};

inline void actor_movement_goal_reset(s_actor_movement_goal *goal)
{
	goal->goal_type = 0;
	goal->can_pass_through = false;
	goal->pass_through_speed = 0.0f;
	goal->speed_scale = 0.0f;
	goal->arrival_radius_override = 0.0f;
	goal->prop_radius = 0.0f;
	goal->has_pass_direction = false;
	goal->has_facing_override = false;
	goal->target_object_index = NONE;
	goal->is_cover_goal = false;
}

// Makes the actor stay where it is. A moving vehicle in forward flight (steering mode 4) gets its present
// position as a point to pass through instead.
// @retail 0x1f4280
bool __stdcall actor_hold_position(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->steering_mode == 4 && actor->is_moving)
	{
		s_path_node_position point;
		point.point = actor->position;
		point.output_index = NONE;
		return actor_set_point_goal(actor_index, &point, NONE, NONE, true);
	}
	actor_claim_firing_position(actor_index, g_firing_position_none);
	if (actor->goal_type != 1)
		actor->goal_type = 1;
	return actor_plan_path(actor_index, 0);
}

// Makes a point the goal. target_index is the path sector of the point; without one the goal is cleared
// unless the actor flies. unknown is the object the actor goes to, and unknown2 lets it pass through the
// point. A point within 0.1 of the present goal counts as the same.
// @retail 0x1f4460
bool actor_set_point_goal(long actor_index, s_path_node_position const *point, long target_index, long unknown, bool unknown2)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->is_flying && target_index == NONE)
	{
		actor_reset_movement_goal(actor_index);
		result = false;
	}
	else
	{
		actor_claim_firing_position(actor_index, g_firing_position_none);
		if (actor->goal_type == 2 && actor->goal_sector_index == target_index &&
			!(path_point_distance_squared(point, &actor->goal_target) > 0.1f * 0.1f))
		{
			if (actor->can_update_path && !actor->has_attempted_path_search)
				result = actor_plan_path(actor_index, 0);
		}
		else
		{
			actor_reset_movement_goal(actor_index);
			actor_movement_goal_reset((s_actor_movement_goal *)&actor->goal_type);
			actor->goal_type = 2;
			actor->can_pass_through = unknown2;
			actor->goal_target = *point;
			actor->goal_sector_index = target_index;
			actor->target_object_index = unknown;
			if (actor->is_flying)
				actor->flight_steering_mode = 0;
			result = actor_plan_path(actor_index, 0);
		}
	}
	return result;
}

// Makes a point the goal that the actor reaches directly, without a path sector. target_index is the object
// it goes to or NONE, and unknown lets it pass through the point.
// @retail 0x1f45c0
bool actor_set_direct_point_goal(long actor_index, s_path_node_position const *point, long target_index, bool unknown)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	actor_claim_firing_position(actor_index, g_firing_position_none);
	if (actor->goal_type == 3 && !(path_point_distance_squared(point, &actor->goal_target) > 0.1f * 0.1f))
	{
		if (actor->can_update_path && !actor->has_attempted_path_search)
			result = actor_plan_path(actor_index, 0);
	}
	else
	{
		actor_reset_movement_goal(actor_index);
		actor_movement_goal_reset((s_actor_movement_goal *)&actor->goal_type);
		actor->goal_type = 3;
		actor->can_pass_through = unknown;
		actor->goal_target = *point;
		actor->goal_sector_index = NONE;
		actor->target_object_index = target_index;
		actor->flight_steering_mode = 0;
		result = actor_plan_path(actor_index, 0);
	}
	return result;
}

// Makes a firing position the goal, of type 4, 5 or 6. scratch is a path search already made for this
// actor, or NULL to make a new one. unknown lets the actor pass through the position.
// @retail 0x1f46f0
bool __stdcall actor_set_firing_position_goal(long actor_index, short type, s_reference reference, byte *scratch, bool unknown)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	if (actor->goal_type == type && *(long *)&actor->goal_target == *(long *)&reference)
	{
		if (actor->can_update_path && !actor->has_attempted_path_search)
		{
			if (actor->path_exclusion_mask > 0)
				scratch = NULL;
			result = actor_plan_path(actor_index, (long)scratch);
		}
	}
	else
	{
		actor_reset_movement_goal(actor_index);
		if (scratch)
			memcpy((byte *)actor + 0x5b4, scratch + 0x70, 0x1c);
		actor_movement_goal_reset((s_actor_movement_goal *)&actor->goal_type);
		actor->goal_type = type;
		*(s_reference *)&actor->goal_target = reference;
		*((byte *)actor + 0x4bc) = false;
		actor->unknown3f1 = false;
		actor->can_pass_through = unknown;
		result = actor_plan_path(actor_index, (long)scratch);
	}
	return result;
}

/* the parts of a unit or vehicle that decide how fast it can stop */
struct s_stopping_object
{
	long definition_index;
	byte unknown004[0x70 - 0x4];
	vector3f forward;
	byte unknown07c[0x88 - 0x7c];
	vector3f velocity;
	byte unknown094[0x3dc - 0x94];
	byte movement_type;
};

struct s_stopping_object_header
{
	byte unknown00[8];
	s_stopping_object *object;
};

struct s_stopping_vehicle_definition
{
	byte unknown000[0x1f4];
	real maximum_speed;
	byte unknown1f8[4];
	real acceleration;
};

struct s_stopping_unit_definition
{
	byte unknown000[0x2dc];
	real maximum_speed;
	byte unknown2e0[4];
	real acceleration;
	real deceleration;
	byte unknown2ec[0x2f4 - 0x2ec];
	real speed_scale;
};

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

static inline byte stopping_object_get_movement_type(s_stopping_object *object)
{
	return object->movement_type;
}

/* Estimates how far the actor's unit or vehicle travels before it stops, and how far while it speeds up
   to its top speed and stops again. The speeds come from the definition of a flying unit or of a vehicle
   that can move sideways (steering mode 3); others get fixed ones, and a vehicle with another steering
   mode counts as standing still. */
// @retail 0x1f40b0
void actor_estimate_braking_travel(long actor_index, real *stopping_distance, real *round_trip_distance)
{
	s_actor_view *actor = actor_get(actor_index);
	real maximum_speed = 2.5f;
	real speed = 0.0f;
	real acceleration = 15.0f;
	real deceleration = 24.0f;

	if (actor->vehicle_index != NONE)
	{
		if (actor->steering_mode == 3)
		{
			s_stopping_object *vehicle = ((s_stopping_object_header *)g_object_headers->data)[actor->vehicle_index & 0xffff].object;
			s_stopping_vehicle_definition *definition = (s_stopping_vehicle_definition *)g_tag_instances[vehicle->definition_index & 0xffff].bytes;

			speed = dot3f(&vehicle->velocity, &vehicle->forward);
			maximum_speed = definition->maximum_speed;
			acceleration = definition->acceleration;
			deceleration = definition->acceleration;
		}
	}
	else if (actor->unit_index != NONE)
	{
		s_stopping_object *unit = (s_stopping_object *)object_try_get(actor->unit_index, 1);

		if (unit)
		{
			s_stopping_unit_definition *definition = (s_stopping_unit_definition *)g_tag_instances[unit->definition_index & 0xffff].bytes;

			speed = dot3f(&unit->velocity, &unit->forward);
			if (stopping_object_get_movement_type(unit) == 2)
			{
				maximum_speed = definition->maximum_speed;
				acceleration = definition->acceleration;
				deceleration = definition->deceleration;
				if (actor->is_crouching && definition->speed_scale > 0.0f)
				{
					maximum_speed = definition->speed_scale * maximum_speed;
					acceleration = definition->speed_scale * acceleration;
					deceleration = definition->speed_scale * deceleration;
				}
			}
		}
	}

	if (stopping_distance)
		*stopping_distance = speed * speed / (deceleration * 2.0f);
	if (round_trip_distance)
	{
		if (speed > maximum_speed)
			maximum_speed = speed;
		*round_trip_distance = (maximum_speed * maximum_speed - speed * speed) / (acceleration * 2.0f) +
			maximum_speed * maximum_speed / (deceleration * 2.0f);
	}
}

void __stdcall prop_update_path_location(long prop_index);
void prop_mark_unreachable(long prop_index, long actor_index, bool is_unreachable);

// Makes a prop the goal, to be approached to within the given distance; unknown lets the actor pass through
// the goal. The goal is set anew when the prop has changed its path sector or is farther than that distance
// from where the path leads. Without a path the prop is marked as unreachable.
// @retail 0x1f4810
bool __stdcall actor_set_prop_goal(long actor_index, long prop_index, real distance, bool unknown)
{
	s_actor_view *actor = actor_get(actor_index);
	/* the volatile writes of reset below match the original's code */
	bool reset = false;

	actor_claim_firing_position(actor_index, g_firing_position_none);
	actor->can_pass_through = unknown;
	if (actor->goal_type == 7 && *(long *)&actor->goal_target == prop_index && actor->prop_radius == distance)
	{
		real separation = 0.0f;
		s_actor_object_observation *state = prop_state_get_from_ref((s_prop_datum *)prop_node_get(prop_index));
		prop_update_path_location(prop_index);
		if (actor->is_flying)
			separation = path_point_world_distance(&((s_actor_moving *)actor)->destination, (point3f *)state->torso_marker_point);
		else
		{
			((s_actor_moving *)actor)->destination = ((s_prop_state_view *)state)->location;
			if (actor->path_destination.output_index == state->output_index && *(long *)actor->path_destination_sector_index == state->sector_index)
			{
				separation = path_point_distance(&actor->path_destination, &((s_prop_state_view *)state)->location);
			}
			else
				reset = true;
		}
		if (separation > distance)
			*(bool volatile *)&reset = true;
	}
	else
		*(bool volatile *)&reset = true;
	if (reset)
	{
		s_prop_node_view *node = prop_node_get(prop_index);
		s_prop_state_view *state = prop_node_state(node);
		actor_reset_movement_goal(actor_index);
		actor_movement_goal_reset((s_actor_movement_goal *)&actor->goal_type);
		actor->goal_type = 7;
		*(long *)&actor->goal_target = prop_index;
		actor->prop_radius = distance;
		actor->target_object_index = state->vehicle_index != NONE ? state->vehicle_index : node->object_index;
		if (actor->is_flying)
			actor->flight_steering_mode = 0;
	}
	bool result = actor_plan_path(actor_index, 0);
	prop_mark_unreachable(prop_index, actor_index, !result);
	return result;
}
