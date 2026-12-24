// @flags /O2 /arch:SSE /Gr
/* How an actor aims at its targets: the direction of a weapon's barrel, the choice of a marker on the
   target, and the trajectory, the safety and the release of a grenade throw. */

#include <string.h>
#include "base_definitions.h"
#include "squads.h"
#include "player_queries.h"
#include "slot_handler.h"
#include "real_math_types.h"
#include "actor_path_movement.h"
#include "ai_object_iterators.h"
#include "object_markers.h"
#include "effects.h"

void *actor_get_current_grenade_settings(long actor_index);
void *actor_get_character_weapon_settings(long actor_index, long key);
bool prop_has_unchecked_position(s_prop_datum *datum);

bool weapon_barrel_aim(long weapon_index, short barrel_index, point3f const *origin, point3f const *target,
	real const *unknown3, bool unknown5, vector3f *direction, real *time, real *distance, real *speed_out, bool *linear);

struct s_weapon_aim_ranges
{
	byte unknown00[0x38];
	real minimum_distance;
	real maximum_distance;
	real minimum_fraction;
	real maximum_fraction;
};

/* a weapon barrel definition (0xec bytes), as the aiming code reads it */
struct s_barrel_aim_view
{
	byte unknown00[0x90];
	long projectile_index;
	byte unknown94[0xec - 0x94];
};

/* a projectile definition, as the aiming code reads it */
struct s_projectile_aim_view
{
	byte unknown00[0xbc];
	dword flag0 : 1;
	dword uses_gravity : 1;
	dword unknownbc : 30;
	byte unknownc0[0x164 - 0xc0];
	real gravity_scale;
};

/* Aims a barrel of a weapon at the target for the actor, and fails if its character has no settings for the
   weapon. For a projectile that falls, the trajectory gets a fraction that the character's two limits give
   by distance. In all other cases an actor on foot aims from its own position at the height of the origin.
   flag asks for the high arc; unknown0 to unknown3 receive the time, the distance, the speed and whether
   the path is straight. */
// @retail 0x1ffbd0
bool actor_aim_weapon_barrel(long actor_index, long weapon_index, short barrel_index,
	point3f const *origin, point3f const *target, bool flag, vector3f *direction,
	void *unknown0, void *unknown1, void *unknown2, void *unknown3)
{
	long definition_index = moving_object_get(weapon_index)->tag_index;
	s_weapon_aim_ranges *ranges = (s_weapon_aim_ranges *)actor_get_character_weapon_settings(actor_index, definition_index);
	bool result = false;
	if (ranges)
	{
		real fraction = 0.0f;
		bool use_fraction = false;
		byte *definition = g_tag_instances[definition_index & 0xffff].bytes;
		if (barrel_index >= 0 && barrel_index < *(long *)(definition + 0x2d0))
		{
			s_barrel_aim_view *barrel = &(*(s_barrel_aim_view **)(definition + 0x2d4))[barrel_index];
			s_actor_view *actor = actor_get(actor_index);
			if (barrel->projectile_index != NONE &&
				TEST_FIELD_BIT(TAG_GET(s_projectile_aim_view, barrel->projectile_index)->uses_gravity) &&
				TAG_GET(s_projectile_aim_view, barrel->projectile_index)->gravity_scale > 0.0f)
			{
				real distance = distance3d(origin, target);
				real upper = 1.0f - (0.0f > ranges->maximum_fraction ? 0.0f : ranges->maximum_fraction > 1.0f ? 1.0f : ranges->maximum_fraction);
				real lower = 1.0f - (0.0f > ranges->minimum_fraction ? 0.0f : ranges->minimum_fraction > 1.0f ? 1.0f : ranges->minimum_fraction);
				if (distance >= ranges->maximum_distance)
					fraction = upper;
				else if (ranges->minimum_distance >= distance)
					fraction = lower;
				else
					fraction = (distance - ranges->minimum_distance) * (upper - lower) /
						(ranges->maximum_distance - ranges->minimum_distance) + lower;
				use_fraction = true;
			}
			else if (actor->vehicle_index == NONE)
			{
				point3f adjusted_origin = actor->position;
				adjusted_origin.z = origin->z;
				return weapon_barrel_aim(weapon_index, barrel_index, &adjusted_origin, target, NULL, flag,
					direction, (real *)unknown0, (real *)unknown1, (real *)unknown2, (bool *)unknown3);
			}
			result = weapon_barrel_aim(weapon_index, barrel_index, origin, target, use_fraction ? &fraction : NULL, flag,
				direction, (real *)unknown0, (real *)unknown1, (real *)unknown2, (bool *)unknown3);
		}
	}
	return result;
}

real projectile_get_gravity(long definition_index);
bool projectile_solve_launch_trajectory(long definition_index, real const *speed_override, point3f const *origin, point3f const *target,
	real *unknown2, real const *unknown3, real const *unknown4, bool unknown5, vector3f *direction, real *speed_out,
	real *time, real *distance, bool *linear);

/* the grenade types in the globals, each with its projectile */
struct s_projectile_choice
{
	byte unknown00[0x28];
	long definition_index;
};

struct s_projectile_choices
{
	byte unknown00[0x100];
	long count;
	s_projectile_choice *choices;
};

PRIVATE inline s_projectile_choice *projectile_choice_get(short type)
{
	s_projectile_choice *result;
	if (((s_projectile_choices *)g_globals_tag)->count)
		result = &((s_projectile_choices *)g_globals_tag)->choices[type];
	else
		result = NULL;
	return result;
}

/* the choice's definition, or NONE without a choice */
PRIVATE inline long projectile_choice_definition(s_projectile_choice const *choice)
{
	long definition_index = NONE;
	if (choice && choice->definition_index != NONE)
		definition_index = choice->definition_index;
	return definition_index;
}

/* Finds the direction and speed with which a grenade of the type reaches the target. If the given speed
   does not work but the solver names a lower one, a second try uses a speed just above that. velocity and
   gravity are optional outputs; the gravity is zero for a projectile that flies straight. */
// @retail 0x1ff200
bool actor_solve_grenade_trajectory(short type, point3f const *origin, real speed, point3f const *target,
	real const *limit, bool alternate, vector3f *direction, real *speed_out, real *time,
	vector3f *velocity, real *gravity)
{
	bool result = false;
	s_projectile_choice *choice = projectile_choice_get(type);
	long definition_index = projectile_choice_definition(choice);
	if (definition_index != NONE)
	{
		real adjusted_speed;
		bool linear = false;
		if (projectile_solve_launch_trajectory(definition_index, &speed, origin, target, &adjusted_speed, limit, NULL,
			alternate, direction, speed_out, time, NULL, &linear) ||
			(adjusted_speed > 0.0f && speed > adjusted_speed &&
			projectile_solve_launch_trajectory(definition_index, &(adjusted_speed += 0.01f), origin, target, NULL, limit, NULL,
			alternate, direction, speed_out, time, NULL, &linear)))
		{
			result = true;
			if (velocity)
			{
				real scale = *speed_out;
				velocity->i = direction->i * scale;
				velocity->j = direction->j * scale;
				velocity->k = direction->k * scale;
			}
			if (gravity)
				*gravity = linear ? 0.0f : projectile_get_gravity(definition_index);
		}
	}
	return result;
}

/* the throwing distances in the character's grenade settings */
struct s_character_variant_ranges
{
	byte unknown00[0x18];
	real minimum_distance;
	real maximum_distance;
};

/* the part of a prop's state that the test of a grenade target reads */
struct s_grenade_target_state
{
	byte unknown00[0x3c];
	long vehicle_index;
	byte unknown40[0x5e - 0x40];
	bool has_depleted_body;
};

/* the elements of g_props (0xc4 bytes) */
struct s_grenade_target_prop
{
	byte unknown00[0x23];
	bool is_hostile;
	byte unknown24[0xc4 - 0x24];
};

/* Checks whether the point lies within the character's throwing distances. If a prop is given, it also has
   to be a living enemy that the actor perceives or whose last known position it has not checked; target
   then receives the vehicle the enemy is in. */
// @retail 0x1ff6c0
bool actor_is_grenade_target_valid(long actor_index, long prop_index, point3f const *point, long *target)
{
	/* The order of the sum matches the original's code. */
	struct c_grenade_target_distance
	{
		static inline vector3f *sub(point3f const *a, point3f const *b, vector3f *result)
		{
			result->i = b->x - a->x;
			result->j = b->y - a->y;
			result->k = b->z - a->z;
			return result;
		}
		static inline real root(real x)
		{
			return (real)sqrt(x);
		}
		static inline real get(point3f const *a, point3f const *b)
		{
			vector3f v;
			sub(a, b, &v);
			return root(v.j*v.j + v.k*v.k + v.i*v.i);
		}
	};
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	s_character_variant_ranges *ranges = (s_character_variant_ranges *)actor_get_current_grenade_settings(actor_index);

	if (ranges)
	{
		real distance = c_grenade_target_distance::get(&actor->position, point);

		if (distance > ranges->minimum_distance && ranges->maximum_distance > distance)
		{
			if (prop_index != NONE)
			{
				s_prop_node_view *node = prop_node_get(prop_index);
				s_grenade_target_state *state = (s_grenade_target_state *)prop_state_get_from_ref((s_prop_datum *)node);
				s_grenade_target_prop *element = (s_grenade_target_prop *)(g_props->data + (node->prop_index & 0xffff) * sizeof(s_grenade_target_prop));

				if (element->is_hostile && !state->has_depleted_body &&
					((node->state >= 1 && node->state <= 2) || prop_has_unchecked_position((s_prop_datum *)node)))
				{
					*target = state->vehicle_index;
					result = true;
				}
			}
			else
			{
				result = true;
			}
		}
	}
	return result;
}

/* the state of the iterator over the actors near a point */
struct s_actor_point_request
{
	byte field_0[0x14];
	s_record_pool *pool;
	long iterator_index;
	long datum_index;
	long group_index;
	long actor_index;
	long next_actor_index;
	short type;
	short mode;
	real radius;
	real radius_squared;
	long index;
	point3f point;
	long result_index;
	real squared_distance;
};

void actor_radius_iterator_initialize(s_actor_point_request *request, short mode, point3f const *point, short type, real radius);
s_actor_moving *actor_find_next_nearby(s_actor_point_request *request);

// Checks that no ally and no friendly player is within friendly_radius of the point. count_out, if given,
// receives the enemies within enemy_radius, each creature of a swarm counted; the count is incomplete if
// the result is false.
// @retail 0x1ff7d0
bool actor_is_blast_area_safe(long actor_index, point3f const *point, real enemy_radius, real friendly_radius, short *count_out)
{
	s_actor_view *actor = actor_get(actor_index);
	real radius = enemy_radius > friendly_radius ? enemy_radius : friendly_radius;
	real enemy_squared = enemy_radius * enemy_radius;
	real friendly_squared = friendly_radius * friendly_radius;
	bool result = true;
	short count = 0;
	s_actor_point_request request;
#pragma inline_depth(0)
	actor_radius_iterator_initialize(&request, actor->team, point, 2, radius);
#pragma inline_depth()
	s_actor_view *other = (s_actor_view *)actor_find_next_nearby(&request);
	while (other)
	{
		if (actor->team != other->team && game_is_team_hostile(actor->team, other->team))
		{
			if (enemy_squared > request.squared_distance)
			{
				long perception_index = ((s_actor_datum *)other)->perception_index;
				if (perception_index != NONE)
					count += *(short *)((byte *)perception_get(perception_index) + 0x14);
				else
					count++;
			}
		}
		else if (friendly_squared > request.squared_distance)
		{
			result = false;
			break;
		}
		other = (s_actor_view *)actor_find_next_nearby(&request);
	}
	if (result)
	{
		s_record_pool_iterator player_cursor;
		player_cursor.data = g_player_records;
		player_cursor.index = NONE;
		player_cursor.datum_index = NONE;
		s_player_datum *player;
		while ((player = (s_player_datum *)data_iterator_next_inlined(&player_cursor)) != NULL)
		{
			long object_index = player->unit_index;
			if (object_index != NONE)
			{
				s_slot_object_view *object = object_get(object_index);
				vector3f delta;
				vector3d_from_points3d(point, &object->bounds_center, &delta);
				real distance_i = delta.i;
				real distance_j = delta.j;
				real distance_k = delta.k;
				real squared_distance = distance_k * distance_k + distance_j * distance_j + distance_i * distance_i;
				if (actor->team != 1 && team_is_enemy(actor->team, 1))
				{
					if (enemy_squared > squared_distance)
						count++;
				}
				else if (friendly_squared > squared_distance)
				{
					result = false;
					break;
				}
			}
		}
	}
	if (count_out)
		*count_out = count;
	return result;
}

long actor_find_active_weapon(long actor_index);
void *actor_get_current_weapon_settings(long actor_index);
point3f *object_get_world_position(long object_index, point3f *result);
void actor_get_aim_origin(long actor_index, point3f *position);
real vector3f_normalize_get_length(vector3f *v);
real vector3f_angle_between(vector3f const *a, vector3f const *b);

/* The state of one region of an object. The object holds the size of the list at +0x120 and its offset at
   +0x122. A region with damage level 0xff is gone. */
struct s_target_marker_region
{
    byte unknown00[2];
    byte damage_level;
    byte unknown03[5];
};

// Chooses the marker of a target that the actor aims at, from the list in the target's model. The target
// must be within the range of the weapon settings and must not be a player on foot. A marker counts if its
// region is intact and it faces the actor within its own angle, at most 90 degrees; the most direct one
// wins, and the previous choice gets a bonus of 0.3. Saves the marker's name, or 0, in the actor.
// @retail 0x1ffe00
bool __stdcall actor_select_target_marker(long actor_index, long object_index)
{
    s_actor_view *actor = actor_get(actor_index);
    s_slot_object_view *object = object_get(object_index);
    byte *definition = g_tag_instances[object->tag_index & 0xffff].bytes;
    bool result = false;
    byte *weapon_settings = (byte *)actor_get_current_weapon_settings(actor_index);
    real best_score = 0.0f;
    long best = NONE;
    if (object->type != 0 || object->player_index == NONE)
    {
        point3f center;
        object_get_world_position(object_index, &center);
        if (weapon_settings)
        {
            real x = center.x - actor->position.x;
            real y = center.y - actor->position.y;
            real z = center.z - actor->position.z;
            real range = *(real *)(weapon_settings + 0x20);
            real distance_squared = z * z;
            distance_squared += x * x;
            distance_squared += y * y;
            if (distance_squared < range * range)
            {
                long model_index = *(long *)(definition + 0x38);
                if (model_index != NONE)
                {
                    byte *model = g_tag_instances[model_index & 0xffff].bytes;
                    if (*(long *)(model + 0x68) > 0)
                    {
                        point3f origin;
                        actor_get_aim_origin(actor_index, &origin);
                        for (short i = 0; i < *(long *)(model + 0x68); i++)
                        {
                            byte *entry = *(byte **)(model + 0x6c) + i * 0x1c;
                            long name = *(long *)entry;
                            short region = *(short *)(entry + 0xc);
                            if (region >= 0)
                            {
                                byte *current = (byte *)object_get(object_index);
                                if (region >= (long)(*(short *)(current + 0x120) / sizeof(s_target_marker_region)))
                                    continue;
                                s_target_marker_region *regions = (s_target_marker_region *)(current + *(short *)(current + 0x122));
                                if (regions[region].damage_level == 0xff)
                                    continue;
                            }
                            s_object_marker marker;
                            if (object_find_markers(object_index, name, &marker, 1, false))
                            {
                                vector3f direction;
                                direction.i = origin.x - marker.matrix.position.x;
                                direction.j = origin.y - marker.matrix.position.y;
                                direction.k = origin.z - marker.matrix.position.z;
                                if (vector3f_normalize_get_length(&direction) != 0.0f)
                                {
                                    real angle = vector3f_angle_between(&marker.matrix.forward, &direction);
                                    if (angle < 1.5707963705062866f && angle < *(real *)(entry + 8))
                                    {
                                        real score = 1.0f - angle * 0.6366197466850281f;
                                        if (name == *(long *)((byte *)actor + 0x33c))
                                            score += 0.3f;
                                        if (score > best_score)
                                        {
                                            best_score = score;
                                            best = name;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    if (best != NONE)
    {
        *(long *)((byte *)actor + 0x33c) = best;
        result = true;
    }
    else
        *(long *)((byte *)actor + 0x33c) = 0;
    return result;
}

bool ai_projectile_path_is_clear(long actor_index, point3f const *origin, vector3f const *velocity,
    real flight_time, real gravity, long ignored_object_index, bool is_in_vehicle);
real normalize2d(point2f *v);

// Aims a prepared grenade throw again from the point where the grenade leaves the hand. The new direction
// and speed replace the prepared ones only if the actor faces within 30 degrees of the direction and the
// path is clear.
// @retail 0x1ff010
bool __stdcall actor_adjust_throw_at_release(long actor_index, point3f const *origin)
{
    bool result = false;
    s_actor_view *actor = actor_get(actor_index);
    byte *settings = (byte *)actor_get_current_grenade_settings(actor_index);
    /* An actor without grenade settings keeps the prepared throw. */
    if (!settings)
        goto done;
    {
        point3f target_point;
        path_point_get_world_position((s_path_node_position const *)((byte *)actor + 0x7d0), &target_point);
        s_projectile_choice *choice = projectile_choice_get(*(short *)(settings + 4));
        long definition_index = projectile_choice_definition(choice);
        vector3f direction;
        real speed;
        real flight_time;
        bool is_linear;
        if (projectile_solve_launch_trajectory(definition_index, NULL, origin, &target_point, NULL, NULL,
            (real const *)((byte *)actor + 0x7f4), *(bool *)((byte *)actor + 0x7c6),
            &direction, &speed, &flight_time, NULL, &is_linear))
        {
            point2f planar_direction = *(point2f *)&direction;
            point2f *local_13_ptr = &planar_direction;
            vector3f *unknown290_ptr = &actor->forward;
            if (normalize2d(&planar_direction) > 0.0f &&
                local_13_ptr->x * unknown290_ptr->i + unknown290_ptr->j * local_13_ptr->y > 0.8660253882408142f)
            {
                vector3f velocity;
                velocity.i = direction.i * speed;
                velocity.j = direction.j * speed;
                velocity.k = direction.k * speed;
                real gravity;
                if (is_linear)
                    gravity = 0.0f;
                else
                    gravity = projectile_get_gravity(definition_index);
                if (ai_projectile_path_is_clear(actor_index, origin, &velocity, flight_time, gravity,
                    *(long *)((byte *)actor + 0x7e4), actor->vehicle_index != NONE))
                {
                    *(vector3f *)((byte *)actor + 0x7e8) = direction;
                    *(real *)((byte *)actor + 0x7f4) = speed;
                    result = true;
                }
            }
        }
    }
done:
    return result;
}

#include "props.h"
#include "vector_magnitudes.h"
#include "vector2f_products.h"
#include "vector2f_normalize.h"
#include "axis_rotation.h"

void __stdcall prop_update_path_location(long prop_index);
bool actor_try_set_grenade_target(s_path_node_position const *target, long actor_index);
extern vector3f *g_real_math_up3d;
/* The cosine of a quarter turn. It is a named constant to match the original's code. */
static real const k_quarter_turn_cosine = 0.0f;

/* Gives the velocity with which the actor's prepared grenade leaves the hand, and returns the object it is
   thrown at if the actor has noticed it, else NONE. target is the point of release, despite its name. A
   throw that tracks its prop first moves its goal to 0.2 above the prop's path position. An actor on foot
   that faces more than 90 degrees away from the throw cannot throw behind itself: the grenade leaves a
   quarter turn to the side of its facing, at the same horizontal speed. The sine of that turn is 0.5, but
   the result is normalized. */
// @retail 0x1ff360
long actor_get_grenade_launch_velocity(long actor_index, point3f const *target, vector3f *velocity)
{
	s_actor_view *actor = actor_get(actor_index);
	long object_index = NONE;
	long prop_index = *(long *)((byte *)actor + 0x7e0);
	if (prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(prop_index);
		short count = node->state;
		if (count >= 1)
			object_index = node->object_index;
		if (count > 0 && *(bool *)((byte *)actor + 0x7cc))
		{
			s_actor_object_observation *state = prop_state_get_from_ref((s_prop_datum *)node);
			prop_update_path_location(prop_index);
			s_path_node_position point = *(s_path_node_position const *)&state->path_point;
			point.point.z += 0.2f;
			actor_try_set_grenade_target(&point, actor_index);
		}
	}
	actor_adjust_throw_at_release(actor_index, target);
	vector3f direction = *(vector3f *)((byte *)actor + 0x7e8);
	if (actor->vehicle_index == NONE)
	{
		vector2f horizontal;
		memcpy(&horizontal, &direction, sizeof(horizontal));
		real magnitude = planar_normalize(&horizontal);
		if (magnitude > 0.0f && dot_product2d((vector2f const *)&actor->forward, &horizontal) < 0.0f)
		{
			vector3f turned = actor->forward;
			bool left = cross_product2d((vector2f const *)&actor->forward, &horizontal) > 0.0f;
			real sine = (left ? 1 : -1) * 0.5f;
			vector3d_rotate_about_axis(&turned, g_real_math_up3d, sine, k_quarter_turn_cosine);
			if (normalize2d((point2f *)&turned) > 0.0f)
			{
				turned.i *= magnitude;
				turned.j *= magnitude;
			}
			else
			{
				turned.i = direction.i;
				turned.j = direction.j;
			}
			turned.k = direction.k;
			direction = turned;
		}
	}
	real speed = *(real *)((byte *)actor + 0x7f4);
	velocity->i = speed * direction.i;
	velocity->j = speed * direction.j;
	velocity->k = speed * direction.k;
	return object_index;
}
