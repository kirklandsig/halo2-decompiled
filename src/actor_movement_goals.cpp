// @flags /O2 /arch:SSE /Gr
/* ACTOR_MOVEMENT_GOALS.CPP: an actor's movement goal (actor +0x4ac..+0x4e8) */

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

// Fits a cover pose to a firing position, requests a path and returns the pose point, facing and type.
// @retail 0x1f4a20
bool actor_set_cover_pose_goal(s_actor_cover_pose const *entries, long actor_index, s_reference reference, s_actor_cover_marker const *source,
    bool alternate, s_path_node_position *arg_26ef00, vector3f *direction_out,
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
    if (!(reference.unknown2 & 0x8000))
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
        s_dynamic_firing_points_view *record = (s_dynamic_firing_points_view *)(g_ai_dynamic_firing_points->data + (reference.unknown2 & 0x7fff) * sizeof(s_dynamic_firing_points_view));
        if (record->type != 1)
            goto done;
        point3f const *point = &source[reference.unknown0].point;
        path_node_point_from_world(record->point.output_index, point, &origin.point);
        origin.output_index = record->point.output_index;
        if (entries->type != 1 && entries->type != 2 && entries->type != 3)
            goto done;
        type = (signed char)entries->type;
        direction.i = -1.0f * source[reference.unknown0].direction.x;
        direction.j = -1.0f * source[reference.unknown0].direction.y;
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
            if (!path_build_animation_start_transform(path_actor->unknown018, mode, 0x5000049, point, &direction, &matrix))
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
    if (actor->unknown27c.point.output_index == ((s_path_node_position *)target)->output_index)
    {
        s_slot_object_view *unit = object_get(actor->unknown018);
        short animation = *(short *)((byte *)unit + *(short *)((byte *)unit + 0x346) + 0x36);
        if (animation == 6 || animation == 7)
        {
            point3f world;
            point3f position;
            path_point_get_world_position(&origin, &world);
            object_get_world_position(actor->unknown018, &position);
            unit = object_get(actor->unknown018);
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
                destination = actor->unknown27c.point;
        }
    }
    if (actor_set_point_goal(actor_index, &destination, sector, NONE, false))
    {
        actor->unknown4e8 = true;
        result = true;
        *arg_26ef00 = origin;
        *direction_out = direction;
        *type_out = type;
        actor_claim_firing_position(actor_index, reference);
    }
done:
    return result;
}

/* the actor's state at +0x4ac */
struct s_actor_movement_goal
{
	short field_0;
	bool field_2;
	byte field_3;
	real field_4;
	real field_8;
	s_path_node_position field_c;
	long field_1c;
	real field_20;
	real field_24;
	bool field_28;
	bool field_29;
	byte field_2a[0x38 - 0x2a];
	long field_38;
	bool field_3c;
};

inline void actor_movement_goal_reset(s_actor_movement_goal *arg_0)
{
	arg_0->field_0 = 0;
	arg_0->field_2 = false;
	arg_0->field_4 = 0.0f;
	arg_0->field_8 = 0.0f;
	arg_0->field_20 = 0.0f;
	arg_0->field_24 = 0.0f;
	arg_0->field_28 = false;
	arg_0->field_29 = false;
	arg_0->field_38 = NONE;
	arg_0->field_3c = false;
}

// Asks the actor to stop, setting the current position as the goal for certain moving vehicles.
// @retail 0x1f4280
bool __stdcall actor_hold_position(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->unknown270 == 4 && actor->unknown5d0)
	{
		s_path_node_position point;
		point.point = actor->position;
		point.output_index = NONE;
		return actor_set_point_goal(actor_index, &point, NONE, NONE, true);
	}
	actor_claim_firing_position(actor_index, g_firing_position_none);
	if (actor->unknown4ac != 1)
		actor->unknown4ac = 1;
	return actor_plan_path(actor_index, 0);
}

// Sets a destination point and sector and requests a path when the goal changes or needs a retry.
// @retail 0x1f4460
bool actor_set_point_goal(long actor_index, s_path_node_position const *point, long target_index, long unknown, bool unknown2)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->unknown229 && target_index == NONE)
	{
		actor_reset_movement_goal(actor_index);
		result = false;
	}
	else
	{
		actor_claim_firing_position(actor_index, g_firing_position_none);
		if (actor->unknown4ac == 2 && actor->unknown4c8 == target_index &&
			!(path_point_distance_squared(point, &actor->unknown4b8) > 0.1f * 0.1f))
		{
			if (actor->unknown040 && !actor->unknown506)
				result = actor_plan_path(actor_index, 0);
		}
		else
		{
			actor_reset_movement_goal(actor_index);
			actor_movement_goal_reset((s_actor_movement_goal *)&actor->unknown4ac);
			actor->unknown4ac = 2;
			actor->unknown4ae = unknown2;
			actor->unknown4b8 = *point;
			actor->unknown4c8 = target_index;
			actor->unknown4e4 = unknown;
			if (actor->unknown229)
				actor->unknown656 = 0;
			result = actor_plan_path(actor_index, 0);
		}
	}
	return result;
}

// Requests a direct route to a point without a sector and optionally identifies the target vehicle.
// @retail 0x1f45c0
bool actor_set_direct_point_goal(long actor_index, s_path_node_position const *point, long target_index, bool unknown)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	actor_claim_firing_position(actor_index, g_firing_position_none);
	if (actor->unknown4ac == 3 && !(path_point_distance_squared(point, &actor->unknown4b8) > 0.1f * 0.1f))
	{
		if (actor->unknown040 && !actor->unknown506)
			result = actor_plan_path(actor_index, 0);
	}
	else
	{
		actor_reset_movement_goal(actor_index);
		actor_movement_goal_reset((s_actor_movement_goal *)&actor->unknown4ac);
		actor->unknown4ac = 3;
		actor->unknown4ae = unknown;
		actor->unknown4b8 = *point;
		actor->unknown4c8 = NONE;
		actor->unknown4e4 = target_index;
		actor->unknown656 = 0;
		result = actor_plan_path(actor_index, 0);
	}
	return result;
}

// Requests a path to a firing position by reference and reuses supplied path information when available.
// @retail 0x1f46f0
bool __stdcall actor_set_firing_position_goal(long actor_index, short type, s_reference reference, byte *scratch, bool unknown)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	if (actor->unknown4ac == type && *(long *)&actor->unknown4b8 == *(long *)&reference)
	{
		if (actor->unknown040 && !actor->unknown506)
		{
			if (actor->unknown5b4 > 0)
				scratch = NULL;
			result = actor_plan_path(actor_index, (long)scratch);
		}
	}
	else
	{
		actor_reset_movement_goal(actor_index);
		if (scratch)
			memcpy((byte *)actor + 0x5b4, scratch + 0x70, 0x1c);
		actor_movement_goal_reset((s_actor_movement_goal *)&actor->unknown4ac);
		actor->unknown4ac = type;
		*(s_reference *)&actor->unknown4b8 = reference;
		*((byte *)actor + 0x4bc) = false;
		actor->unknown3f1 = false;
		actor->unknown4ae = unknown;
		result = actor_plan_path(actor_index, (long)scratch);
	}
	return result;
}

/* the parts of a unit or vehicle that set how fast its actor can stop */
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

/* how far the actor's unit (or vehicle) travels before it stops, and how far
   it travels while it speeds up to its top speed and stops again */
// @retail 0x1f40b0
void actor_estimate_braking_travel(long actor_index, real *stopping_distance, real *round_trip_distance)
{
	s_actor_view *actor = actor_get(actor_index);
	real maximum_speed = 2.5f;
	real speed = 0.0f;
	real acceleration = 15.0f;
	real deceleration = 24.0f;

	if (actor->unknown26c != NONE)
	{
		if (actor->unknown270 == 3)
		{
			s_stopping_object *vehicle = ((s_stopping_object_header *)g_object_headers->data)[actor->unknown26c & 0xffff].object;
			s_stopping_vehicle_definition *definition = (s_stopping_vehicle_definition *)g_tag_instances[vehicle->definition_index & 0xffff].bytes;

			speed = dot3f(&vehicle->velocity, &vehicle->forward);
			maximum_speed = definition->maximum_speed;
			acceleration = definition->acceleration;
			deceleration = definition->acceleration;
		}
	}
	else if (actor->unknown018 != NONE)
	{
		s_stopping_object *unit = (s_stopping_object *)object_try_get(actor->unknown018, 1);

		if (unit)
		{
			s_stopping_unit_definition *definition = (s_stopping_unit_definition *)g_tag_instances[unit->definition_index & 0xffff].bytes;

			speed = dot3f(&unit->velocity, &unit->forward);
			if (stopping_object_get_movement_type(unit) == 2)
			{
				maximum_speed = definition->maximum_speed;
				acceleration = definition->acceleration;
				deceleration = definition->deceleration;
				if (actor->unknown5d4 && definition->speed_scale > 0.0f)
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


void __stdcall prop_update_path_location(long arg_0);
void prop_mark_unreachable(long arg_0, long arg_1, bool arg_2);

// Requests a path to a prop and resets the goal when the prop changes sector or moves beyond tolerance.
// @retail 0x1f4810
bool __stdcall actor_set_prop_goal(long actor_index, long prop_index, real distance, bool unknown)
{
	s_actor_view *actor = actor_get(actor_index);
	bool reset = false;

	actor_claim_firing_position(actor_index, g_firing_position_none);
	actor->unknown4ae = unknown;
	if (actor->unknown4ac == 7 && *(long *)&actor->unknown4b8 == prop_index && actor->unknown4d0 == distance)
	{
		real separation = 0.0f;
		s_actor_object_observation *state = prop_state_get_from_ref((s_prop_datum *)prop_node_get(prop_index));
		prop_update_path_location(prop_index);
		if (actor->unknown229)
			separation = path_point_world_distance(&((s_actor_moving *)actor)->unknown4ec, (point3f *)state->unknown10);
		else
		{
			((s_actor_moving *)actor)->unknown4ec = ((s_prop_state_view *)state)->unknown48;
			if (actor->unknown510.output_index == state->unknown54 && *(long *)actor->unknown520 == state->unknown44)
			{
				separation = path_point_distance(&actor->unknown510, &((s_prop_state_view *)state)->unknown48);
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
		actor_movement_goal_reset((s_actor_movement_goal *)&actor->unknown4ac);
		actor->unknown4ac = 7;
		*(long *)&actor->unknown4b8 = prop_index;
		actor->unknown4d0 = distance;
		actor->unknown4e4 = state->unknown3c != NONE ? state->unknown3c : node->object_index;
		if (actor->unknown229)
			actor->unknown656 = 0;
	}
	bool result = actor_plan_path(actor_index, 0);
	prop_mark_unreachable(prop_index, actor_index, !result);
	return result;
}
