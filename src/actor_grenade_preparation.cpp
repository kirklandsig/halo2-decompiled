// @flags /O2 /arch:SSE /Gr
/* Plans grenade throws and checks whether a grenade or weapon shot could hurt a friend.
   Start at actor_plan_grenade_throw to see what makes a throw safe and possible.
   A clear trajectory gives the actor one second to attempt the throw. Each successful
   recheck renews that time before actor_update_weapon_fire requests the throw.
   A prop reference identifies an object or swarm known to the actor. */

#include "base_definitions.h"
#include "actor_datum.h"
#include "slot_handler.h"
#include "real_math_types.h"
#include "actor_grenade_preparation.h"
#include "character_tag_accessors.h"
#include "actor_targeting.h"
#include "ai_projectile_clearance.h"
#include "path_node_bindings.h"
#include "animation_state.h"
#include "animation_node_decoders.h"
#include "record_pool_slot.h"
#include "simulation_entity_create.h"
#include "ai_team_sides.h"
#include "player_datum.h"
#include "object_datum.h"
#include "string_handles.h"
#include "unit_animation_access.h"
#include "view_projection_and_weather.h"
#include "tag_links.h"
#include "unit_animation_control.h"

// Return true if the actor finds a clear grenade trajectory from its head and saves the throw.
// Save the target, launch direction and speed and start a one-second attempt timer.
// The solver is asked for the low arc, not the high one.
// The collision test covers the first 90 percent of flight.
// @retail 0x1ffa30
bool __stdcall actor_prepare_grenade_throw(s_path_node_position const *target_point, long actor_index, long prop_ref_index,
	long target_vehicle_index, bool tracks_target)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	s_character_grenade_settings *grenade_settings =
		(s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);
	point3f target_position;

	if (target_point->binding_index != NONE)
	{
		if (!path_node_point_to_world(target_point->binding_index, &target_point->point, &target_position))
			target_position = target_point->point;
	}
	else
		target_position = target_point->point;

	if (grenade_settings)
	{
		point3f origin = actor->head_position;
		vector3f direction;
		real speed;
		real flight_time;
		vector3f velocity;
		real gravity;
		if (actor_solve_grenade_trajectory(grenade_settings->grenade_type, &origin, grenade_settings->throw_speed,
			&target_position, NULL, false, &direction, &speed, &flight_time, &velocity, &gravity) &&
			ai_projectile_path_is_clear(actor_index, &origin, &velocity, flight_time, gravity,
				target_vehicle_index, actor->vehicle_index != NONE))
		{
			actor->grenade_attempt_ticks = g_game_time_globals->ticks_per_second;
			actor->planned_destination = *target_point;
			actor->grenade_target_prop_ref_index = prop_ref_index;
			actor->grenade_target_vehicle_index = target_vehicle_index;
			actor->throw_direction = direction;
			actor->throw_speed = speed;
			actor->uses_high_throw_arc = false;
			actor->tracks_target = tracks_target;
			result = true;
		}
	}
	return result;
}

CHECK_OFFSET(s_animation_state, graph_tag_index, 0x68);
CHECK_OFFSET(s_animation_state, stored_names.mode, 0x70);
CHECK_OFFSET(s_animation_state, stored_names.weapon_type, 0x78);

/* Advances to the next clump, a group of nearby actors on the same team. Returns NULL at the end
   or while AI is inactive. Forced inline to match the original's code. */
PRIVATE __forceinline s_clump *clump_datum_walk_next(s_clump_datum_walk *iterator)
{
	s_clump *clump = NULL;

	if (g_ai_shared_state->active)
	{
		s_record_pool *pool = iterator->iterator.data;
		long index = data_next_absolute_index_inlined(pool, iterator->iterator.index + 1);
		byte *datum;

		if (index != NONE)
		{
			datum = pool->data + pool->size * index;
			iterator->iterator.index = index;
			// The salt distinguishes successive clumps that reuse the same pool index.
			iterator->iterator.datum_index = (((s_clump *)datum)->salt << k_record_pool_salt_shift) | index;
		}
		else
		{
			iterator->iterator.index = pool->maximum_count;
			iterator->iterator.datum_index = NONE;
			datum = 0;
		}
		iterator->iterator.datum = datum;
		if (datum)
			clump = (s_clump *)datum;
		iterator->clump_index = iterator->iterator.datum_index;
	}
	return clump;
}

// Return true if a nonhostile clump member or a friendly player unit is inside the larger radius.
// The actor itself can count. Only clumps centered less than 6 units beyond the larger radius qualify.
// If requested, count hostile clump members inside enemy_radius even when a friend is nearby.
// The separate player check counts any player unit inside the larger radius as a friend
// unless the player team is an enemy. It never adds to the enemy count.
// @retail 0x255d60
bool actor_has_friend_near_point(
	long actor_index, point3f const *point, real enemy_radius, real friend_radius, short *enemy_count)
{
	real friend_range = enemy_radius > friend_radius ? enemy_radius : friend_radius;
	s_actor_view *actor = actor_get(actor_index);
	bool is_friend_near = false;
	long enemies_near = 0;
	real friend_range_squared = friend_range * friend_range;
	real enemy_radius_squared = enemy_radius * enemy_radius;

	// Only visit members of clumps whose outer radius reaches the danger area.
	s_clump_datum_walk clump_walk;
	clump_datum_walk_new(&clump_walk);
	for (;;)
	{
		s_clump *clump = clump_datum_walk_next(&clump_walk);
		if (!clump)
		{
			break;
		}
		bool is_hostile = game_is_team_hostile(actor->team, clump->team);
		vector3f clump_offset;
		vector3d_from_points3d(&clump->center, point, &clump_offset);
		if (sqrt(length_sq3f(&clump_offset)) < friend_range + k_clump_outer_radius)
		{
			s_clump_member_iterator member_iterator;
			s_actor_view *member;
			member_iterator.next_index = clump->first_actor_index;
			member_iterator.index = NONE;

			// A single friend settles this clump. Other clumps may still add enemies.
			while ((member = clump_next_member(&member_iterator)) != NULL)
			{
				if (member->unit_index != NONE)
				{
					point3f member_position;
					vector3f member_offset;
					object_get_world_position(member->unit_index, &member_position);
					vector3d_from_points3d(point, &member_position, &member_offset);
					real distance_squared = length_sq3f(&member_offset);
					// Friends get at least as much clearance as enemies.
					if (is_hostile)
					{
						if (enemy_radius_squared > distance_squared)
						{
							enemies_near++;
						}
					}
					else if (friend_range_squared > distance_squared)
					{
						is_friend_near = true;
						break;
					}
				}
			}
		}
	}

	// Players outside the clumps can still be in danger.
	if (!is_friend_near && !team_is_enemy(actor->team, k_ai_player_team))
	{
		s_record_pool_iterator player_iterator;
		player_iterator.data = g_player_records;
		player_iterator.index = NONE;
		for (;;)
		{
			s_player_datum *player = (s_player_datum *)data_iterator_next_calling(&player_iterator);
			if (!player)
			{
				break;
			}
			long player_unit_index = player->unit_index;
			if (player_unit_index != NONE)
			{
				vector3f player_offset;
				vector3d_from_points3d(point, &object_get(player_unit_index)->bounds_center, &player_offset);
				if (friend_range_squared > length_sq3f(&player_offset))
				{
					is_friend_near = true;
					break;
				}
			}
		}
	}
	if (enemy_count)
	{
		*enemy_count = (short)enemies_near;
	}
	return is_friend_near;
}

// Return true if the actor saves a throw at the target point and starts the one-second attempt timer.
// The actor needs a clump, a throw animation, a valid target, a safe blast area and a clear trajectory.
// The test for friends also counts the enemies near the point, but nothing here reads that count.
// @retail 0x255b10
bool actor_plan_grenade_throw(
	long actor_index, s_path_node_position const *target_point, long prop_ref_index, bool tracks_target)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	long target_vehicle_index = NONE;
	point3f world_point;
	if (target_point->binding_index == NONE ||
		!path_node_point_to_world(target_point->binding_index, &target_point->point, &world_point))
	{
		world_point = target_point->point;
	}

	// Require either a throw overlay for the stored animation state or a throw action.
	long thrower_unit_index = actor->unit_index;
	s_object_common_datum *unit = (s_object_common_datum *)object_get(thrower_unit_index);
	// Each unit stores the offset to its animation state in the common object record.
	s_animation_state *animation = (s_animation_state *)((byte *)unit + unit->animation_state_offset);
	long animation_mode = animation->stored_names.mode;
	if (animation_mode == NONE)
	{
		animation_mode = _animation_mode_default;
	}
	c_animation_in_graph throw_animation =
		((s_graph_tag *)g_tag_instances[animation->graph_tag_index & k_tag_index_mask].bytes)->overlay_get(
			animation_mode, animation->stored_names.weapon_class, animation->stored_names.weapon_type,
			_animation_throw_grenade, NULL, NULL, NULL);
	if ((throw_animation.index != NONE ||
		unit_animation_has_action(thrower_unit_index, _string_id_current, _animation_throw_grenade)) &&
		actor->clump_index != NONE)
	{
		// A point directly to either side qualifies. Reject points behind or at the same horizontal position.
		point2f direction;
		direction.x = world_point.x - actor->position.x;
		direction.y = world_point.y - actor->position.y;
		if (normalize2d(&direction) > 0.f &&
			actor->forward.i * direction.x + actor->forward.j * direction.y >= 0.f)
		{
			s_character_grenade_settings *grenade_settings =
				(s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);
			if (grenade_settings &&
				actor_is_grenade_target_valid(actor_index, prop_ref_index, &world_point, &target_vehicle_index))
			{
				short enemy_count;
				if (!actor_has_friend_near_point(actor_index, &world_point, grenade_settings->enemy_radius,
					grenade_settings->friend_radius, &enemy_count) &&
					actor_prepare_grenade_throw(target_point, actor_index, prop_ref_index, target_vehicle_index, tracks_target))
				{
					result = true;
				}
			}
		}
	}
	return result;
}

// Return true if the saved throw passes a new check and its one-second attempt timer starts again.
// The caller can then request the throw.
// @retail 0x255ce0
bool actor_refresh_grenade_throw(long actor_index)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	s_object_common_datum *unit = (s_object_common_datum *)object_get(actor->unit_index);
	if (!unit_animation_blocks_new_action(actor->unit_index) && unit->recent_body_damage == 0.f)
	{
		result = actor_plan_grenade_throw(actor_index, &actor->planned_destination,
			actor->grenade_target_prop_ref_index, actor->tracks_target);
	}
	return result;
}
