// @flags /O2 /arch:SSE /Gr
/* How actors notice, track and react to objects and swarms. Start at actor_notice_prop.
   A clump is a group of actors that share one record (a prop) per known object or swarm.
   Each actor can have its own reference (prop_ref, an s_prop_ref) and a tracking record
   for details such as the last known position. This file manages all three pools.
   A reference's state tells what the actor knows of the prop, from unnoticed to being reacquired.
   The prop_observation functions deal with an observation, a snapshot of the object. Others deal
   with the tracking view, the part of a tracking record with detection and search progress.
   The two tables below describe prop types and actor kinds.
   For an actor giving up a vehicle seat to a player, see actor_yield_vehicle_seat. */

#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "vehicle_tag_definition.h"
#include "creature_datum.h"
#include "game_loop.h"
#include "x87_round.h"
#include "globals.h"
#include "hud_messages.h"
#include "props.h"
#include "ai_clumps.h"
#include "ai_actor_traversal.h"
#include <string.h>
#include "squads.h"
#include "object_markers.h"
#include "object_queries.h"
#include "prop_tracking_samples.h"

#include "record_pool.h"
#include "actor_behavior.h"
#include "actor_object_knowledge.h"
#include "ai_dialogue_requests.h"
#include "actor_props.h"
#include "actor_movement.h"
#include "string_handles.h"
#include "vector_magnitudes.h"
#include "simulation_entity_create.h"
#include "actor_behavior_command_script.h"
#include "view_projection_and_weather.h"
#include "actor_path_maneuvers.h"
#include "unit_animation_control.h"
#include "actor_object_lookup.h"
#include "ai_clump_iterators.h"
#include "ai.h"
#include "character_tag_accessors.h"
#include "random_fraction.h"
#include "actor_threat_assessment.h"
#include "actor_shared_records.h"
#include "location_queries.h"
#include "vehicles.h"
#include "ai_path_locations.h"
#include "actor_location_and_unit_state.h"
#include "actor_state_and_controls.h"
#include "pathfinding_surfaces.h"
#include "path_sector_traces.h"

enum
{
	k_prop_capacity = 0x100,
	k_prop_ref_capacity = 0x400,
	k_tracking_capacity = 0x64,
	k_tracking_reclaim_target = 5,
	k_prop_range_override_seconds = 60,
	k_yield_reentry_seconds = 15,
	k_player_reservation_seconds = 5,
	k_shooter_stale_seconds = 3,
	k_full_volume = 2, /* a sound type of actor_rate_audibility */
	k_close_enemy_surprise = 3,
	k_attacker_surprise = 5,
	_creature_physics_flying = 2
};

// How long and with what priority a reaction asks for a behavior (actor_behavior_queue_request).
enum
{
	k_reaction_ticks = 1,
	k_reaction_priority = 3
};

// The spoken lines that this file asks for.
enum
{
	_dialogue_surprise = 0x27,
	_dialogue_reacquired_in_cover = 0x1a,
	_dialogue_reacquired_retreating = 0x1b,
	_dialogue_reacquired_after_search = 0x19,
	_dialogue_reacquired_joint_search = 0x18,
	_dialogue_reacquired_before_search = 0x17,
	_dialogue_search_timeout = 0x33,
	_dialogue_search_exhausted = 0x32,
	_dialogue_search_unreachable = 0x35,
	_dialogue_search_unreachable_fallback = 0x3b,
	_dialogue_heard_new_prop = 0xd,
	_dialogue_heard_known_prop = 0xf,
	_dialogue_yield_driver = 0x6a,
	_dialogue_yield_gunner = 0x6b,
	_dialogue_yield_passenger = 0x6c,
	_dialogue_sighting = 6,
	_dialogue_powerful_weapon = 0xb,
	_dialogue_first_enemy = 0xa,
	_dialogue_strong_enemy = 7
};

#define k_hostile_allegiance_range 15.f
#define k_facing_allegiance_range 10.f
#define k_other_allegiance_range 3.f
#define k_damage_direction_minimum_length_squared 0.25f /* half a unit */
#define k_player_camouflage_threshold 0.05f
#define k_unit_camouflage_threshold 0.8f
#define k_non_enemy_player_camouflage_range 4.f

#define k_surprise_facing_cosine 0.70710677f /* 45 degrees */
#define k_nearby_death_distance_squared 64.f /* 8 units */
#define k_tracking_inactive_seconds 15.0f
#define k_prop_memory_seconds 30.f
#define k_player_shot_memory_seconds 3.f
#define k_prop_look_seconds 2.f
#define k_reacquisition_delay_seconds 2.f
#define k_body_visit_request_seconds 2.f
#define k_contact_look_seconds 1.5f
#define k_event_look_seconds 4.f

// Each row gives the sight priority increment, sharing policy, observation mode and tracking mode.
// Row zero is unused. Enemies and projectiles get the largest base increment, then allies.
// Between full sight checks, the current target gains 25 extra points per tick.
// Only enemies compete for private tracking records by priority.
// No object gets type 5 or 8. With perception settings, actor_get_prop_notice_increment
// uses body timing for type 5 and gives type 8 a full notice increment in one tick.
enum
{
	_prop_individual_notice = 2,
	_prop_private_observation = 2,
	_prop_optional_tracking = 0,
	k_prop_type_count = 9
};

s_prop_type_entry g_ai_prop_types_table[k_prop_type_count] =
{
	{0, 0, -1, -1, -1, {0, 0, 0}},
	{_prop_enemy, 5, _prop_individual_notice, _prop_private_observation, _prop_track_by_priority, {0, 0, 0}},
	{_prop_ally, 2, _prop_individual_notice, _prop_observation_each_tick, _prop_optional_tracking, {0, 0, 0}},
	{_prop_projectile, 5, _prop_individual_notice, _prop_observation_each_tick, _prop_optional_tracking, {0, 0, 0}},
	{_prop_vehicle_without_actor, 1, _prop_share_on_notice, _prop_shared_observation, _prop_optional_tracking, {0, 0, 0}},
	{_prop_kind_body_timing, 1, _prop_share_on_notice, _prop_shared_observation, _prop_optional_tracking, {0, 0, 0}},
	{_prop_enemy_body, 1, _prop_share_on_notice, _prop_shared_observation, _prop_optional_tracking, {0, 0, 0}},
	{_prop_ally_body, 1, _prop_share_on_notice, _prop_shared_observation, _prop_optional_tracking, {0, 0, 0}},
	{_prop_kind_immediate_notice, 1, _prop_share_on_notice, _prop_shared_observation, _prop_optional_tracking, {0, 0, 0}},
};

extern char const g_actor_kind_brute_name[] = "brute";
s_actor_kind_definition g_actor_kind_brute = {g_actor_kind_brute_name, 0, _behavior_class_prophet};
extern char const g_actor_kind_flood_carrier_name[] = "flood carrier";
s_actor_kind_definition g_actor_kind_flood_carrier = {g_actor_kind_flood_carrier_name, 0, NONE};
extern char const g_actor_kind_crew_name[] = "crew";
s_actor_kind_definition g_actor_kind_crew = {g_actor_kind_crew_name, 0, NONE};
extern char const g_actor_kind_elite_name[] = "elite";
s_actor_kind_definition g_actor_kind_elite = {g_actor_kind_elite_name, 0, NONE};
extern char const g_actor_kind_engineer_name[] = "engineer";
s_actor_kind_definition g_actor_kind_engineer = {g_actor_kind_engineer_name, 0, NONE};
extern char const g_actor_kind_flood_name[] = "flood";
s_actor_kind_definition g_actor_kind_flood = {g_actor_kind_flood_name, 0, NONE};
extern char const g_actor_kind_grunt_name[] = "grunt";
s_actor_kind_definition g_actor_kind_grunt = {g_actor_kind_grunt_name, 0, _behavior_class_elite};
extern char const g_actor_kind_hunter_name[] = "hunter";
s_actor_kind_definition g_actor_kind_hunter = {g_actor_kind_hunter_name, 0, NONE};
extern char const g_actor_kind_infection_name[] = "infection";
s_actor_kind_definition g_actor_kind_infection = {g_actor_kind_infection_name, 1, NONE};
extern char const g_actor_kind_jackal_name[] = "jackal";
s_actor_kind_definition g_actor_kind_jackal = {g_actor_kind_jackal_name, 0, NONE};
extern char const g_actor_kind_marine_name[] = "marine";
s_actor_kind_definition g_actor_kind_marine = {g_actor_kind_marine_name, 0, NONE};
extern char const g_actor_kind_mounted_weapon_name[] = "mounted_weapon";
s_actor_kind_definition g_actor_kind_mounted_weapon = {g_actor_kind_mounted_weapon_name, 0, NONE};
extern char const g_actor_kind_prophet_name[] = "prophet";
s_actor_kind_definition g_actor_kind_prophet = {g_actor_kind_prophet_name, 0, NONE};
extern char const g_actor_kind_bugger_name[] = "bugger";
s_actor_kind_definition g_actor_kind_bugger = {g_actor_kind_bugger_name, 0, NONE};
extern char const g_actor_kind_sentinel_name[] = "sentinel";
s_actor_kind_definition g_actor_kind_sentinel = {g_actor_kind_sentinel_name, 0, NONE};
s_actor_kind_definition g_actor_kind_juggernaut = {"juggernaut", 0, NONE};

/* Actor types by behavior_class. Each gives a name, infection flag and leader class or NONE.
   The rows of the table start at classes 0, 8 and 16. Some classes share a type. */
s_actor_kind_definition *g_actor_types_table[] =
{
	&g_actor_kind_elite, &g_actor_kind_jackal, &g_actor_kind_grunt, &g_actor_kind_hunter, &g_actor_kind_engineer, &g_actor_kind_elite, &g_actor_kind_marine, &g_actor_kind_marine,
	&g_actor_kind_crew, &g_actor_kind_flood, &g_actor_kind_infection, &g_actor_kind_flood_carrier, &g_actor_kind_sentinel, &g_actor_kind_sentinel, &g_actor_kind_grunt, &g_actor_kind_mounted_weapon,
	&g_actor_kind_brute, &g_actor_kind_prophet, &g_actor_kind_bugger, &g_actor_kind_juggernaut
};

/* Returns the tracking view for this prop reference or NULL if none exists.
   This inline lookup and prop_view_get_from_ref have separate callers to match the original's code. */
inline s_prop_tracking_view *prop_ref_view(s_prop_ref *prop_ref)
{
	s_prop_tracking_view *result = NULL;
	if (prop_ref->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(prop_ref->tracking_index);
		if (tracking)
		{
			result = &tracking->view;
		}
	}
	return result;
}

/* Clears both individual and joint search progress so the search can start over. */
inline void prop_view_reset(s_prop_tracking_view *view)
{
	view->is_joint_search_complete = false;
	view->is_search_complete = false;
	view->has_search_failed = false;
	view->search_mode = _search_last_known_position;
	view->needs_search_restart = true;
	view->needs_joint_search_restart = true;
	view->is_last_position_checked = false;
	view->position_check_ticks = 0;
	view->last_position_detection = _detection_none;
}

// Request a line about a nearby change of allegiance.
// A hostile recent attacker counts at any distance.
// Even a failed request clears the clump's pending announcement.
// @retail 0x25ac00
void prop_announce_allegiance_change(long prop_ref_index, long actor_index)
{
	if (actor_get(actor_index)->unit_index != NONE)
	{
		s_prop_ref *prop_ref = prop_ref_get(prop_ref_index);
		s_ai_prop *prop = prop_get(prop_ref->prop_index);

		if (!prop_observation_get_from_ref(prop_ref)->has_depleted_body && prop->has_been_friendly && prop->is_allegiance_announcement_pending)
		{
			s_prop_tracking_view *view = prop_view_get_from_ref(prop_ref);
			real range;

			if (prop->is_hostile)
			{
				range = k_hostile_allegiance_range;
			}
			else if (view && view->facing_category <= _facing_toward)
			{
				range = k_facing_allegiance_range;
			}
			else
			{
				range = k_other_allegiance_range;
			}

			bool close = range > prop_ref->distance;
			if ((prop->is_hostile && view && view->is_recent_attacker) || close)
			{
				ai_dialogue_request_actor_line(_dialogue_allegiance_change, actor_index, NULL, prop_ref->object_index, NONE);
				prop->is_allegiance_announcement_pending = false;
			}
		}
	}
}

// Raise the actor's surprise to this level. A level no higher than the present one does nothing.
// Only level 3 or above makes the actor react. The function then tries to queue a retreat check and,
// if the actor has a unit, requests a callout. If free to act on foot, the actor
// can play a front or rear animation based on the horizontal direction to the source.
// For a level heading, the source must be less than 45 degrees from straight ahead or behind.
// A flying actor that faces up or down has a shorter horizontal forward vector, so the test is stricter.
// @retail 0x25ace0
void actor_raise_surprise_level(short level, long actor_index, long prop_ref_index, vector3f const *direction)
{
	s_actor_view *actor = actor_get(actor_index);
	if (level > actor->surprise_level)
	{
		actor->surprise_level = level;
		actor->surprise_prop_ref_index = prop_ref_index;
		if (level >= k_close_enemy_surprise)
		{
			actor_behavior_queue_request(actor_index, _behavior_retreat_surprise, k_reaction_ticks, k_reaction_priority,
				_behavior_top, _behavior_retreat_group, _insertion_after);
			long source_object_index = NONE;
			if (prop_ref_index != NONE)
			{
				source_object_index = prop_ref_get(prop_ref_index)->object_index;
			}
			long speaker_index = actor_get(actor_index)->unit_index;
			if (speaker_index != NONE)
			{
				vocalization_request(_dialogue_surprise, speaker_index, source_object_index, NONE, NONE, NULL);
			}
			if (direction && actor->unit_index != NONE && !unit_animation_blocks_new_action(actor->unit_index))
			{
				// The animation request copies the bits of both real components.
				point2f planar_direction = direction->xy;
				if (normalize2d(&planar_direction) != 0.f)
				{
					real facing_cosine = actor->forward.i * planar_direction.x + actor->forward.j * planar_direction.y;
					if (facing_cosine > k_surprise_facing_cosine)
					{
						actor_request_animation(actor_index, _animation_surprise_front, (long const *)&planar_direction);
					}
					else if (facing_cosine < -k_surprise_facing_cosine)
					{
						planar_direction.x *= -1.f;
						planar_direction.y *= -1.f;
						actor_request_animation(actor_index, _animation_surprise_rear, (long const *)&planar_direction);
					}
				}
			}
		}
	}
}

// Make the actor react to a hit with surprise, movement and gaze.
// Below _activity_alert, a hostile or unidentified hit can raise surprise to k_attacker_surprise even without a direction.
// Use the tracked direction if available. Otherwise reverse and normalize the damage vector
// if it is longer than half a unit.
// A known hostile attacker disables close approach, the behavior that adjusts distance to a nearby target.
// Request a two-second look at a known attacker unless a higher priority override is active.
// @retail 0x25b9f0
void actor_react_to_attacker(long actor_index, long prop_ref_index, vector3f const *damage_direction)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_ref *prop_ref = NULL;
	vector3f const *source_direction = NULL;
	vector3f reversed_direction;
	s_prop_tracking_view *view = NULL;
	if (prop_ref_index != NONE)
	{
		prop_ref = prop_ref_get(prop_ref_index);
		view = prop_ref_view(prop_ref);
	}
	if (view)
	{
		source_direction = &view->direction_to_object;
	}
	else if (damage_direction)
	{
		real length_squared = length_sq3f(damage_direction);
		if (length_squared > k_damage_direction_minimum_length_squared)
		{
			real scale = -1.f / (real)sqrt(length_squared);
			reversed_direction.i = (real)(scale * damage_direction->i);
			reversed_direction.j = (real)(scale * damage_direction->j);
			reversed_direction.k = (real)(scale * damage_direction->k);
			source_direction = &reversed_direction;
		}
	}
	if ((!prop_ref || prop_get(prop_ref->prop_index)->is_hostile) && actor->activity_mode < _activity_alert)
	{
		actor_raise_surprise_level(k_attacker_surprise, actor_index, prop_ref_index, source_direction);
	}
	if (prop_ref && prop_get(prop_ref->prop_index)->is_hostile)
	{
		actor_get(actor_index)->is_close_approach_enabled = false;
	}
	// look_override is the same record as actor.
	s_actor_view *look_override = actor;
	if (prop_ref_index != NONE && look_override->override_priority <= k_default_override_priority)
	{
		look_override->override_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_prop_look_seconds);
		look_override->override_direction_type = _actor_direction_prop;
		look_override->override_target_index = prop_ref_index;
		look_override->override_priority = k_default_override_priority;
	}
}

// Request a callout when the current tracked target returns to view after more than two seconds.
// In cover or on retreat the target must face the actor. Otherwise no other actor in the clump
// may perceive the prop or have just lost it. While AI is active, the same test applies to
// the exact object in other clumps on its side.
// An actor without a clump skips this test. Search progress then determines the line.
// The caller must pass a tracked prop.
// @retail 0x25af70
void actor_announce_target_reacquired(long actor_index, long prop_ref_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_ref *prop_ref = prop_ref_get(prop_ref_index);
	s_prop_tracking_view *view = prop_ref_view(prop_ref);
	if ((g_game_time_globals->game_time - view->contact_lost_time) * g_game_time_globals->seconds_per_tick > k_reacquisition_delay_seconds &&
		prop_ref_index == actor->current_target_prop_ref_index)
	{
		if (actor_behavior_find_level(actor_index, _behavior_take_cover) != NONE)
		{
			if (view->facing_category <= _facing_toward)
			{
				ai_dialogue_request_actor_line(_dialogue_reacquired_in_cover, actor_index, NULL, prop_ref->object_index, NONE);
			}
		}
		else if (actor_behavior_find_level(actor_index, _behavior_retreat_group) != NONE)
		{
			if (view->facing_category <= _facing_toward)
			{
				ai_dialogue_request_actor_line(_dialogue_reacquired_retreating, actor_index, NULL, prop_ref->object_index, NONE);
			}
		}
		else if (clump_can_announce_reacquisition(actor->clump_index, actor_index, prop_ref->prop_index))
		{
			if (view->is_search_complete)
			{
				ai_dialogue_request_actor_line(_dialogue_reacquired_after_search, actor_index, NULL, prop_ref->object_index, NONE);
			}
			else if (actor_behavior_find_level(actor_index, _behavior_joint_search) != NONE)
			{
				ai_dialogue_request_actor_line(_dialogue_reacquired_joint_search, actor_index, NULL, prop_ref->object_index, NONE);
			}
			else if (view->search_mode == _search_last_known_position)
			{
				ai_dialogue_request_actor_line(_dialogue_reacquired_before_search, actor_index, NULL, prop_ref->object_index, NONE);
			}
			else
			{
				ai_dialogue_request_actor_line(_dialogue_reacquired_after_search, actor_index, NULL, prop_ref->object_index, NONE);
			}
		}
	}
}

// Requests a look at the contacted prop for 1.5 seconds unless a higher priority override is active.
// @retail 0x25bba0
void actor_look_at_contact(long actor_index, long prop_ref_index)
{
	s_actor_prop_view *actor = actor_prop_view_get(actor_index);

	if (actor->override_priority <= k_default_override_priority)
	{
		actor->override_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_contact_look_seconds);
		actor->override_direction_type = _actor_direction_prop;
		actor->override_target_index = prop_ref_index;
		actor->override_priority = k_default_override_priority;
	}
}

// Requests a look at the event object for four seconds unless a higher priority override is active.
// @retail 0x25bc20
void actor_look_at_event_source(long actor_index, long object_index)
{
	if (actor_prop_view_get(actor_index)->override_priority <= k_default_override_priority)
	{
		actor_prop_view_get(actor_index)->override_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_event_look_seconds);
		actor_prop_view_get(actor_index)->override_direction_type = _actor_direction_object;
		actor_prop_view_get(actor_index)->override_target_index = object_index;
		actor_prop_view_get(actor_index)->override_priority = k_default_override_priority;
	}
}

// Try to update the actor's knowledge of the exploding projectile by sound and disable close approach.
// @retail 0x25bcb0
void actor_on_projectile_detonation(long actor_index, long projectile_object_index)
{
	actor_update_object_knowledge(actor_index, projectile_object_index, _knowledge_heard, NONE, NONE, NONE);
	actor_get(actor_index)->is_close_approach_enabled = false;
}

// React to a nonhostile actor's death. Prop hostility takes precedence over teams.
// The death of a leader or of an actor of the same class less than 8 units away can prompt retreat
// (_behavior_retreat_leader, _behavior_retreat_casualty). At any distance, a death in the same class can
// prompt aggressive pursuit (_behavior_lone_aggression) if the actor is the last of that class in its clump.
// @retail 0x25bf10
void actor_on_ally_death(long actor_index, long dead_actor_index, long prop_ref_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_view *dead_actor = actor_get(dead_actor_index);
	bool is_hostile;

	if (prop_ref_index != NONE)
	{
		is_hostile = prop_get(prop_ref_get(prop_ref_index)->prop_index)->is_hostile;
	}
	else
	{
		is_hostile = game_is_team_hostile(actor->team, dead_actor->team);
	}

	if (is_hostile)
	{
		return;
	}

	vector3f delta;

	vector3d_from_points3d(&dead_actor->position, &actor->position, &delta);
	real distance_squared = delta.k * delta.k;
	distance_squared += delta.i * delta.i;
	distance_squared += delta.j * delta.j;
	if (k_nearby_death_distance_squared > distance_squared)
	{
		// This late check follows the position read in the original.
		if (!dead_actor)
		{
			return;
		}
		if (dead_actor->behavior_class == g_actor_types_table[actor->behavior_class]->leader_type)
		{
			actor_behavior_queue_request(actor_index, _behavior_retreat_leader, k_reaction_ticks, k_reaction_priority,
				_behavior_top, _behavior_dive_trigger, _insertion_after);
		}
		else if (dead_actor->behavior_class == actor->behavior_class)
		{
			actor_behavior_queue_request(actor_index, _behavior_retreat_casualty, k_reaction_ticks, k_reaction_priority,
				_behavior_top, _behavior_dive_trigger, _insertion_after);
		}
	}

	if (dead_actor && dead_actor->behavior_class == actor->behavior_class)
	{
		actor_behavior_queue_request(actor_index, _behavior_lone_aggression, k_reaction_ticks, k_reaction_priority,
			_behavior_top, NONE, _insertion_first);
	}
}

// Allocate pools for 256 shared props, 1024 actor references and 100 tracking records.
// Failed allocations leave NULL pointers.
// @retail 0x25c170
void prop_pools_initialize(void)
{
	g_props = data_new_inlined("prop", k_prop_capacity, sizeof(s_ai_prop), 0, g_game_state_allocator);
	g_prop_references = data_new_inlined("prop_ref", k_prop_ref_capacity, sizeof(s_prop_ref), 0, g_game_state_allocator);
	g_prop_trackings = data_new_inlined("tracking", k_tracking_capacity, sizeof(s_prop_tracking), 0, g_game_state_allocator);
}

// Prepare a new observation of an object, with no sample, vehicle or valid path location.
// @retail 0x25c3e0
void prop_observation_initialize(s_actor_object_observation *observation)
{
	observation->excluded_object_index = NONE;
	observation->drives_collision_hazard = false;
	observation->has_combat_behavior = false;
	observation->has_depleted_body = false;
	observation->is_flying = false;
	observation->is_engaged_in_combat = false;
	observation->has_just_died = false;
	observation->sample_ticks = NONE;
	observation->is_below_combat_stance = true;
	observation->has_fired_recently = false;
	observation->is_submerged = false;
	observation->is_vehicle_gunner = false;
	observation->vehicle_index = NONE;
	observation->has_target_priority_bonus = false;
	observation->path_point = *g_real_math_origin3d;
	observation->binding_index = NONE;
	observation->sector_index = NONE;
	observation->is_path_location_valid = false;
}

// Reset one observer's sighting times, remembered position and search progress.
// @retail 0x25c440
void prop_view_initialize(s_prop_tracking_view *view)
{
	view->last_seen_time = NONE;
	view->first_seen_time = NONE;
	view->unreachable_time = NONE;
	view->last_position_detection = _detection_none;
	view->visibility = _perception_blocked;
	view->last_position_visibility = _perception_blocked;
	view->enemy_attention = 0.f;
	view->weighted_damage_from_prop = 0.f;
	view->unused_tracking_value = 0.f;
	view->strength_advantage = 0.f;
	view->has_remembered_position = false;
	view->search_direction = *g_real_math_zero_vector3d;
	view->contact_lost_time = NONE;
	view->is_approaching = false;
	view->approach_ticks = 0;
	prop_view_reset(view);
}

// Reset any tracked search and allow the clump to repeat its callouts.
// @retail 0x25c4e0
void prop_search_reset(long prop_ref_index)
{
	s_prop_ref *prop_ref = prop_ref_get(prop_ref_index);
	s_prop_tracking_view *view = prop_ref_view(prop_ref);

	if (view)
	{
		prop_view_reset(view);
	}

	s_ai_prop *prop = prop_get(prop_ref->prop_index);
	prop->was_search_start_announced = false;
	prop->was_report_announced = false;
	prop->was_search_outcome_announced = false;
}

// Free the tracking record and its slot in the actor. Keep accumulated notice progress.
// An enemy becomes unnoticed again. Other props return to the perceived state
// if the actor has just lost them, remembers them or is regaining contact with them.
// @retail 0x25c780
void prop_tracking_release(long actor_index, long prop_ref_index)
{
	s_prop_ref *prop_ref = prop_ref_get(prop_ref_index);
	record_pool_release(g_prop_trackings, prop_ref->tracking_index);
	prop_ref->tracking_index = NONE;

	s_actor_prop_view *actor = actor_prop_view_get(actor_index);
	for (short i = 0; i < k_actor_tracked_prop_limit; i++)
	{
		if (actor->tracked_prop_ref_indices[i] == prop_ref_index)
		{
			actor->tracked_prop_ref_indices[i] = NONE;
			break;
		}
	}

	if (g_ai_prop_types_table[prop_ref->type].tracking_mode == _prop_track_by_priority)
	{
		prop_ref->state = _prop_unnoticed;
	}
	else if (prop_ref->state >= _prop_remembered || prop_ref->state == _prop_just_lost)
	{
		prop_ref->state = _prop_perceived;
	}
}

// Releases any tracking record and clears both the perception state and accumulated notice level.
// @retail 0x25c820
void actor_forget_prop(long prop_ref_index, long actor_index)
{
	s_prop_ref *prop_ref = prop_ref_get(prop_ref_index);

	if (prop_ref->tracking_index != NONE)
	{
		prop_tracking_release(actor_index, prop_ref_index);
	}
	prop_ref->state = _prop_unnoticed;
	prop_ref->notice_progress = 0.f;
}

// Returns _detection_high for a recent scripted event and _detection_none otherwise.
// @retail 0x25cca0
short prop_ref_get_event_detection_level(long prop_ref_index)
{
	short result = _detection_none;
	if (prop_ref_get(prop_ref_index)->recent_event_type == _prop_event_scripted)
	{
		result = _detection_high;
	}
	return result;
}

#pragma inline_depth(0)
// End a tracked search. If the clump permits, request a line about a timeout,
// no more places to search or an unreachable position. Only the last marks failure.
// The lookups and the pragma are written this way to match the original's code.
// @retail 0x25d420
void prop_search_finish(long prop_ref_index, short reason, long actor_index)
{
	// The actor index stays on the stack to match the original's code.
	long const *actor_reference = &actor_index;
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (*actor_reference & k_record_pool_index_mask) * sizeof(s_actor_view));

	if (prop_ref_index != NONE)
	{
		s_prop_ref *prop_ref = (s_prop_ref *)(g_prop_references->data + (prop_ref_index & k_record_pool_index_mask) * sizeof(s_prop_ref));
		s_prop_tracking_view *view = prop_view_get_by_index(prop_ref_index);

		if (view)
		{
			view->is_search_complete = true;
			if (reason == _search_unreachable)
			{
				view->has_search_failed = true;
			}

			if (clump_can_announce_search(prop_ref->prop_index, actor_index, actor->clump_index))
			{
				bool started;

				switch (reason)
				{
				case _search_timeout:
					started = ai_dialogue_request_actor_line(_dialogue_search_timeout, actor_index, NULL, prop_ref->object_index, NONE);
					break;
				case _search_exhausted:
					started = ai_dialogue_request_actor_line(_dialogue_search_exhausted, actor_index, NULL, prop_ref->object_index, NONE);
					break;
				case _search_unreachable:
					started = ai_dialogue_request_actor_line(_dialogue_search_unreachable, actor_index, NULL, prop_ref->object_index, NONE) ||
						ai_dialogue_request_actor_line(_dialogue_search_unreachable_fallback, actor_index, NULL, prop_ref->object_index, NONE);
					break;
				default:
					return;
				}

				if (started)
				{
					((s_ai_prop *)(g_props->data + (prop_ref->prop_index & k_record_pool_index_mask) * sizeof(s_ai_prop)))->was_search_outcome_announced = true;
				}
			}
		}
	}
}

#pragma inline_depth(255)

// Returns the next reference for this actor, or NULL at the end.
static __forceinline s_prop_ref *actor_prop_iterator_advance(s_iterator *iterator)
{
	s_prop_ref *prop_ref = NULL;
	long index = iterator->next;
	if (index != NONE)
	{
		prop_ref = prop_ref_get(index);
		iterator->index = index;
		iterator->next = prop_ref->next_index;
	}
	return prop_ref;
}

// End searches for tracked props in memory or being reacquired.
// @retail 0x25d510
void actor_end_prop_searches(long actor_index)
{
	s_iterator iterator;
	iterator.next = actor_get(actor_index)->first_prop_ref_index;
	s_prop_ref *prop_ref;

	while ((prop_ref = actor_prop_iterator_advance(&iterator)) != NULL)
	{
		if (prop_ref->state >= _prop_remembered)
		{
			s_prop_tracking_view *view = prop_ref_view(prop_ref);
			if (view)
			{
				view->is_search_complete = true;
			}
		}
	}
}

// Forget props in memory or being reacquired.
// @retail 0x25d580
void actor_forget_remembered_props(long actor_index)
{
	s_iterator iterator;
	iterator.next = actor_get(actor_index)->first_prop_ref_index;
	s_prop_ref *prop_ref;

	while ((prop_ref = actor_prop_iterator_advance(&iterator)) != NULL)
	{
		if (prop_ref->state >= _prop_remembered)
		{
			actor_forget_prop(iterator.index, actor_index);
		}
	}
}

// Return the observation the actor uses for this reference.
// @retail 0x25d670
s_actor_object_observation *prop_observation_get_by_index(long prop_ref_index)
{
	return prop_observation_get_from_ref(prop_ref_get(prop_ref_index));
}

// Returns the observation that the actor goes by. Allies, projectiles and untracked props have the one the clump shares.
// For any other prop it is the actor's private copy.
// @retail 0x25d690
s_actor_object_observation *prop_observation_get_from_ref(s_prop_ref *prop_ref)
{
	if (g_ai_prop_types_table[prop_ref->type].observation_mode == _prop_observation_each_tick)
	{
		return &prop_get(prop_ref->prop_index)->observation;
	}
	if (prop_ref->tracking_index != NONE)
	{
		return &tracking_get(prop_ref->tracking_index)->observation;
	}
	return &prop_get(prop_ref->prop_index)->observation;
}

// Returns the tracking view for a prop reference index or null when there is no tracking record.
// @retail 0x25d700
s_prop_tracking_view *prop_view_get_by_index(long prop_ref_index)
{
	long slot_index = prop_ref_index & k_record_pool_index_mask;
	s_prop_tracking_view *result = NULL;
	s_prop_ref *prop_ref = (s_prop_ref *)(g_prop_references->data + slot_index * sizeof(s_prop_ref));
	if (prop_ref->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(prop_ref->tracking_index);
		if (tracking)
		{
			result = &tracking->view;
		}
	}
	return result;
}

// Returns the tracking view of a prop reference or NULL if the actor does not track the prop.
// @retail 0x25d740
s_prop_tracking_view *prop_view_get_from_ref(s_prop_ref *prop_ref)
{
	s_prop_tracking_view *result = NULL;
	if (prop_ref->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(prop_ref->tracking_index);
		if (tracking)
		{
			result = &tracking->view;
		}
	}
	return result;
}

// Return true if the actor remembers or is regaining contact with a tracked prop
// and has yet to check its last known position.
// @retail 0x25d970
bool prop_has_unchecked_position(s_prop_ref *prop_ref)
{
	if (prop_ref->state >= _prop_remembered)
	{
		s_prop_tracking_view *view = prop_ref_view(prop_ref);
		if (view)
		{
			return !view->is_last_position_checked;
		}
	}
	return false;
}

// Return true if the tracking record still marks the target as unreachable.
// Keep this lookup out of line in its callers.
__declspec(noinline) bool prop_is_marked_unreachable(long prop_ref_index);

// Return true if the tracking view marks the target unreachable.
// Weapon range alone can cause this mark.
// @retail 0x25d9b0
bool prop_is_marked_unreachable(long prop_ref_index)
{
	bool result = false;
	s_prop_tracking_view *view = prop_view_get_by_index(prop_ref_index);

	if (view)
	{
		result = view->unreachable_time != NONE;
	}
	return result;
}

// Return true if the actor has checked the last known position of a tracked prop
// that it remembers or is regaining contact with. For an untracked prop, both this function
// and prop_has_unchecked_position return false.
// @retail 0x25da00
bool prop_is_last_position_checked(s_prop_node_view *node)
{
	// node is the behaviors' view of the same reference. The inline lookup takes the full s_prop_ref.
	s_prop_ref *prop_ref = (s_prop_ref *)node;

	if (node->state >= _prop_remembered)
	{
		s_prop_tracking_view *view = prop_ref_view(prop_ref);
		if (view)
		{
			return view->is_last_position_checked;
		}
	}
	return false;
}

// Returns the shared prop. The caller must supply a live index.
// This function reads the index before the pool pointer. The prop_get macro reverses those loads.
PRIVATE __forceinline s_ai_prop *prop_get_by_index(long prop_index)
{
	return (s_ai_prop *)(g_props->data + (prop_index & k_record_pool_index_mask) * sizeof(s_ai_prop));
}

// Return true if the actor can remember this prop.
// A tracked prop qualifies unless its actor is a mounted weapon or a passenger
// who is not a gunner. An untracked prop must be a nonhostile player.
// @retail 0x25da40
bool prop_ref_can_be_remembered(s_prop_ref *prop_ref)
{
	s_ai_prop *prop = prop_get_by_index(prop_ref->prop_index);
	long record_index = prop_ref->tracking_index;
	bool result;

	if (record_index != NONE)
	{
		result = true;
		if (prop->actor_index != NONE)
		{
			s_actor_view *actor = actor_get(prop->actor_index);
			if (actor->behavior_class == _behavior_class_mounted_weapon || (actor->is_passenger && !actor->is_gunner))
			{
				result = false;
			}
		}
	}
	else
	{
		result = prop->is_player_controlled && !prop->is_hostile;
	}
	return result;
}

// Forget all tracked props and return the number of records freed. Keep the references.
// @retail 0x25dac0
short actor_forget_tracked_props(long actor_index)
{
	short count = 0;
	s_iterator iterator;
	iterator.next = actor_get(actor_index)->first_prop_ref_index;
	s_prop_ref *prop_ref;

	while ((prop_ref = actor_prop_iterator_advance(&iterator)) != NULL)
	{
		if (prop_ref->tracking_index != NONE)
		{
			actor_forget_prop(iterator.index, actor_index);
			count++;
		}
	}
	return count;
}

/* Make sleeping actors forget tracked props and return true if any records are freed.
   With AI active and the reclaim time past, first try actors asleep for over 15 seconds
   outside the loaded part of the level. Below five records, try either condition, then all sleepers. */
// @retail 0x25db60
bool prop_tracking_reclaim_inactive()
{
	long game_time = g_game_time_globals->game_time;
	short count = 0;

	if (g_ai_shared_state->next_prop_reclaim_time < game_time)
	{
		s_actor_iterator iterator;
		s_actor_view *actor;

		actor_iterator_initialize(&iterator, false);
		while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
		{
			if (!actor->is_awake && actor->bsp_index != g_scenario_loaded_structure &&
				game_time - actor->deactivation_time > real_to_long(g_game_time_globals->ticks_per_second * k_tracking_inactive_seconds))
			{
				count += actor_forget_tracked_props(iterator.actor_index);
			}
		}
		if (count < k_tracking_reclaim_target)
		{
			actor_iterator_initialize(&iterator, false);
			while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
			{
				if (!actor->is_awake && (actor->bsp_index != g_scenario_loaded_structure ||
					game_time - actor->deactivation_time > real_to_long(g_game_time_globals->ticks_per_second * k_tracking_inactive_seconds)))
				{
					count += actor_forget_tracked_props(iterator.actor_index);
				}
			}
			if (count < k_tracking_reclaim_target)
			{
				actor_iterator_initialize(&iterator, false);
				while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
				{
					if (!actor->is_awake)
					{
						count += actor_forget_tracked_props(iterator.actor_index);
					}
				}
			}
		}
	}
	return count > 0;
}

/* Allocate a tracking record and return its index or NONE. Prefer a free or stale
   slot among the actor's eight. Otherwise evict the lowest priority below the request.
   Break ties by oldest sample, unsampled first, then by first slot. */
// @retail 0x25c570
long prop_tracking_allocate(long actor_index, long prop_ref_index, short priority)
{
	long tracking_index = NONE;
	s_actor_prop_view *actor = actor_prop_view_get(actor_index);
	short slot_index = NONE;
	long oldest_sample_ticks = NONE;
	short lowest_priority = NONE;
	short i;

	// Prefer a free or stale slot to eviction.
	for (i = 0; i < k_actor_tracked_prop_limit; i++)
	{
		long *tracked_reference = &actor->tracked_prop_ref_indices[i];

		if (*tracked_reference == NONE)
		{
			slot_index = i;
			break;
		}

		s_prop_ref *prop_ref = (s_prop_ref *)datum_get_inlined(g_prop_references, *tracked_reference);

		if (!prop_ref)
		{
			*tracked_reference = NONE;
			slot_index = i;
			break;
		}

		short tracked_priority = prop_ref->tracking_priority;

		if (tracked_priority < priority &&
			(slot_index == NONE || tracked_priority < lowest_priority ||
			(tracked_priority == lowest_priority && prop_observation_get_from_ref(prop_ref)->sample_ticks < oldest_sample_ticks)))
		{
			slot_index = i;
			lowest_priority = tracked_priority;
			oldest_sample_ticks = prop_observation_get_from_ref(prop_ref)->sample_ticks;
		}
	}

	// Forget the previous occupant before trying the shared tracking pool.
	if (slot_index != NONE)
	{
		long *tracked_reference = &actor->tracked_prop_ref_indices[slot_index];
		long old_index = *tracked_reference;

		if (old_index != NONE)
		{
			actor_forget_prop(old_index, prop_ref_get(old_index)->actor_index);
		}
		tracking_index = record_pool_allocate(g_prop_trackings);
		if (tracking_index == NONE && prop_tracking_reclaim_inactive())
		{
			tracking_index = record_pool_allocate(g_prop_trackings);
		}

		// Link the new record to both the reference and the actor.
		if (tracking_index != NONE)
		{
			prop_ref_get(prop_ref_index)->tracking_index = tracking_index;
			*tracked_reference = prop_ref_index;

			s_prop_tracking *tracking = tracking_get(tracking_index);

			prop_observation_initialize(&tracking->observation);
			prop_view_initialize(&tracking->view);
		}
		else
		{
			*tracked_reference = NONE;
		}
	}
	return tracking_index;
}

// Request a line about a sound if the clump's has_seen_enemy flag is clear.
// The postcombat timeout clears the flag. Merging clumps can set it again.
// The line for a newly noticed prop differs from the line for one the actor already knew about.
// @retail 0x25b620
void actor_announce_heard_prop(long prop_ref_index, long actor_index, bool is_first_notice)
{
	s_prop_ref *prop_ref = prop_ref_get(prop_ref_index);
	s_actor_view *actor = actor_get(actor_index);

	if (actor->clump_index != NONE && !clump_get_by_index(actor->clump_index)->has_seen_enemy)
	{
		if (is_first_notice)
		{
			ai_dialogue_request_actor_line(_dialogue_heard_new_prop, actor_index, NULL, prop_ref->object_index, NONE);
		}
		else
		{
			ai_dialogue_request_actor_line(_dialogue_heard_known_prop, actor_index, NULL, prop_ref->object_index, NONE);
		}
	}
}

// Mark the prop as remembered. On first remembering a tracked prop, save its last known
// position, reset the search and give it 30 seconds' worth of memory ticks.
// Keep the remaining ticks if the actor already remembers the prop or is regaining contact with it.
// Search toward the object's actual position if previously seen. Otherwise clear the direction.
// @retail 0x25c860
void actor_remember_prop(long prop_ref_index)
{
	s_prop_ref *prop_ref = prop_ref_get(prop_ref_index);
	s_actor_object_observation *observation = prop_observation_get_from_ref(prop_ref);
	s_prop_tracking_view *view = prop_ref_view(prop_ref);
	bool already_remembered = prop_ref->state >= _prop_remembered;

	prop_ref->state = _prop_remembered;
	if (view && !already_remembered)
	{
		point3f const *last_known_position = &observation->position;

		view->position_check_ticks = 0;
		view->has_remembered_position = true;
		view->remembered_position = *last_known_position;
		view->last_position_detection = prop_ref->visual_detection_level;
		view->last_position_visibility = view->visibility;
		// Resetting the search clears the detection level just copied, but keeps the visibility.
		prop_search_reset(prop_ref_index);

		view->memory_remaining_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_prop_memory_seconds);
		view->contact_lost_time = g_game_time_globals->game_time;
		view->is_approaching = false;
		view->approach_ticks = 0;

		if (view->last_seen_time >= 0)
		{
			point3f origin;

			object_get_world_position(prop_ref->object_index, &origin);
			vector3d_from_points3d(last_known_position, &origin, &view->search_direction);
			vector3f_normalize_get_length(&view->search_direction);
		}
		else
		{
			view->search_direction = *g_real_math_zero_vector3d;
		}
	}
}

// Returns true if the actor can test its own perception of the prop.
// Any type qualifies unless the clump currently perceives the prop. In that case enemies
// qualify, and allies and projectiles need the player control flag. The clump clears
// that flag when it creates a prop for a projectile.
// The redundant comparison with awareness_state matches the original's code.
// @retail 0x25d610
bool prop_ref_can_test_perception(s_prop_ref *prop_ref)
{
	bool result = false;
	s_prop_type_entry *entry = &g_ai_prop_types_table[prop_ref->type];
	s_ai_prop *prop = prop_get_by_index(prop_ref->prop_index);
	short awareness = prop->awareness_state;

	if (awareness != _prop_perceived ||
		(entry->observation_mode && (awareness != prop->awareness_state ||
			entry->tracking_mode >= _prop_track_by_priority || prop->is_player_controlled)))
	{
		result = true;
	}
	return result;
}

/* Returns the actor's reference to a prop it has noticed, for an object or for the swarm the object belongs
   to, or NONE. */
// @retail 0x25d770
long actor_find_known_prop(long actor_index, long object_index)
{
	long object_actor_index = actor_get_for_object(object_index);
	s_iterator iterator;
	s_prop_ref *prop_ref;

	actor_prop_iterator_begin(actor_index, &iterator);
	while ((prop_ref = actor_prop_iterator_step(&iterator)) != NULL)
	{
		s_ai_prop *prop = prop_get(prop_ref->prop_index);

		if (prop_ref->state >= _prop_perceived)
		{
			if (prop_ref->object_index == object_index)
			{
				return iterator.index;
			}
			if (prop->is_swarm && prop->actor_index != NONE && prop->actor_index == object_actor_index)
			{
				return iterator.index;
			}
		}
	}
	return NONE;
}

/* Return the actor's reference to an object or swarm, even if unnoticed, or NONE for its own objects or failure.
   With create set, an awake actor can add a missing prop to its clump even if it gets no reference.
   If the clump supplies a reference, its scoring of props (clump_score_prop_candidate) waives
   the 50-unit cutoff and the distance penalty for this prop for 60 seconds. */
// @retail 0x25d810
long actor_resolve_object_prop(long object_index, long actor_index, bool create)
{
	long result = NONE;

	if (object_index != NONE)
	{
		s_actor_prop_view *actor = actor_prop_view_get(actor_index);
		long object_actor_index = actor_get_for_object(object_index);

		if (object_actor_index != actor_index)
		{
			s_iterator iterator;
			s_prop_ref *prop_ref;

			actor_prop_iterator_begin(actor_index, &iterator);
			while ((prop_ref = actor_prop_iterator_step(&iterator)) != NULL)
			{
				s_ai_prop *prop = prop_get(prop_ref->prop_index);

				if (prop_ref->object_index == object_index ||
					prop->is_swarm && prop->actor_index != NONE && prop->actor_index == object_actor_index)
				{
					result = iterator.index;
					break;
				}
			}
			if (result == NONE && create && actor->is_awake && actor->clump_index != NONE)
			{
				result = clump_ensure_actor_prop_reference(object_index, actor_index, k_prop_high_priority);
				if (result != NONE)
				{
					prop_get(prop_ref_get(result)->prop_index)->priority_override_end_time =
						g_game_time_globals->game_time + g_game_time_globals->ticks_per_second * k_prop_range_override_seconds;
				}
			}
		}
	}
	return result;
}

// Try to track an untracked prop and return its tracking index or NONE.
// Notice an unknown prop first using the highest of the old, shared and requested priorities.
// For a known prop, try to allocate tracking at the requested priority.
// @retail 0x25c3a0
long prop_tracking_ensure(long actor_index, long prop_ref_index, short priority)
{
	s_prop_ref *prop_ref = prop_ref_get(prop_ref_index);

	if (prop_ref->state < _prop_perceived)
	{
		actor_notice_prop(actor_index, prop_ref_index, priority);
		return prop_ref->tracking_index;
	}
	return prop_tracking_allocate(actor_index, prop_ref_index, priority);
}

/* Ask the actor to leave its vehicle so that a player can have the seat.
   The actor first requests a spoken line as driver, gunner or passenger.
   The request to leave follows even if the spoken line fails.
   On acceptance, delay reentry for 15 seconds and reserve the seat for five seconds
   if the player has an AI record. */
// @retail 0x25c050
void actor_yield_vehicle_seat(long player_index, long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long vehicle_index = actor->vehicle_index;

	if (vehicle_index != NONE)
	{
		s_slot_object_view *unit = object_get(actor->unit_index);
		long parent_index = unit->parent_index;
		long seat_index = unit->seat_index;
		s_unit_request request;

		if (actor->is_driver)
		{
			if (actor_get(actor_index)->unit_index != NONE)
			{
				vocalization_request(_dialogue_yield_driver, actor_get(actor_index)->unit_index, vehicle_index, NONE, NONE, NULL);
			}
		}
		else
		{
			if (actor->is_gunner)
				ai_dialogue_request_actor_line(_dialogue_yield_gunner, actor_index, NULL, vehicle_index, NONE);
			else
				ai_dialogue_request_actor_line(_dialogue_yield_passenger, actor_index, NULL, vehicle_index, NONE);
		}
		memset(&request, 0, sizeof(request));
		request.type = _unit_request_vehicle_exit;
		if (unit_request_dispatch(actor->unit_index, &request))
		{
			actor->seat_reentry_delay_ticks = g_game_time_globals->ticks_per_second * k_yield_reentry_seconds;
			if (player_index != NONE)
			{
				s_ai_player *player = ai_player_get(player_index);

				if (player)
				{
					player->reserved_vehicle_index = parent_index;
					player->reserved_seat_index = (short)seat_index;
					player->seat_reservation_ticks = g_game_time_globals->ticks_per_second * k_player_reservation_seconds;
				}
			}
		}
	}
}

// Rates how well the actor hears a prop, as a detection level. Deaf squads hear nothing. Otherwise gunfire and
// _prop_event_also_audible score _detection_high. For other sounds, mounted weapons are silent and riders
// use the vehicle's volume. The same-noise campaign modifier gives even silent eligible sources k_full_volume.
// @retail 0x25cb60
short prop_rate_audibility(long listener_index, long object_index, short event_type,
	s_actor_perception_origin const *listener_sample, point3f const *sound_point, s_location const *location, short perception_mode)
{
	s_actor_view *listener = actor_get(listener_index);
	s_squad_datum *squad = listener->squad_index != NONE ? squad_get(listener->squad_index) : NULL;
	short result = _detection_none;
	if (squad && squad->is_deaf)
	{
		result = _detection_none;
	}
	else if (event_type == _prop_event_fired || event_type == _prop_event_also_audible)
	{
		result = _detection_high;
	}
	else
	{
		long source_object_index = object_index;
		s_slot_object_view *source = (s_slot_object_view *)object_try_get(object_index, k_object_unit_mask);
		if (source)
		{
			if (source->actor_index != NONE && actor_get(source->actor_index)->behavior_class == _behavior_class_mounted_weapon)
				source_object_index = NONE;
			else if (source->parent_index != NONE && object_get(source->parent_index)->type == _object_kind_vehicle)
				source_object_index = source->parent_index;
		}
		source = (s_slot_object_view *)object_try_get(source_object_index, k_object_unit_mask);
		if (source)
		{
			s_unit_definition *definition = (s_unit_definition *)g_tag_instances[source->tag_index & k_tag_index_mask].bytes;
			// One of actor_rate_audibility's sound types, from 0 (silent) up.
			short sound_type = g_current_game->game_mode == _game_mode_campaign_level &&
				g_campaign_modifiers_active[_campaign_modifier_same_noise] ?
				k_full_volume : definition->unit.constant_sound_volume;
			result = actor_rate_audibility(listener_index, listener_sample, sound_point, location, sound_type, perception_mode);
		}
	}
	return result;
}

// Rates visibility as a detection level, from 0 (unseen) to 3. Limited sight caps the score at 1. A blocked view,
// blindness or low activity gives 0. Camouflage above 0.05 for players or 0.8 for other
// units hides enemies at any distance and nonenemy players beyond 4 units.
// Only enemies and projectiles can require a facing test. Skip it while the actor perceives
// the prop or has just lost it. Forward flight, close approach and mounted weapons also skip it.
// @retail 0x25c9d0
short prop_rate_visibility(long actor_index, long prop_ref_index, bool is_player, short perception_mode,
	s_actor_perception_origin const *observer_sample, byte *prop_motion_bytes, long out_of_range)
{
	short result;
	s_squad_datum *squad = actor_get(actor_index)->squad_index != NONE ? squad_get(actor_get(actor_index)->squad_index) : NULL;
	s_prop_ref *prop_ref = prop_ref_get(prop_ref_index);
	s_unit_record *object = (s_unit_record *)object_try_get(prop_ref->object_index, k_object_unit_mask);
	bool is_enemy = prop_ref->type == _prop_enemy;
	bool is_unseen = (squad && squad->is_blind) || actor_get(actor_index)->activity_mode == _activity_low || actor_get(actor_index)->is_blind;
	if (object && (is_player ? object->camouflage_strength > k_player_camouflage_threshold :
		object->camouflage_strength > k_unit_camouflage_threshold))
	{
		if (is_enemy)
			is_unseen = true;
		else
			is_unseen |= is_player && prop_ref->distance > k_non_enemy_player_camouflage_range;
	}
	if (is_unseen)
		result = _detection_none;
	else
	{
		bool use_facing = true;
		if (actor_get(actor_index)->steering_mode == _actor_steer_forward_flight ||
			actor_get(actor_index)->behavior_class == _behavior_class_mounted_weapon ||
			(!is_enemy && prop_ref->type != _prop_projectile) ||
			(prop_ref->state >= _prop_perceived && prop_ref->state <= _prop_just_lost) || actor_get(actor_index)->is_close_approach_enabled)
			use_facing = false;
		/* The tier is computed but not used, as in the original. */
		volatile long detection_tier;
		if (actor_get(actor_index)->alert_state >= k_alert_fast_notice)
			detection_tier = k_fast_notice_tier;
		else
			detection_tier = actor_get(actor_index)->activity_mode >= _activity_alert;
		// The caller passes the motion sample as bytes and a bool's address or zero.
		// Clear the bool first if its result matters.
		result = actor_rate_visual_detection(&observer_sample->sight_point, actor_index,
			&((s_prop_motion_sample const *)prop_motion_bytes)->sight_point,
			&((s_prop_motion_sample const *)prop_motion_bytes)->position, _posture_full_sight_range,
			(short)perception_mode, use_facing, (bool *)out_of_range);
	}
	return result;
}

/* Decide whether the actor can dive away from a matching hazard. A unit hazard has no matching reference.
   An attached hazard prevents a dive and prompts a callout if the actor has a unit.
   Otherwise a driverless vehicle with pending damage or a hazard from the actor or an ally
   bypasses the dive chance. */
// @retail 0x25b910
void actor_set_dive_eligibility(long actor_index, long prop_ref_index)
{
	// Both lookups use the prop view for inlining. The full actor record supplies the hazard and unit.
	s_actor_view *actor = (s_actor_view *)actor_prop_view_get(actor_index);
	long object_index = prop_ref_get(prop_ref_index)->object_index;
	long current_index = actor->hazard_prop_ref_index;

	if (prop_ref_index == current_index)
	{
		if (actor->is_hazard_attached)
		{
			actor->can_dive = false;
			long unit_index = ((s_actor_view *)actor_prop_view_get(actor_index))->unit_index;

			if (unit_index != NONE)
			{
				vocalization_request(_dialogue_projectile_attached, unit_index, object_index, NONE, NONE, NULL);
			}
		}
		else if (actor->hazard_allegiance == _hazard_hostile_or_unassigned && actor->hazard_type != _hazard_unit &&
			actor->hazard_type != _hazard_damaged_vehicle)
		{
			s_character_movement_view *movement_settings = (s_character_movement_view *)character_movement_settings_get(actor->character_index);

			actor->can_dive = movement_settings->dive_chance > random_draw_fraction(&g_random_seeds->deterministic_seed);
		}
		else
		{
			actor->can_dive = true;
		}
	}
}

// Refreshes an observation from its object, at most once per tick, and reports whether it did.
// event_type _prop_event_fired means that the object has fired. The second test for a gunner never holds,
// because it compares the object type, 0 or 1 for a unit, with k_untargetable_object_type (15).
// @retail 0x25ccd0
bool prop_observation_update_from_object(s_actor_object_observation *observation, long object_index, short event_type, s_prop_motion_sample *motion)
{
	bool updated = true;
	long current_time = g_game_time_globals->game_time;
	if (observation->sample_ticks == current_time)
		updated = false;
	else
	{
		s_slot_object_view *object = object_get(object_index);
		// The separate unit pointer preserves the loads across the motion sample.
		s_unit_record *unit = NULL;
		long controlling_actor_index = NONE;
		if ((1 << object->type) & k_object_unit_mask)
		{
			// The actor index is read separately to match the original's code.
			long unused_actor_index = object->actor_index;
			unit = (s_unit_record *)object;
			if (object->actor_index != NONE)
				controlling_actor_index = object->actor_index;
		}
		// The two share their bytes. The motion sample is copied before the marker is looked up.
		union
		{
			s_prop_motion_sample motion_sample;
			s_object_marker unit_marker;
		} sample;

		// Take a fresh sample only when the caller did not supply one.
		if (!motion)
		{
			prop_sample_object_motion(object_index, &sample.motion_sample);
			motion = &sample.motion_sample;
		}
		observation->sight_point = motion->sight_point;
		observation->position = motion->position;
		observation->location = motion->location;
		observation->velocity = motion->velocity;

		// Test unit submersion at the body marker or, failing that, the first model node.
		if (unit)
		{
			object_find_markers(object_index, _marker_unit_body, &sample.unit_marker, 1, false);
			observation->torso_marker_point = sample.unit_marker.matrix.position;
			observation->has_target_priority_bonus = ((unit->state_flags >> _unit_target_priority_bonus_bit) & 1) != 0;
		}
		else
		{
			observation->torso_marker_point = observation->position;
		}
		observation->is_submerged = location_point_is_submerged(&observation->location, &observation->torso_marker_point, NULL);

		// Separate a rider from other objects attached to units.
		observation->vehicle_index = NONE;
		observation->is_vehicle_gunner = false;
		observation->drives_collision_hazard = false;
		observation->excluded_object_index = NONE;
		observation->has_fired_recently = event_type == _prop_event_fired;
		if (object->parent_index != NONE)
		{
			s_slot_object_view *parent = object_get(object->parent_index);
			if (unit && parent->type == _object_kind_vehicle)
			{
				observation->vehicle_index = ai_resolve_vehicle_parent(unit->parent_index);
				// Only the unit record names the gunner and driver of this vehicle.
				// As in the original, the unit mask above admits only types 0 and 1, so type 15 cannot match.
				observation->is_vehicle_gunner = ((s_unit_record *)parent)->gunner_index == object_index ||
					unit->object_type == k_untargetable_object_type;
				observation->drives_collision_hazard = ((s_unit_record *)parent)->driver_index == object_index && vehicle_is_ai_collision_hazard(observation->vehicle_index);
			}
			else if ((1 << parent->type) & k_object_unit_mask)
			{
				observation->excluded_object_index = object->parent_index;
			}
		}

		// Refresh the path location and take flight status from the root object.
		if (path_can_use_ground_contact(object_index))
			path_get_target_location(object_index, observation);
		else
			observation->is_path_location_valid = false;
		s_slot_object_view *root = object_get(object_get_root(object_index));
		switch ((char)root->type)
		{
		case _object_kind_biped:
			observation->is_flying = ((s_biped_record *)root)->physics_mode == _biped_physics_flying;
			break;
		case _object_kind_vehicle:
			observation->is_flying = ((((s_vehicle_tag_definition *)g_tag_instances[root->tag_index & k_tag_index_mask].bytes)->flags >> k_vehicle_flight_bit) & 1) != 0;
			break;
		case _object_kind_creature:
			observation->is_flying = (byte)((s_creature_datum *)root)->mode == _creature_physics_flying;
			break;
		default:
			observation->is_flying = false;
			break;
		}

		// Detect the transition to a depleted body before replacing the old state.
		// The byte member tests body_depleted without loading the whole flag word.
		bool is_body_depleted = ((((s_object_common_datum *)object)->vitality_flags >> _prop_body_depleted_bit) & 1) != 0;
		observation->has_just_died = is_body_depleted && observation->has_depleted_body == 0;
		observation->has_depleted_body = is_body_depleted;
		bool below_combat_stance = false;
		bool is_in_combat;
		bool runs_combat_behavior;

		// Without an actor, a live object still counts as having combat behavior.
		if (controlling_actor_index == NONE)
		{
			is_in_combat = false;
			runs_combat_behavior = !is_body_depleted;
		}
		else
		{
			below_combat_stance = actor_get(controlling_actor_index)->activity_mode < _activity_alert;
			is_in_combat = actor_is_engaged_in_combat(controlling_actor_index);
			runs_combat_behavior = actor_behavior_find_level(controlling_actor_index, _behavior_combat) != NONE;
		}
		observation->is_below_combat_stance = below_combat_stance;
		observation->has_combat_behavior = runs_combat_behavior;
		observation->is_engaged_in_combat = is_in_combat;
		observation->sample_ticks = current_time;
	}
	return updated;
}

void actor_on_prop_noticed(long actor_index, long prop_ref_index, bool is_new);

// Mark the prop as perceived and return true even if the actor cannot allocate a tracking record.
// Use the highest of the old, shared and supplied tracking priorities. Try to track enemies.
// The actor samples the prop and reacts on first notice or on finding a remembered prop again.
// Regaining sight during the brief just-lost state skips both steps.
// @retail 0x25c230
bool __stdcall actor_notice_prop(long actor_index, long prop_ref_index, short priority)
{
	s_prop_ref *prop_ref = prop_ref_get(prop_ref_index);
	s_ai_prop *prop = prop_get(prop_ref->prop_index);
	prop_ref->type = prop->type;
	// The short pointer keeps the priority load at 16 bits.
	short shared_priority = *(short *)((byte *)prop + (long)offsetof(s_ai_prop, shared_priority));
	prop_ref->tracking_priority = priority > (shared_priority > prop_ref->tracking_priority ? shared_priority : prop_ref->tracking_priority) ? priority :
		(shared_priority > prop_ref->tracking_priority ? shared_priority : prop_ref->tracking_priority);
	bool was_unknown = prop_ref->state == _prop_unnoticed;
	bool was_perceived = prop_ref->state >= _prop_perceived && prop_ref->state <= _prop_just_lost;
	prop_ref->state = _prop_perceived;
	if (g_ai_prop_types_table[prop_ref->type].tracking_mode == _prop_track_by_priority && prop_ref->tracking_index == NONE)
		prop_tracking_allocate(actor_index, prop_ref_index, prop_ref->tracking_priority);
	if (!was_perceived)
	{
		prop_observation_get_from_ref(prop_ref)->has_perception_update = 1;
		if (prop->awareness_state <= _prop_unnoticed && g_ai_prop_types_table[prop->type].awareness_sharing_mode == _prop_share_on_notice)
		{
			prop->awareness_state = _prop_perceived;
			prop_observation_update_from_object(&prop->observation, prop->object_index, NONE, NULL);
		}
		s_prop_motion_sample motion;
		s_actor_perception_origin origin;
		prop_sample_object_motion(prop_ref->object_index, &motion);
		if (actor_get_perception_origin(actor_index, &origin, &motion.position))
			prop_ref_update_tracking(actor_index, prop_ref_index, &origin, &motion, false);
		actor_on_prop_noticed(actor_index, prop_ref_index, was_unknown);
	}
	return true;
}

// Request a visit to an ally's body that the actor has found. The request lasts two seconds.
// At k_alert_fast_notice or higher, do nothing.
// Use the body as the last known position of the first enemy player or the last enemy with a measured distance.
// If neither qualifies or the update fails, raise alertness to fast notice and request the visit in the default group.
// @retail 0x25b440
void __stdcall actor_on_finding_ally_body(long actor_index, long body_prop_ref_index)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->alert_state >= k_alert_fast_notice)
		return;
	s_prop_ref *body = prop_ref_get(body_prop_ref_index);
	long enemy_prop_ref_index = NONE;
	s_iterator iterator;
	// The first enemy player takes precedence over the last eligible enemy.
	actor_prop_iterator_begin(actor_index, &iterator);
	s_prop_ref *prop_ref;
	while ((prop_ref = actor_prop_iterator_advance(&iterator)) != NULL)
	{
		if (prop_ref->type == _prop_enemy)
		{
			if (prop_get(prop_ref->prop_index)->is_player_controlled)
			{
				enemy_prop_ref_index = iterator.index;
				break;
			}
			if (prop_ref->distance < k_real_max)
				enemy_prop_ref_index = iterator.index;
		}
	}
	if (enemy_prop_ref_index != NONE)
	{
		s_prop_ref *enemy = prop_ref_get(enemy_prop_ref_index);
		if (actor_update_object_knowledge(actor_index, enemy->object_index, _knowledge_silent, enemy_prop_ref_index, NONE, NONE))
		{
			s_actor_object_observation *body_observation = prop_observation_get_from_ref(body);
			s_actor_object_observation *enemy_observation = prop_observation_get_from_ref(enemy);
			if (body_observation && enemy_observation)
			{
				// Use the body as the enemy's last known position.
				prop_update_path_location(body_prop_ref_index);
				enemy_observation->sight_point = body_observation->sight_point;
				enemy_observation->position = body_observation->position;
				enemy_observation->leaf_index = body_observation->leaf_index;
				enemy_observation->cluster_and_bsp = body_observation->cluster_and_bsp;
				enemy_observation->sector_index = body_observation->sector_index;
				enemy_observation->path_position = body_observation->path_position;
				// Queue the visit just after vehicle combat in the combat group.
				long body_visit_request_ticks = real_to_long(g_game_time_globals->ticks_per_second * k_body_visit_request_seconds);
				actor_behavior_queue_request(actor_index, _behavior_ally_body, (short)body_visit_request_ticks,
					k_reaction_priority, _behavior_combat, _behavior_vehicle_combat, _insertion_after);
				return;
			}
		}
	}
	// Otherwise raise alertness and request the visit first in the default group.
	actor_set_alert_state(actor_index, k_alert_fast_notice);
	long default_request_ticks = real_to_long(g_game_time_globals->ticks_per_second * k_body_visit_request_seconds);
	actor_behavior_queue_request(actor_index, _behavior_ally_body, (short)default_request_ticks,
		k_reaction_priority, _behavior_default, NONE, _insertion_first);
}

// Scale the projectile velocity. Use -1 to search against its flight direction.
PRIVATE inline void actor_projectile_scale_velocity(vector3f const *vector, real scale, vector3f *out)
{
	out->i = vector->i * scale;
	out->j = vector->j * scale;
	out->k = vector->k * scale;
}

// React to a projectile the actor has just noticed. If the actor sees it and has a unit,
// request the callout for a sighting, whichever side fired.
// Use a hostile projectile's position to estimate the shooter's. This needs a reference
// to the shooter or its swarm and either an unnoticed shooter or a tracked detection
// time over three seconds old. That time starts at zero and updates at _detection_clear or higher.
// With prior tracking and an unattached projectile, search against its horizontal velocity.
// @retail 0x25b6b0
void actor_on_projectile_noticed(long actor_index, long prop_ref_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_ref *prop_ref = prop_ref_get(prop_ref_index);
	long projectile_index = prop_ref->object_index;
	// The common object fields identify the shooter and the team that fired the shot.
	s_object_common_datum *projectile = (s_object_common_datum *)object_get(projectile_index);
	if (projectile->object_type == _object_kind_projectile && prop_ref->visual_detection_level > _detection_none &&
		actor_get(actor_index)->unit_index != NONE)
		vocalization_request(_dialogue_sighting, actor_get(actor_index)->unit_index, projectile_index, NONE, NONE, NULL);
	if (projectile->object_type == _object_kind_projectile)
	{
		// Use an enemy shot as a clue only when the shooter information is stale.
		long shooter_object_index = projectile->owner_object_index;
		if (shooter_object_index != NONE && object_try_get(shooter_object_index, NONE) &&
			game_is_team_hostile(actor->team, projectile->owner_team))
		{
			long shooter_prop_ref_index = actor_resolve_object_prop(shooter_object_index, actor_index, false);
			if (shooter_prop_ref_index != NONE)
			{
				s_prop_ref *shooter_prop_ref = prop_ref_get(shooter_prop_ref_index);
				s_prop_tracking_view *shooter_view = prop_view_get_from_ref(shooter_prop_ref);
				bool is_out_of_date;
				if (shooter_prop_ref->state < _prop_perceived)
					is_out_of_date = true;
				else if (!shooter_view)
					is_out_of_date = false;
				else
					is_out_of_date = shooter_view->last_detection_time + k_shooter_stale_seconds * g_game_time_globals->ticks_per_second < g_game_time_globals->game_time;
				if (is_out_of_date)
				{
					if (actor_update_object_knowledge(actor_index, shooter_object_index, _knowledge_silent, shooter_prop_ref_index, NONE, NONE))
					{
						s_actor_object_observation *shooter_observation = prop_observation_get_from_ref(shooter_prop_ref);
						if (shooter_observation)
						{
							point3f projectile_position;
							object_get_world_position(projectile_index, &projectile_position);
							shooter_observation->sight_point = projectile_position;
							shooter_observation->position = projectile_position;
							s_object_common_datum *root = (s_object_common_datum *)object_get(object_get_root(projectile_index));
							shooter_observation->location = root->location;
							s_path_node_position ground_point;
							shooter_observation->sector_index = path_find_sector_below(&projectile_position, &ground_point, pathfinding_get_current_block());
							shooter_observation->path_position = ground_point;
						}

						// Only a shooter already tracked before the knowledge update gets a search
						// direction from the projectile's flight.
						if (shooter_view && projectile->parent_index == NONE)
						{
							actor_projectile_scale_velocity(&projectile->linear_velocity, -1.f, &shooter_view->search_direction);
							shooter_view->search_direction.k = 0.f;
							vector3f_normalize_get_length(&shooter_view->search_direction);
						}
					}
				}
			}
		}
	}
}

// Choose a reaction to seeing a prop. First sight of an ally's body can prompt a visit.
// Seated and player-controlled enemies skip strength and weapon checks. Strong enemies skip the weapon check.
// At k_alert_for_recent_sighting or higher, a new prop that is none of these and has no powerful weapon gets no callout.
// Seeing a tracked prop again can prompt a look and a callout.
// @retail 0x25b120
void __stdcall actor_on_prop_sighted(long actor_index, long prop_ref_index, bool is_new_or_weapon_callout)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_ref *prop_ref = prop_ref_get(prop_ref_index);
	s_actor_object_observation *observation = prop_observation_get_from_ref(prop_ref);
	s_prop_tracking_view *view = prop_ref_view(prop_ref);
	s_ai_prop *prop = prop_get(prop_ref->prop_index);

	// With tracking, first sight counts as new even after hearing the prop.
	if (view && view->first_seen_time == NONE)
	{
		view->first_seen_time = g_game_time_globals->game_time;
		is_new_or_weapon_callout = true;
	}
	if (prop->is_player_controlled && actor->squad_index != NONE)
	{
		s_squad_datum *squad = squad_get(actor->squad_index);
		squad->flags |= k_squad_saw_player_flag;
	}
	if (is_new_or_weapon_callout)
	{
		if (prop_ref->type == _prop_ally_body)
		{
			actor_on_finding_ally_body(actor_index, prop_ref_index);
			return;
		}

		// Classify the sighting before asking the clump whether to speak.
		bool is_seated = false;
		/* From here on is_new_or_weapon_callout tells whether to try the powerful weapon callout.
		   A separate flag changes the generated code. */
		is_new_or_weapon_callout = false;
		bool is_strong = false;
		if (prop_ref->type == _prop_enemy && ((1 << object_header_get(prop_ref->object_index)->type) & k_object_unit_mask) &&
			object_get(prop_ref->object_index)->seat_index != NONE)
		{
			is_seated = true;
		}
		else if (!prop_get(prop_ref->prop_index)->is_player_controlled)
		{
			if (prop_ref->type == _prop_enemy && prop_has_strong_actor(prop_ref_index))
				is_strong = true;
			else if (prop_ref->type == _prop_enemy && observation->vehicle_index == NONE && prop_has_powerful_weapon(prop_ref_index))
				is_new_or_weapon_callout = true;
			else if (actor->alert_state >= k_alert_for_recent_sighting)
				return;
		}

		// A successful weapon callout takes precedence over the other lines.
		bool is_enemy, is_first, should_announce;
		clump_record_enemy_sighting(prop_ref->prop_index, actor->clump_index,
			is_strong || is_new_or_weapon_callout, &is_enemy, &is_first, &should_announce);
		if (is_enemy && !prop_observation_get_from_ref(prop_ref)->has_depleted_body && should_announce)
		{
			if (is_new_or_weapon_callout &&
				ai_dialogue_request_actor_line(_dialogue_powerful_weapon, actor_index, NULL, prop_ref->object_index, NONE))
				return;
			if (is_seated)
				ai_dialogue_request_actor_line(_dialogue_sighting, actor_index, NULL, prop_ref->object_index, NONE);
			else if (is_first)
				ai_dialogue_request_actor_line(_dialogue_first_enemy, actor_index, NULL, prop_ref->object_index, NONE);
			else if (is_strong)
				ai_dialogue_request_actor_line(_dialogue_strong_enemy, actor_index, NULL, prop_ref->object_index, NONE);
			else
				ai_dialogue_request_actor_line(_dialogue_sighting, actor_index, NULL, prop_ref->object_index, NONE);
		}
	}
	else if (view)
	{
		// look_override is the same record as actor.
		s_actor_view *look_override = actor;
		if (look_override->override_priority <= k_default_override_priority)
		{
			look_override->override_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_prop_look_seconds);
			look_override->override_direction_type = _actor_direction_prop;
			look_override->override_target_index = prop_ref_index;
			look_override->override_priority = k_default_override_priority;
		}
		actor_announce_target_reacquired(actor_index, prop_ref_index);
	}
}

// React to a new projectile or a sighting. Otherwise request a one-second look
// toward the unseen prop unless a higher priority override is active.
// A new enemy within surprise distance can prompt retreat even before the actor sees it.
// @retail 0x25ae40
void actor_on_prop_noticed(long actor_index, long prop_ref_index, bool is_new)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_ref *prop_ref = prop_ref_get(prop_ref_index);
	if (is_new && prop_ref->type == _prop_projectile)
		actor_on_projectile_noticed(actor_index, prop_ref_index);
	else if (prop_ref->visual_detection_level > _detection_none)
		actor_on_prop_sighted(actor_index, prop_ref_index, is_new);
	else
	{
		// look_override is the same record as actor.
		s_actor_view *look_override = actor;
		if (look_override->override_priority <= k_default_override_priority)
		{
			look_override->override_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second);
			look_override->override_direction_type = _actor_direction_prop;
			look_override->override_target_index = prop_ref_index;
			look_override->override_priority = k_default_override_priority;
		}
	}
	if (prop_ref->type == _prop_enemy && is_new)
	{
		s_sight_range_settings *settings = (s_sight_range_settings *)actor_get_character_perception_settings(actor_index);
		if (settings && settings->surprise_distance > prop_ref->distance)
		{
			vector3f to_prop;
			vector3d_from_points3d(&actor->position, &prop_observation_get_from_ref(prop_ref)->position, &to_prop);
			actor_raise_surprise_level(k_close_enemy_surprise, actor_index, prop_ref_index, &to_prop);
		}
	}
}

// Disable close approach and try to learn about the shooter if its prop is hostile.
// Otherwise a player can reveal a hostile unit targeted in the last three seconds,
// or an AI shooter at k_alert_for_recent_sighting or higher can reveal its current target.
// source_actor_index is the firing actor or NONE.
// @retail 0x25bcf0
void actor_on_hearing_gunfire(long listener_index, long prop_ref_index, long source_actor_index)
{
	s_prop_ref *prop_ref = NULL;
	if (prop_ref_index != NONE)
		prop_ref = prop_ref_get(prop_ref_index);
	actor_get(listener_index)->is_close_approach_enabled = false;
	// A hostile prop identifies the shooter as the threat.
	if (prop_ref && prop_get(prop_ref->prop_index)->is_hostile)
	{
		actor_update_object_knowledge(listener_index, prop_ref->object_index, _knowledge_heard, prop_ref_index, NONE, NONE);
		return;
	}
	s_actor_view *shooter_actor = NULL;
	if (source_actor_index != NONE)
		shooter_actor = actor_get(source_actor_index);
	s_slot_object_view *shooter;
	if (prop_ref)
		shooter = object_get(prop_ref->object_index);
	else if (shooter_actor)
		shooter = object_get(shooter_actor->unit_index);
	else
		return;
	if (shooter)
	{
		// A player's recorded aim assist target can reveal an enemy for three seconds.
		if (shooter->player_index != NONE)
		{
			s_player_datum *player = PLAYER_DATUM_AT(shooter->player_index);
			if (player->last_shot_target_index != NONE &&
				player->last_shot_target_time + real_to_long(g_game_time_globals->ticks_per_second * k_player_shot_memory_seconds) >= g_game_time_globals->game_time)
			{
				s_object_header_view *target_header = object_header_get(player->last_shot_target_index);
				if ((1 << target_header->type) & k_object_unit_mask)
				{
					s_slot_object_view *unit = (s_slot_object_view *)target_header->object;
					s_actor_view *actor = actor_get(listener_index);
					if (game_is_team_hostile(actor->team, unit->team))
						actor_update_object_knowledge(listener_index, player->last_shot_target_index, _knowledge_heard, NONE, NONE, NONE);
				}
			}
		}
		else if (shooter->actor_index != NONE)
		{
			// From k_alert_for_recent_sighting on, actors share their current target.
			long shooter_actor_index = shooter->actor_index;
			if (!shooter_actor)
				shooter_actor = actor_get(shooter_actor_index);
			if (shooter_actor->alert_state >= k_alert_for_recent_sighting && shooter_actor->current_target_prop_ref_index != NONE)
			{
				long target_prop_ref_index = shooter_actor->current_target_prop_ref_index;
				actor_update_object_knowledge(listener_index, prop_ref_get(target_prop_ref_index)->object_index,
					_knowledge_heard, NONE, shooter_actor_index, target_prop_ref_index);
			}
		}
	}
}
