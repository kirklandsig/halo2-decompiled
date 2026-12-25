// @flags /O2 /arch:SSE /Gr
/* How an actor aims at its targets: the direction of a weapon's barrel, the choice of a marker on the
   target, and the trajectory, the safety and the release of a grenade throw. */

#include "angles.h"
#include "object_kinds.h"
#include <string.h>
#include "object_tag_definitions.h"
#include "actor_datum.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "squads.h"
#include "player_queries.h"
#include "slot_handler.h"
#include "real_math_types.h"
#include "actor_path_movement.h"
#include "ai_object_iterators.h"
#include "object_markers.h"
#include "effects.h"

#include "actor_targeting.h"
#include "character_tag_accessors.h"
#include "actor_props.h"
#include "vocalization_selection.h"
#include "weapons.h"
#include "record_pool.h"
#include "projectiles.h"
#include "actor_lifecycle.h"
#include "actor_unit_management.h"
#include "simulation_entity_create.h"
#include "character_animation_tracking.h"
#include "render_light_setup.h"
#include "vector_angle_and_perpendicular.h"
#include "ai_projectile_clearance.h"
#include "view_projection_and_weather.h"
#include "ai_path_locations.h"
#include "actor_firing_patterns.h"
#include "globals.h"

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

/* Requires character weapon settings. For falling shots, the time scale is one minus the fraction
   interpolated by distance. Otherwise actors on foot aim from their position at the origin's height.
   The high arc uses the longer flight time. */
// @retail 0x1ffbd0
bool actor_aim_weapon_barrel(long actor_index, long weapon_index, short barrel_index,
	point3f const *origin, point3f const *target, bool high_arc, vector3f *direction,
	void *flight_time_out, void *distance_out, void *speed_out, void *is_linear_out)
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
				return weapon_barrel_aim(weapon_index, barrel_index, &adjusted_origin, target, NULL, high_arc,
					direction, (real *)flight_time_out, (real *)distance_out, (real *)speed_out, (bool *)is_linear_out);
			}
			result = weapon_barrel_aim(weapon_index, barrel_index, origin, target, use_fraction ? &fraction : NULL, high_arc,
				direction, (real *)flight_time_out, (real *)distance_out, (real *)speed_out, (bool *)is_linear_out);
		}
	}
	return result;
}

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
bool actor_is_grenade_target_valid(long actor_index, long prop_ref_index, point3f const *point, long *target)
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
	s_character_grenade_settings *ranges = (s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);

	if (ranges)
	{
		real distance = c_grenade_target_distance::get(&actor->position, point);

		if (distance > ranges->minimum_distance && ranges->maximum_distance > distance)
		{
			if (prop_ref_index != NONE)
			{
				s_prop_node_view *node = prop_node_get(prop_ref_index);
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

// Rejects a nonhostile actor or player inside friendly_radius. All players count as team 1 here.
// count_out optionally receives the enemy count inside enemy_radius, including the whole swarm for
// each nearby swarm actor. The count can be incomplete on failure.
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
				long swarm_index = other->swarm_index;
				if (swarm_index != NONE)
					count += *(short *)((byte *)swarm_get(swarm_index) + 0x14);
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

/* The state of one region of an object. The object holds the size of the list at +0x120 and its offset at
   +0x122. A region with damage level 0xff is gone. */
struct s_target_marker_region
{
    byte unknown00[2];
    byte damage_level;
    byte unknown03[5];
};

// Skips player bipeds and targets outside weapon range. A model marker must face the actor at less
// than both its angle limit and 90 degrees. Missing or destroyed regions disqualify their markers.
// The score falls with angle. The previous name gets a 0.3 bonus. Saves the name or 0 on failure.
// @retail 0x1ffe00
bool __stdcall actor_select_target_marker(long actor_index, long object_index)
{
    s_actor_view *actor = actor_get(actor_index);
    s_slot_object_view *object = object_get(object_index);
    s_object_definition *definition = (s_object_definition *)g_tag_instances[object->tag_index & 0xffff].bytes;
    bool result = false;
    s_character_weapon_settings *weapon_settings = (s_character_weapon_settings *)actor_get_current_weapon_settings(actor_index);
    real best_score = 0.0f;
    long best = NONE;
    if (object->type != _object_kind_biped || object->player_index == NONE)
    {
        point3f center;
        object_get_world_position(object_index, &center);
        if (weapon_settings)
        {
            real x = center.x - actor->position.x;
            real y = center.y - actor->position.y;
            real z = center.z - actor->position.z;
            real range = weapon_settings->target_marker_range;
            real distance_squared = z * z;
            distance_squared += x * x;
            distance_squared += y * y;
            if (distance_squared < range * range)
            {
                long model_index = definition->model_tag_index;
                if (model_index != NONE)
                {
                    s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes;
                    if (model->target_count > 0)
                    {
                        point3f origin;
                        actor_get_aim_origin(actor_index, &origin);
                        for (short i = 0; i < model->target_count; i++)
                        {
                            s_model_target *entry = &model->targets[i];
                            long name = entry->marker_name;
                            short region = entry->damage_region_index;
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
                                    if (angle < k_half_pi && angle < entry->maximum_angle)
                                    {
                                        real score = 1.0f - angle * 0.6366197466850281f;
                                        if (name == actor->target_marker)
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
        actor->target_marker = best;
        result = true;
    }
    else
        actor->target_marker = 0;
    return result;
}

// Recomputes the throw from the release point. Replaces the prepared direction and speed only if
// the horizontal direction is within 30 degrees of the actor's facing and the path is clear.
// @retail 0x1ff010
bool __stdcall actor_adjust_throw_at_release(long actor_index, point3f const *origin)
{
    bool result = false;
    s_actor_view *actor = actor_get(actor_index);
    s_character_grenade_settings *settings = (s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);
    /* An actor without grenade settings keeps the prepared throw. */
    if (!settings)
        goto done;
    {
        point3f target_point;
        path_point_get_world_position((s_path_node_position const *)((byte *)actor + 0x7d0), &target_point);
        s_projectile_choice *choice = projectile_choice_get(settings->grenade_type);
        long definition_index = projectile_choice_definition(choice);
        vector3f direction;
        real speed;
        real flight_time;
        bool is_linear;
        if (projectile_solve_launch_trajectory(definition_index, NULL, origin, &target_point, NULL, NULL,
            (real const *)((byte *)actor + 0x7f4), actor->uses_alternate_throw_arc,
            &direction, &speed, &flight_time, NULL, &is_linear))
        {
            point2f planar_direction = *(point2f *)&direction;
            point2f *planar_direction_pointer = &planar_direction;
            vector3f *actor_forward_pointer = &actor->forward;
            if (normalize2d(&planar_direction) > 0.0f &&
                planar_direction_pointer->x * actor_forward_pointer->i + actor_forward_pointer->j * planar_direction_pointer->y > 0.8660253882408142f)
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
                    actor->grenade_target_vehicle_index, actor->vehicle_index != NONE))
                {
                    actor->throw_direction = direction;
                    actor->throw_speed = speed;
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

/* The cosine of a quarter turn. It is a named constant to match the original's code. */
static real const k_quarter_turn_cosine = 0.0f;

/* Returns the noticed object's index or NONE and writes launch velocity.
   A tracking throw tries to aim 0.2 units above the prop's path point. On foot, a backward throw turns
   sideways without losing horizontal speed. Normalization cancels the rotation's 0.5 scale factor. */
// @retail 0x1ff360
long actor_get_grenade_launch_velocity(long actor_index, point3f const *release_origin, vector3f *velocity)
{
	s_actor_view *actor = actor_get(actor_index);
	long object_index = NONE;
	long prop_ref_index = actor->grenade_target_prop_ref_index;
	if (prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(prop_ref_index);
		short perception_state = node->state;
		if (perception_state >= 1)
			object_index = node->object_index;
		if (perception_state > 0 && actor->tracks_target)
		{
			s_actor_object_observation *state = prop_state_get_from_ref((s_prop_datum *)node);
			prop_update_path_location(prop_ref_index);
			s_path_node_position point = *(s_path_node_position const *)&state->path_point;
			point.point.z += 0.2f;
			actor_try_set_grenade_target(&point, actor_index);
		}
	}
	actor_adjust_throw_at_release(actor_index, release_origin);
	vector3f direction = actor->throw_direction;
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
	real speed = actor->throw_speed;
	velocity->i = speed * direction.i;
	velocity->j = speed * direction.j;
	velocity->k = speed * direction.k;
	return object_index;
}
