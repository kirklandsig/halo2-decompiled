// @flags /O2 /arch:SSE /Gr
// Choose where an actor aims its weapon and whether a grenade can reach its target safely.
// An actor is the AI that controls a character or a swarm.
// For a weapon, start at actor_select_target_marker. It picks a marker to aim at, a point with a facing
// direction. The marker can come from the target, its parent or its holder.
// actor_aim_weapon_barrel then finds the firing direction.
// For a grenade, start at actor_is_grenade_target_valid and actor_solve_grenade_trajectory. They test
// a throw while the actor plans it. At release, actor_get_grenade_launch_velocity can track a moving
// target and turn a backward throw sideways on foot. It calls actor_adjust_throw_at_release, which solves
// the arc again from the point of release.
// actor_is_blast_area_safe checks for friends and counts enemies near a proposed impact.

#include "angles.h"
#include "object_kinds.h"
#include <string.h>
#include "object_tag_definitions.h"
#include "actor_datum.h"
#include "base_definitions.h"
#include "model_tag.h"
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
#include "path_node_bindings.h"
#include "weapons.h"
#include "record_pool.h"
#include "projectiles.h"
#include "actor_lifecycle.h"
#include "simulation_entity_create.h"
#include "actor_aim_and_gaze.h"
#include "vector_angle_and_perpendicular.h"
#include "ai_projectile_clearance.h"
#include "view_projection_and_weather.h"
#include "ai_path_locations.h"
#include "actor_firing_patterns.h"
#include "globals.h"

#include "props.h"
#include "vector_magnitudes.h"
#include "vector2f_products.h"
#include "vector2f_normalize.h"
#include "axis_rotation.h"
#include "ai_team_sides.h"
#include "damage.h"
#include "game_allegiances.h"
#include "object_datum.h"
#include "projectile_datum.h"
#include "string_handles.h"
#include "unit_request_ticks.h"
#include "weapon_definition.h"

#define k_grenade_retry_speed_increment 0.01f
#define k_grenade_tracking_height 0.2f
#define k_sideways_rotation_scale 0.5f
#define k_inverse_half_pi 0.63661975f
#define k_marker_retention_bonus 0.3f

CHECK_OFFSET(s_weapon_definition, barrel_count, 0x2d0);
CHECK_OFFSET(s_swarm, creature_count, 0x14);
CHECK_OFFSET(s_actor_object_observation, has_depleted_body, 0x5e);
CHECK_OFFSET(s_object_region_state, damage_level, 2);

// Aim the barrel at the target and return true if the actor has weapon settings and the barrel index is valid.
// A barrel with a projectile reports success even if the solver falls back to the minimum-speed arc.
// Falling shots use a time scale that varies with distance. It asks for a fraction of the flight time
// at minimum speed and can only lower the launch speed. Other shots on foot start at the actor's
// horizontal position and the supplied origin's height.
// @retail 0x1ffbd0
bool actor_aim_weapon_barrel(long actor_index, long weapon_index, short barrel_index,
	point3f const *origin, point3f const *target, bool high_arc, vector3f *direction,
	real *flight_time_out, real *distance_out, real *speed_out, bool *is_linear_out)
{
	long definition_index = moving_object_get(weapon_index)->tag_index;
	// The character settings lookups in this file return untyped pointers into the character's data.
	s_character_weapon_settings *weapon_settings =
		(s_character_weapon_settings *)actor_get_character_weapon_settings(actor_index, definition_index);
	bool result = false;
	if (weapon_settings)
	{
		real time_scale = 0.0f;
		bool use_time_scale = false;
		s_weapon_definition *definition = TAG_GET(s_weapon_definition, definition_index);
		if (barrel_index >= 0 && barrel_index < definition->barrel_count)
		{
			s_weapon_barrel_definition *barrel = &definition->barrels[barrel_index];
			s_actor_view *actor = actor_get(actor_index);
			if (barrel->projectile_definition_index != NONE &&
				TEST_FIELD_BIT(TAG_GET(s_projectile_definition, barrel->projectile_definition_index)->flag_bits.aims_with_gravity) &&
				TAG_GET(s_projectile_definition, barrel->projectile_definition_index)->gravity_scale > 0.0f)
			{
				// The requested time is a fraction of the flight time at minimum speed.
				// A scale of zero leaves the speed alone.
				real distance = distance3d(origin, target);
				real far_scale = 1.0f - (0.0f > weapon_settings->aim_maximum_fraction ? 0.0f :
					weapon_settings->aim_maximum_fraction > 1.0f ? 1.0f : weapon_settings->aim_maximum_fraction);
				real near_scale = 1.0f - (0.0f > weapon_settings->aim_minimum_fraction ? 0.0f :
					weapon_settings->aim_minimum_fraction > 1.0f ? 1.0f : weapon_settings->aim_minimum_fraction);
				if (distance >= weapon_settings->aim_maximum_distance)
					time_scale = far_scale;
				else if (weapon_settings->aim_minimum_distance >= distance)
					time_scale = near_scale;
				else
					time_scale = (distance - weapon_settings->aim_minimum_distance) * (far_scale - near_scale) /
						(weapon_settings->aim_maximum_distance - weapon_settings->aim_minimum_distance) + near_scale;
				use_time_scale = true;
			}
			else if (actor->vehicle_index == NONE)
			{
				point3f adjusted_origin = actor->position;
				adjusted_origin.z = origin->z;
				return weapon_barrel_aim(weapon_index, barrel_index, &adjusted_origin, target, NULL, high_arc,
					direction, flight_time_out, distance_out, speed_out, is_linear_out);
			}
			result = weapon_barrel_aim(weapon_index, barrel_index, origin, target, use_time_scale ? &time_scale : NULL, high_arc,
				direction, flight_time_out, distance_out, speed_out, is_linear_out);
		}
	}
	return result;
}

// Returns the entry for this grenade type in the globals tag, or NULL if the map defines no grenades.
PRIVATE inline s_unit_action_grenade *grenade_type_entry_get(short grenade_type)
{
	s_unit_action_grenade *result;
	if (g_globals_tag->grenade_type_count)
		result = &g_globals_tag->action_grenades[grenade_type];
	else
		result = NULL;
	return result;
}

// Returns the tag index of the projectile that this grenade type throws, or NONE.
PRIVATE inline long grenade_type_projectile_index(s_unit_action_grenade const *grenade)
{
	long definition_index = NONE;
	if (grenade && grenade->projectile_tag_index != NONE)
		definition_index = grenade->projectile_tag_index;
	return definition_index;
}

// Find the direction and speed that throw this type of grenade from origin to target.
// Return true if the solver, projectile_solve_launch_trajectory, finds an arc or aims straight.
// Straight aim succeeds even at zero speed. A fallback arc alone does not count as success.
// If the first attempt fails and the solver gives a positive minimum speed below the requested speed,
// try again just above that minimum. On success, the gravity output is zero unless the projectile has
// aims_with_gravity and a positive gravity_scale. Then it is the projectile's gravity, even if the solver
// aims straight. On failure, the gravity output stays unchanged.
// Requesting velocity requires speed_out.
// @retail 0x1ff200
bool actor_solve_grenade_trajectory(short grenade_type, point3f const *origin, real speed, point3f const *target,
	real const *time_scale, bool high_arc, vector3f *direction, real *speed_out, real *flight_time_out,
	vector3f *velocity, real *gravity)
{
	bool result = false;
	s_unit_action_grenade *grenade = grenade_type_entry_get(grenade_type);
	long definition_index = grenade_type_projectile_index(grenade);
	if (definition_index != NONE)
	{
		real minimum_speed;
		bool linear = false;
		if (projectile_solve_launch_trajectory(definition_index, &speed, origin, target, &minimum_speed, time_scale, NULL,
			high_arc, direction, speed_out, flight_time_out, NULL, &linear) ||
			(minimum_speed > 0.0f && speed > minimum_speed &&
				projectile_solve_launch_trajectory(definition_index, &(minimum_speed += k_grenade_retry_speed_increment),
					origin, target, NULL, time_scale, NULL, high_arc, direction, speed_out, flight_time_out, NULL, &linear)))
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

// Return true if the point is strictly inside grenade range and any supplied prop is a valid enemy.
// A prop represents a known object or swarm. With NONE, only the range test applies.
// The prop must be hostile and the actor's observation must show a living target. Perceived
// and just-lost targets pass. Remembered targets and those being reacquired need a tracking record
// with an unchecked last position. Only a valid prop writes the observed vehicle index.
// @retail 0x1ff6c0
bool actor_is_grenade_target_valid(long actor_index, long prop_ref_index, point3f const *point, long *target_vehicle_index)
{
	/* The order of the sum matches the original's code. */
	struct c_grenade_target_distance
	{
		static inline vector3f *sub(point3f const *start, point3f const *end, vector3f *result)
		{
			result->i = end->x - start->x;
			result->j = end->y - start->y;
			result->k = end->z - start->z;
			return result;
		}
		static inline real root(real squared_distance)
		{
			return (real)sqrt(squared_distance);
		}
		static inline real get(point3f const *start, point3f const *end)
		{
			vector3f delta;
			sub(start, end, &delta);
			return root(delta.j * delta.j + delta.k * delta.k + delta.i * delta.i);
		}
	};
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	s_character_grenade_settings *ranges = (s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);

	if (ranges)
	{
		// Both ends of the grenade range are excluded.
		real distance = c_grenade_target_distance::get(&actor->position, point);

		if (distance > ranges->minimum_distance && ranges->maximum_distance > distance)
		{
			if (prop_ref_index != NONE)
			{
				// prop_node_get returns a narrow view of the prop reference. The calls below take the full record.
				// The lookup stays in this form for inlining.
				s_prop_ref *reference = (s_prop_ref *)prop_node_get(prop_ref_index);
				s_actor_object_observation *observation = prop_observation_get_from_ref(reference);
				// The expanded lookup preserves the original code for the hostility test.
				s_ai_prop *prop = (s_ai_prop *)(g_props->data +
					(reference->prop_index & k_record_pool_index_mask) * sizeof(s_ai_prop));

				// An unchecked position keeps a remembered enemy in play.
				if (prop->is_hostile && !observation->has_depleted_body &&
					((reference->state >= _prop_perceived && reference->state <= _prop_just_lost) ||
						prop_has_unchecked_position(reference)))
				{
					*target_vehicle_index = observation->vehicle_index;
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

// Return true if the search finds no teammate or other nonhostile actor or player inside friendly_radius.
// While AI is active, search nearby groups of actors (clumps). Check players separately as team 1.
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

	// Search the larger radius. The loop then tests each actor against the radius for its side.
	s_actor_point_request request;
	// The radius search initialization stays out of line to match the original's code.
#pragma inline_depth(0)
	actor_radius_iterator_initialize(&request, actor->team, point, _actor_radius_all, radius);
#pragma inline_depth()
	// The full actor record gives the team and swarm index for each nearby actor.
	s_actor_view *other = (s_actor_view *)actor_find_next_nearby(&request);
	while (other)
	{
		if (actor->team != other->team && game_is_team_hostile(actor->team, other->team))
		{
			if (enemy_squared > request.squared_distance)
			{
				// The test of the swarm actor's position stands for the whole swarm.
				long swarm_index = other->swarm_index;
				if (swarm_index != NONE)
					count += swarm_get(swarm_index)->creature_count;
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
		// Check player units separately using the AI player team.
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
				if (actor->team != k_ai_player_team && team_is_enemy(actor->team, k_ai_player_team))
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

// Choose a marker on the target to aim at. Store its name in target_marker and return true.
// The names to try come from the target's model. Player bipeds and targets outside the weapon's
// marker range get no marker.
// A marker named NONE (-1) cannot win. If no marker wins, the actor clears the marker and returns false.
// An empty name (zero) can win and also returns true. It matches the first node and makes the
// caller aim at the torso.
// Markers facing the firing origin score higher. A bonus for the previous name keeps the aim steady.
// The caller sets has_checked_target_marker after either result.
// @retail 0x1ffe00
bool __stdcall actor_select_target_marker(long actor_index, long object_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *object = object_get(object_index);
	s_object_definition *definition = TAG_GET(s_object_definition, object->tag_index);
	bool result = false;
	s_character_weapon_settings *weapon_settings = (s_character_weapon_settings *)actor_get_current_weapon_settings(actor_index);
	real best_score = 0.0f;
	long best_marker = NONE;

	// Skip player bipeds and only inspect targets within the weapon's marker range.
	if (object->type != _object_kind_biped || object->player_index == NONE)
	{
		point3f target_position;
		object_get_world_position(object_index, &target_position);
		if (weapon_settings)
		{
			real x = target_position.x - actor->position.x;
			real y = target_position.y - actor->position.y;
			real z = target_position.z - actor->position.z;
			real range = weapon_settings->target_marker_range;
			real distance_squared = z * z;
			distance_squared += x * x;
			distance_squared += y * y;
			if (distance_squared < range * range)
			{
				long model_index = definition->model_tag_index;
				if (model_index != NONE)
				{
					s_model_tag_view *model = TAG_GET(s_model_tag_view, model_index);
					if (model->target_count > 0)
					{
						point3f origin;
						actor_get_aim_origin(actor_index, &origin);
						for (short i = 0; i < model->target_count; i++)
						{
							s_model_target *entry = &model->targets[i];
							long name = entry->marker_name;
							short region = entry->damage_region_index;

							// Any specified region must exist and be below full damage.
							if (region >= 0)
							{
								// The common record gives the size and offset of the damage regions.
								s_object_common_datum *current = (s_object_common_datum *)object_get(object_index);
								if (region >= (long)(current->region_states_size / sizeof(s_object_region_state)))
									continue;
								// Region states follow the fixed part of the object at a byte offset.
								s_object_region_state *regions =
									(s_object_region_state *)((byte *)current + current->region_states_offset);
								if (regions[region].damage_level == k_full_damage_level)
									continue;
							}

							// The angle to the firing origin must be below both 90 degrees and the model's limit.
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
									if (angle < k_half_pi && angle < entry->maximum_facing_angle)
									{
										// Before the bonus, facing the firing origin scores one and a right angle would
										// score zero.
										real score = 1.0f - angle * k_inverse_half_pi;
										if (name == actor->target_marker)
											score += k_marker_retention_bonus;
										if (score > best_score)
										{
											best_score = score;
											best_marker = name;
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

	// Clear the previous marker if none qualified.
	if (best_marker != NONE)
	{
		actor->target_marker = best_marker;
		result = true;
	}
	else
		actor->target_marker = _string_id_none;
	return result;
}

// Recompute the throw at release, from origin to the planned destination.
// Return true if adopted, otherwise keep the prepared throw. That is the throw_direction and
// throw_speed that actor_prepare_grenade_throw saved.
// Ballistic arcs use the prepared speed. The horizontal direction must make an angle
// under 30 degrees with the actor's full forward vector. Check the first 90% of flight.
// Ignore the target vehicle or, when riding, all vehicles. Check friendly bipeds separately.
// @retail 0x1ff010
bool __stdcall actor_adjust_throw_at_release(long actor_index, point3f const *origin)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	s_character_grenade_settings *settings = (s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);
	// The actor keeps the prepared throw if the settings are gone or the new trajectory fails.
	if (!settings)
		goto done;
	{
		point3f target_point;
		path_point_get_world_position(&actor->planned_destination, &target_point);
		s_unit_action_grenade *grenade = grenade_type_entry_get(settings->grenade_type);
		long definition_index = grenade_type_projectile_index(grenade);
		vector3f direction;
		real speed;
		real flight_time;
		bool is_linear;
		if (projectile_solve_launch_trajectory(definition_index, NULL, origin, &target_point, NULL, NULL,
			&actor->throw_speed, actor->uses_high_throw_arc,
			&direction, &speed, &flight_time, NULL, &is_linear))
		{
			// Only the throw's horizontal direction is normalized here. A flying actor can face up or down.
			point2f planar_direction = direction.xy;
			point2f *planar_direction_pointer = &planar_direction;
			vector3f *actor_forward_pointer = &actor->forward;
			if (normalize2d(&planar_direction) > 0.0f &&
				planar_direction_pointer->x * actor_forward_pointer->i +
				actor_forward_pointer->j * planar_direction_pointer->y > k_cosine_30_degrees)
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

/* The cosine of a quarter turn. It is a named constant to match the original's code. */
static real const k_quarter_turn_cosine = 0.0f;

/* Write the grenade's launch velocity and return the target object's index.
   Lost and remembered targets still count. Return NONE if there is no target reference
   or the actor has not noticed the prop.
   Tracking tries to aim slightly above the prop's path point. On foot, a backward throw turns sideways
   at the same horizontal speed if both horizontal directions can be normalized. Otherwise the
   throw keeps its direction. Normalization cancels the rotation's scale factor. */
// @retail 0x1ff360
long actor_get_grenade_launch_velocity(long actor_index, point3f const *release_origin, vector3f *velocity)
{
	s_actor_view *actor = actor_get(actor_index);
	long object_index = NONE;
	long prop_ref_index = actor->grenade_target_prop_ref_index;
	if (prop_ref_index != NONE)
	{
		// The lookup stays in this form for inlining. The observation needs the full reference.
		s_prop_ref *reference = (s_prop_ref *)prop_node_get(prop_ref_index);
		short perception_state = reference->state;
		if (perception_state >= _prop_perceived)
			object_index = reference->object_index;
		if (perception_state > _prop_unnoticed && actor->tracks_target)
		{
			s_actor_object_observation *observation = prop_observation_get_from_ref(reference);
			prop_update_path_location(prop_ref_index);
			s_path_node_position point = observation->path_position;
			point.point.z += k_grenade_tracking_height;
			actor_try_set_grenade_target(&point, actor_index);
		}
	}

	// A rejected target update leaves the old destination. A failed adjustment leaves the prepared throw.
	actor_adjust_throw_at_release(actor_index, release_origin);
	vector3f direction = actor->throw_direction;
	if (actor->vehicle_index == NONE)
	{
		// Test and turn only the horizontal components. Keep the vertical speed.
		vector2f horizontal;
		memcpy(&horizontal, &direction, sizeof(horizontal));
		real magnitude = planar_normalize(&horizontal);
		// The two products take vectors, while forward.xy is a point2f.
		if (magnitude > 0.0f && dot_product2d((vector2f const *)&actor->forward.xy, &horizontal) < 0.0f)
		{
			vector3f turned = actor->forward;
			bool left = cross_product2d((vector2f const *)&actor->forward.xy, &horizontal) > 0.0f;
			real sine = (left ? 1 : -1) * k_sideways_rotation_scale;
			vector3d_rotate_about_axis(&turned, g_real_math_up3d, sine, k_quarter_turn_cosine);
			if (normalize2d(&turned.xy) > 0.0f)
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
