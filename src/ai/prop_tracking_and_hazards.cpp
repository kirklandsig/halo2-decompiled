// @flags /O2 /arch:SSE /Gr
/* How an actor notices, loses, remembers and forgets the objects around it (its props, see props.h).
   It selects props to track closely and picks one hazard at a time from units, projectiles and vehicles.
   Start at actor_refresh_sight_and_memory, which actor_run_behavior_tick calls before the actor acts.
   Nearby actors on the same team form a clump and share their props. A swarm is one actor with many creatures. */

#include "object_kinds.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "projectile_datum.h"
#include "props.h"
#include "squads.h"
#include "vehicle_tag_definition.h"
#include "actor_datum.h"
#include "unit_record.h"
#include <stdlib.h>
#include "globals.h"
#include "ai_dialogue_requests.h"
#include "prop_tracking_samples.h"
#include "ai_clumps.h"
#include <string.h>
#include "vector_products.h"
#include "object_search_marks.h"
#include "prop_tracking_and_hazards.h"
#include "object_queries.h"
#include "game_allegiances.h"
#include "actor_props.h"
#include "simulation_entity_create.h"
#include "vector_magnitudes.h"
#include "actor_threat_assessment.h"
#include "ai.h"
#include "unit_object_type.h"
#include "swarm_perception.h"
#include "x87_round.h"
#include "unit_animation_control.h"
#include "unit_animation_access.h"
#include "game_time_conversion.h"
#include "actor_behavior.h"
#include "actor_object_knowledge.h"
#include "record_pool.h"
#include "actor_unit_management.h"
#include "character_tag_accessors.h"
#include "ai_clump_iterators.h"
#include "ai_visibility_probes.h"
#include "ai_path_locations.h"
#include "actor_aim_and_gaze.h"
#include "value_limits.h"

enum
{
	k_actor_hazard_size = offsetof(s_actor_view, surprise_level) - offsetof(s_actor_view, hazard_type),
	_dialogue_player_gaze = 0xa3,
	_default_insertion_mode = 0,
	k_hazard_look_priority = 0
};

// Values of s_prop_tracking_view::approach_category
enum
{
	_prop_receding_fast = 0,
	_prop_receding_moderately,
	_prop_receding_slowly,
	_prop_little_radial_motion,
	_prop_approaching_slowly,
	_prop_approaching_moderately,
	_prop_approaching_fast
};

enum
{
	k_minimum_sight_check_threshold = 1,
	k_target_sight_bonus = 25,
	// What each tick takes from memory_remaining_ticks, for the current target and for other props
	k_target_memory_decay = 0,
	k_other_memory_decay = 1,
	k_target_memory_decay_after_search = 2,
	k_other_memory_decay_after_search = 3,
	k_squad_blind_flag = 1
};

#define k_hazard_distance_margin 10.0f
#define k_vehicle_hazard_minimum_speed 0.2f
#define k_vehicle_hazard_entry_speed_squared 1.0f
#define k_damaged_vehicle_range 13.5f
#define k_damaged_vehicle_radius 3.5f
#define k_hazard_look_seconds 2.0f
#define k_player_gaze_range 3.0f
#define k_player_contact_range 25.0f
#define k_body_recognition_delay_seconds 5.0f
#define k_unreachable_timeout_seconds 5.0f
#define k_slow_speed 0.1f
#define k_moderate_speed 0.5f
#define k_fast_speed 1.0f
#define k_approach_seconds 0.2f
#define k_close_distance 1.0f
#define k_medium_distance 6.0f
#define k_far_distance 10.0f
#define k_distant_distance 30.0f
#define k_lost_sight_grace_seconds 0.33f
#define k_lost_sight_grace_distance_squared 1.0f
#define k_position_check_seconds 1.5f
#define k_scatter_position_check_seconds 10.0f

bool __stdcall actor_consider_vehicle_hazard(long actor_index, long prop_ref_index);
bool __stdcall actor_consider_unit_hazard(long actor_index, long prop_ref_index);
__declspec(noinline) long unit_animation_get_overlay_name(long object_index);

// Updates the actor's current hazard and the sphere around its predicted path.
// If a projectile sticks to the actor, requests a callout, rules out a dive and queues the flee projectile
// and threat aggression behaviors.
// Drops the hazard if its object or prop reference is gone. Moving vehicles can slow down
// below the entry speed before the actor stops avoiding them.
// @retail 0x265680
void __stdcall actor_update_tracked_hazard(long actor_index)
{
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
	if (actor->hazard_type <= _hazard_none)
		return;
	s_object_common_datum *object = (s_object_common_datum *)object_try_get(actor->hazard_object_index, NONE);
	if (!object)
	{
		actor->hazard_type = _hazard_none;
		return;
	}
	point3f &position = actor->hazard_position;
	object_get_world_position(actor->hazard_object_index, &position);
	vector3f &velocity = actor->hazard_velocity;
	velocity = object->linear_velocity;
	point3f &midpoint = actor->hazard_midpoint;
	// The midpoint distance still uses the previous prediction.
	s_actor_perception_origin context;
	if (actor_get_perception_origin(actor_index, &context, &position))
	{
		vector3f offset;
		vector3d_from_points3d(&context.position, &position, &offset);
		actor->hazard_distance = (real)sqrt(length_sq3f(&offset));
		real dx = midpoint.x - context.position.x;
		real dy = midpoint.y - context.position.y;
		real dz = midpoint.z - context.position.z;
		actor->hazard_midpoint_distance_squared = dx * dx + dy * dy + dz * dz;
	}
	// The sphere covers the segment from the current position to the predicted one.
	point3f &prediction = actor->predicted_hazard_position;
	prediction.x = velocity.i * k_hazard_prediction_seconds + position.x;
	prediction.y = velocity.j * k_hazard_prediction_seconds + position.y;
	prediction.z = velocity.k * k_hazard_prediction_seconds + position.z;
	point3f const *origin = &actor->hazard_position;
	point3f_midpoint(origin, &prediction, &midpoint);
	vector3f offset;
	vector3d_from_points3d(&actor->hazard_midpoint, &position, &offset);
	actor->hazard_bounds_radius = (real)sqrt(length_sq3f(&offset)) + actor->hazard_radius;
	s_record_pool *references = g_prop_references;
	byte *reference = record_pool_lookup(references, actor->hazard_prop_ref_index);
	if (!reference)
	{
		actor->hazard_type = _hazard_none;
		return;
	}
	// Only the projectile case uses this view of the shared object storage.
	s_projectile *projectile = (s_projectile *)object;
	bool driver_perceived = false;
	bool attached = false;
	// Both prop state tests use 16-bit loads to match the original's code. Reading the field directly widens them.
	bool perceived = *(short *)(reference + (long)offsetof(s_prop_ref, state)) >= _prop_perceived &&
		*(short *)(reference + (long)offsetof(s_prop_ref, state)) <= _prop_just_lost;
	switch (actor->hazard_type)
	{
	case _hazard_projectile:
		if (actor->unit_index != NONE && object->parent_index == actor->unit_index)
			attached = true;
		// An unknown detonation time gives a tick count of NONE.
		if (projectile->lifetime_fraction > 0.0f && projectile->lifetime_step > 0.0f)
			actor->hazard_ticks =
				(short)real_to_long((1.0f - projectile->lifetime_fraction) / projectile->lifetime_step);
		else
			actor->hazard_ticks = NONE;
		// The actor requests a callout once when the projectile sticks to it.
		if (attached && !actor->is_hazard_attached)
			ai_dialogue_request_actor_line(_dialogue_projectile_attached, actor_index, NULL, actor->hazard_object_index, NONE);
		break;
	case _hazard_damaged_vehicle:
		{
			short remaining_ticks = NONE;
			if (object_has_pending_region_damage(actor->hazard_object_index, &remaining_ticks))
				actor->hazard_ticks = remaining_ticks;
			else
			{
				actor->hazard_ticks = NONE;
				actor->hazard_type = _hazard_none;
			}
		}
		break;
	case _hazard_moving_vehicle:
		{
			vector3f const &velocity_now = object->linear_velocity;
			s_vehicle_tag_definition *definition =
				(s_vehicle_tag_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
			if (k_vehicle_hazard_minimum_speed * k_vehicle_hazard_minimum_speed >
				velocity_now.i * velocity_now.i + velocity_now.j * velocity_now.j + velocity_now.k * velocity_now.k ||
				actor->hazard_distance > definition->object.cull_radius + k_hazard_distance_margin)
				actor->hazard_type = _hazard_none;
			else if (perceived)
				goto finished;
			// Seeing the driver also counts as seeing the vehicle.
			// Vehicles store their driver in the unit part of the object.
			else if (((s_unit_record *)object)->driver_index != NONE)
			{
				long driver_ref_index = actor_find_known_prop(actor_index, ((s_unit_record *)object)->driver_index);
				if (driver_ref_index != NONE)
				{
					byte *driver_reference = references->data + (driver_ref_index & k_record_pool_index_mask)
						* (long)sizeof(s_prop_ref);
					perceived = *(short *)(driver_reference + (long)offsetof(s_prop_ref, state)) >= _prop_perceived &&
						*(short *)(driver_reference + (long)offsetof(s_prop_ref, state)) <= _prop_just_lost;
					driver_perceived = perceived;
				}
			}
		}
		break;
	case _hazard_unit:
		if (unit_animation_get_name(actor->hazard_object_index) == _animation_death_grounded)
		{
			real duration;
			real elapsed = unit_animation_get_elapsed_time(actor->hazard_object_index, &duration);
			actor->hazard_ticks = (short)game_time_seconds_to_ticks(duration - elapsed);
		}
		else
			actor->hazard_ticks = NONE;
		break;
	}
	if (!perceived)
	{
		// This branch is unreachable. Seeing the driver also sets perceived.
		if (driver_perceived && actor->override_priority <= k_hazard_look_priority)
		{
			actor->override_ticks =
				(short)real_to_long((real)g_game_time_globals->ticks_per_second * k_hazard_look_seconds);
			actor->override_direction_type = _actor_direction_hazard;
			actor->override_priority = k_hazard_look_priority;
		}
		// The actor tracks friendly, self-fired or attached hazards even out of sight.
		if (actor->hazard_allegiance != _hazard_hostile_or_unassigned || attached)
			actor_update_object_knowledge(actor_index, actor->hazard_object_index, _knowledge_silent,
				actor->hazard_prop_ref_index, NONE, NONE);
	}
finished:
	actor->is_hazard_attached = attached;
	if (attached)
	{
		// Diving cannot carry the actor away from a projectile stuck to it.
		actor->can_dive = false;
		actor_behavior_queue_request(actor_index, _behavior_threat_aggression, k_flee_request_ticks,
			k_flee_request_priority, _behavior_top, NONE, _default_insertion_mode);
		actor_behavior_queue_request(actor_index, _behavior_flee_projectile, k_flee_request_ticks,
			k_flee_request_priority, _behavior_top, NONE, _default_insertion_mode);
	}
}

// Considers a nearby projectile as a hazard, replacing a unit hazard or a farther projectile.
// The actor can follow its own and friendly projectiles even after losing sight.
// @retail 0x265050
void actor_consider_projectile_hazard(long actor_index, long prop_ref_index)
{
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
	s_prop_ref *reference = prop_ref_get(prop_ref_index);
	long object_index = reference->object_index;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	// The tag address and the hazard fields are reached by offset to match the original's code.
	// Direct access changes the surrounding loads.
	s_projectile_definition *definition = *(s_projectile_definition **)((byte *)g_tag_instances +
		(object->definition_index & k_tag_index_mask) * (long)sizeof(s_tag_instance) + (long)offsetof(s_tag_instance, bytes));
	if (definition->hazard_radius + k_hazard_distance_margin > reference->distance)
	{
		short current_type = actor->hazard_type;
		if (current_type < _hazard_projectile || (current_type == _hazard_projectile &&
			actor->hazard_object_index != object_index &&
			actor->hazard_distance > reference->distance))
		{
			long owner_index = NONE;
			memset((byte *)actor + (long)offsetof(s_actor_view, hazard_type), 0, k_actor_hazard_size);
			actor->hazard_type = _hazard_projectile;
			actor->hazard_object_index = reference->object_index;
			actor->hazard_radius = definition->hazard_radius;
			actor->hazard_allegiance = _hazard_hostile_or_unassigned;
			actor->hazard_prop_ref_index = prop_ref_index;
			if (object->owner_object_index != NONE)
			{
				s_unit_record *owner = (s_unit_record *)object_try_get(object->owner_object_index, NONE);
				if (owner && ((1 << owner->object_type) & k_object_unit_mask))
				{
					owner_index = object->owner_object_index;
					long unit_index = actor->unit_index;
					if (unit_index != NONE && owner_index == unit_index)
						actor->hazard_allegiance = _hazard_own;
					else if (!game_is_team_hostile(actor->team, owner->team))
						actor->hazard_allegiance = _hazard_friendly;
				}
			}
			actor->hazard_owner_index = owner_index;
			actor_set_dive_eligibility(actor_index, prop_ref_index);
		}
	}
}

// Checks whether a nearby nonhostile player is looking at the actor and requests a remark at the first glance.
// Actors sharing a prop share that acknowledgment. Each then tracks whether the player stares directly at it.
// Also records contact with a tracked player, hostile or not, whose recorded position is less than 25 units
// away and whose threat level is at least _threat_remembered. This contact delays cleanup of the actor's clump.
// @retail 0x264940
void actor_update_player_gaze(long actor_index, long prop_ref_index)
{
	// The gaze and clump fields are read by offset to match the original's code.
	// Direct field access changes this routine and its caller.
	byte *actor = g_actors->data + (actor_index & k_record_pool_index_mask) * (long)sizeof(s_actor_view);
	s_prop_ref *reference = prop_ref_get(prop_ref_index);
	s_ai_prop *prop = prop_get(reference->prop_index);
	actor[offsetof(s_actor_view, watched_by_player)] = false;
	if (!prop->hostile_flag &&
		k_player_gaze_range > reference->distance && reference->visual_detection_level >= _detection_high)
	{
		long object_index = reference->object_index;
		point3f position;
		object_get_world_position(object_index, &position);
		vector3f facing;
		unit_get_aim_direction(object_index, &facing);
		vector3f direction;
		direction.i = position.x - *(real *)(actor + (long)offsetof(s_actor_view, position.x));
		direction.j = position.y - *(real *)(actor + (long)offsetof(s_actor_view, position.y));
		direction.k = position.z - *(real *)(actor + (long)offsetof(s_actor_view, position.z));
		if (vector3f_normalize_get_length(&direction) == 0.0f)
			direction = *g_real_math_forward3d;
		short category = (short)prop_classify_facing(&direction, &facing, reference->distance);
		if (!prop->was_gaze_acknowledged)
		{
			if (category <= _facing_toward)
			{
				ai_dialogue_request_actor_line(_dialogue_player_gaze, actor_index, NULL, object_index, NONE);
				prop->was_gaze_acknowledged = true;
				*(short *)(actor + (long)offsetof(s_actor_view, player_gaze_ticks)) = 0;
			}
		}
		else
		{
			s_unit_record *player_unit = UNIT_RECORD_AT(reference->object_index);
			if (player_unit->controlling_player != NONE)
			{
				// Only a direct stare keeps the timer running for later remarks.
				if (category <= _facing_directly)
				{
					actor[offsetof(s_actor_view, watched_by_player)] = true;
					*(short *)(actor + (long)offsetof(s_actor_view, watching_player_index)) =
						ai_player_index_get(player_unit->controlling_player);
				}
				else
				{
					actor[offsetof(s_actor_view, watched_by_player)] = false;
					*(short *)(actor + (long)offsetof(s_actor_view, watching_player_index)) = NONE;
					*(short *)(actor + (long)offsetof(s_actor_view, player_gaze_ticks)) = 0;
				}
			}
		}
	}
	// A nearby player can count as contact even when looking away.
	long clump_index = *(long *)(actor + (long)offsetof(s_actor_view, clump_index));
	if (clump_index != NONE && reference->tracking_index != NONE)
	{
		byte *tracking = g_prop_trackings->data +
			(reference->tracking_index & k_record_pool_index_mask) * (long)sizeof(s_prop_tracking);
		if (tracking && tracking + (long)offsetof(s_prop_tracking, view) &&
			((s_prop_tracking *)tracking)->view.threat_level >= _threat_remembered &&
			k_player_contact_range > reference->distance)
			clump_record_player_contact(clump_index);
	}
}

// Updates the distance to a prop, checks for hazards and scores the prop if the actor tracks it.
// A sleeping actor does nothing. The distance and the danger can come from an old observation.
// Motion categories change only for a tracked prop, and only when detection, recent sight or force
// allows a new observation. A swarm reference can switch to another creature.
// @retail 0x264330
void __stdcall prop_ref_update_tracking(long actor_index, long prop_ref_index, s_actor_perception_origin *context,
	s_prop_motion_sample *motion, bool force)
{
	s_actor_view *actor = (s_actor_view *)(g_actors->data +
		(actor_index & k_record_pool_index_mask) * (long)sizeof(s_actor_view));
	if (!actor->awake_flag)
		return;
	s_prop_ref *reference = prop_ref_get(prop_ref_index);
	s_object_common_datum *object = OBJECT_DATUM_AT(reference->object_index);
	s_ai_prop *prop = prop_get(reference->prop_index);
	s_unit_record *unit = NULL;
	s_prop_tracking_view *view = NULL;
	bool can_refresh_observation = false;
	long time = g_game_time_globals->game_time;
	if ((1 << object->object_type) & k_object_unit_mask)
		unit = (s_unit_record *)object;
	// Sampling continues briefly after sight is lost. Later updates require detection or an explicit request.
	if ((reference->state >= _prop_perceived && reference->state <= _prop_just_lost) || force ||
		(reference->state >= _prop_perceived && reference->detection_level > _detection_none))
		can_refresh_observation = true;
	// An unseen enemy can still become a body after the delay.
	if (reference->state >= _prop_perceived && reference->state <= _prop_just_lost)
		reference->type = prop->type;
	else if (reference->type != prop->type && unit && prop->type == _prop_enemy_body &&
		(real)(time - unit->death_time) * g_game_time_globals->seconds_per_tick > k_body_recognition_delay_seconds)
		reference->type = _prop_enemy_body;
	// Update the actor's private observation when it has a tracking record.
	// Otherwise allies and projectiles share one observation per tick across actors.
	s_actor_object_observation *state = NULL;
	if (reference->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(reference->tracking_index);
		state = &tracking->observation;
		view = &tracking->view;
	}
	else if (g_ai_prop_types_table[prop->type].observation_mode == _prop_observation_each_tick &&
		g_game_time_globals->game_time > prop->observation.sample_ticks)
		state = &prop->observation;
	if (state && can_refresh_observation)
	{
		if (view && prop->swarm_flag && prop->actor_index != NONE)
		{
			s_actor_view *other =
				(s_actor_view *)(g_actors->data + (prop->actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
			long target = swarm_choose_tracked_creature(other->swarm_index,
				context, reference->object_index);
			if (target != reference->object_index)
				reference->object_index = target;
		}
		prop_observation_update_from_object(state, reference->object_index, reference->recent_event_type, motion);
	}
	// Tracked props also need a direction for the approach and facing tests.
	s_actor_object_observation *known_state = prop_observation_get_from_ref(reference);
	if (view)
	{
		vector3f *direction = &view->direction_to_object;
		direction->i = known_state->position.x - context->position.x;
		direction->j = known_state->position.y - context->position.y;
		direction->k = known_state->position.z - context->position.z;
		reference->distance = vector3f_normalize_get_length(direction);
		if (reference->distance == 0.0f)
			*direction = *g_real_math_forward3d;
		if (view->unreachable_time != NONE &&
			view->unreachable_time +
				real_to_long((real)g_game_time_globals->ticks_per_second * k_unreachable_timeout_seconds) < time)
			prop_mark_unreachable(prop_ref_index, actor_index, false);
	}
	else
	{
		real x = known_state->position.x - context->position.x;
		real y = known_state->position.y - context->position.y;
		real z = known_state->position.z - context->position.z;
		reference->distance = (real)sqrt(z * z + y * y + x * x);
	}
	if (view && can_refresh_observation)
	{
		vector3f *direction = &view->direction_to_object;
		vector3f velocity;
		object_root_read_velocities(reference->object_index, &velocity, NULL);
		real speed = (real)sqrt(velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k);
		s_prop_tracking_view *categories = view;
		// The speed category is stored at a byte offset to match the original's code.
		// Field stores change this routine and its caller.
		if (speed < k_slow_speed)
			((byte *)categories)[offsetof(s_prop_tracking_view, speed_category)] = _prop_speed_still;
		else if (speed < k_moderate_speed)
			((byte *)categories)[offsetof(s_prop_tracking_view, speed_category)] = _prop_speed_slow;
		else if (speed < k_fast_speed)
			((byte *)categories)[offsetof(s_prop_tracking_view, speed_category)] = _prop_speed_moderate;
		else
			((byte *)categories)[offsetof(s_prop_tracking_view, speed_category)] = _prop_speed_fast;
		// Only sustained motion toward the actor counts as an approach.
		real approach = 0.0f - (direction->k * velocity.k + direction->j * velocity.j + direction->i * velocity.i);
		if (approach < -k_fast_speed)
			categories->approach_category = _prop_receding_fast;
		else if (approach < -k_moderate_speed)
			categories->approach_category = _prop_receding_moderately;
		else if (approach < -k_slow_speed)
			categories->approach_category = _prop_receding_slowly;
		else if (approach < k_slow_speed)
			categories->approach_category = _prop_little_radial_motion;
		else if (approach < k_moderate_speed)
			categories->approach_category = _prop_approaching_slowly;
		else if (approach < k_fast_speed)
			categories->approach_category = _prop_approaching_moderately;
		else
			categories->approach_category = _prop_approaching_fast;
		if ((char)categories->approach_category < _prop_approaching_slowly)
		{
			view->is_approaching = false;
			view->approach_ticks = 0;
		}
		else
		{
			++view->approach_ticks;
			if (view->approach_ticks >= real_to_long((real)g_game_time_globals->ticks_per_second * k_approach_seconds))
			{
				view->approach_ticks = g_game_time_globals->ticks_per_second;
				view->is_approaching = true;
			}
		}
		if (reference->distance < k_close_distance)
			categories->distance_category = _prop_distance_immediate;
		else if (reference->distance < k_medium_distance)
			categories->distance_category = _prop_distance_close;
		else if (reference->distance < k_far_distance)
			categories->distance_category = _prop_distance_medium;
		else if (reference->distance < k_distant_distance)
			categories->distance_category = _prop_distance_far;
		else
			categories->distance_category = _prop_distance_distant;
		vector3f facing;
		if (unit)
			unit_get_aim_direction(reference->object_index, &facing);
		else
			facing = object->forward;
		view->facing_category = (char)prop_classify_facing(direction, &facing, reference->distance);
	}
	// The actor checks the vehicle for danger even when it sampled only the driver.
	if (known_state->drives_collision_hazard)
	{
		long vehicle_ref_index = actor_resolve_object_prop(known_state->vehicle_index, actor_index, false);
		if (vehicle_ref_index != NONE)
		{
			s_prop_ref *vehicle_ref = prop_ref_get(vehicle_ref_index);
			point3f position;
			object_get_world_position(vehicle_ref->object_index, &position);
			real x = position.x - context->position.x;
			real y = position.y - context->position.y;
			real z = position.z - context->position.z;
			vehicle_ref->distance = (real)sqrt(z * z + y * y + x * x);
			actor_consider_vehicle_hazard(actor_index, vehicle_ref_index);
		}
	}
	else if (unit && (known_state->has_just_died ||
		unit_animation_get_overlay_name(reference->object_index) == _animation_melee))
		actor_consider_unit_hazard(actor_index, prop_ref_index);
	else if (reference->type == _prop_projectile)
		actor_consider_projectile_hazard(actor_index, prop_ref_index);
	else if (reference->type == _prop_vehicle_without_actor)
		actor_consider_vehicle_hazard(actor_index, prop_ref_index);
	if (prop->player_controlled_flag)
		actor_update_player_gaze(actor_index, prop_ref_index);
	if (view)
		view->target_score = actor_score_target(actor_index, prop_ref_index);
}

void __stdcall actor_select_tracked_props(long actor_index);
void __stdcall prop_ref_update_awareness(long actor_index, long prop_ref_index,
	s_actor_perception_origin *sample, s_prop_motion_sample *motion);

// Updates what the actor perceives and remembers about each prop. When sight checks are enabled,
// the first prop to meet the threshold gets the only chance at a full test this tick.
// Unchecked props gain priority according to their type. The current target gets a bonus.
// The highest remaining priority sets the next threshold, with a minimum of 1.
// The test can check both the object and its last known position.
// A failed sample or an exemption from perception tests still uses that chance.
// @retail 0x262ba0
void actor_refresh_sight_and_memory(long actor_index)
{
	s_actor_prop_view *actor = actor_prop_view_get(actor_index);
	short next_threshold = k_minimum_sight_check_threshold;
	bool sight_check_used = false;
	if (actor->is_tracking_update_due)
		actor_select_tracked_props(actor_index);
	actor_update_tracked_hazard(actor_index);
	s_iterator iterator;
	actor_prop_iterator_begin(actor_index, &iterator);
	s_prop_ref *node;
	do
	{
		node = (s_prop_ref *)actor_prop_iterator_step(&iterator);
		if (node)
		{
			bool use_sample = false;
			bool full_sight_check = false;
			short old_state = node->state;
			s_actor_perception_origin sample;
			s_prop_motion_sample motion;
			prop_ref_tick_timers(node);
			// Unchecked props gain priority, especially the current target.
			if (!sight_check_used &&
				node->sight_check_priority >= actor->sight_check_threshold && actor->can_run_sight_check)
			{
				use_sample = true;
				full_sight_check = true;
				node->sight_check_priority = k_prop_no_priority;
				sight_check_used = true;
			}
			else
			{
				node->sight_check_priority += g_ai_prop_types_table[node->type].sight_priority_increment;
				if (iterator.index == actor->current_target_prop_ref_index)
					node->sight_check_priority += k_target_sight_bonus;
			}
			if (node->sight_check_priority > next_threshold)
				next_threshold = node->sight_check_priority;
			// Sample the target even if another prop got this tick's sight check.
			if (iterator.index == actor->current_target_prop_ref_index)
			{
				node->tracking_priority = k_prop_high_priority;
				use_sample = true;
			}
			if (use_sample)
			{
				prop_sample_object_motion(node->object_index, &motion);
				if (actor_get_perception_origin(actor_index, &sample, &motion.position))
				{
					if (full_sight_check && prop_ref_can_test_perception(node))
						prop_ref_update_awareness(actor_index, iterator.index, &sample, &motion);
				}
				else
					use_sample = false;
			}
			real notice_increment;
			switch (node->state)
			{
			// Shared awareness can bypass the usual wait for notice_progress to reach 1.
			case _prop_unnoticed:
				if (prop_get(node->prop_index)->awareness_state == _prop_perceived &&
					g_ai_prop_types_table[node->type].observation_mode == _prop_shared_observation)
				{
					actor_notice_prop(actor_index, iterator.index, k_prop_no_priority);
					node->notice_progress = 1.0f;
				}
				else if (node->detection_level > _detection_none)
				{
					notice_increment = actor_get_prop_notice_increment(actor_index, iterator.index, node->detection_level);
					node->notice_progress += notice_increment;
					if (node->notice_progress >= 1.0f)
					{
						actor_notice_prop(actor_index, iterator.index, k_prop_no_priority);
						if (node->visual_detection_level < _detection_faint && prop_ref_can_be_remembered(node))
							actor_remember_prop(iterator.index);
						node->notice_progress = 1.0f;
					}
				}
				else
					node->notice_progress = 0.0f;
				break;
			// Losing sight again interrupts reacquisition.
			case _prop_being_reacquired:
				if (!node->visual_detection_level)
				{
					actor_remember_prop(iterator.index);
					node->notice_progress = 0.0f;
				}
				else
				{
					notice_increment = actor_get_prop_notice_increment(actor_index, iterator.index, node->detection_level);
					node->notice_progress += notice_increment;
					if (node->notice_progress >= 1.0f)
						actor_notice_prop(actor_index, iterator.index, NONE);
				}
				break;
			// A brief loss of sight need not send the actor searching.
			case _prop_just_lost:
				if (prop_ref_can_be_remembered(node))
				{
					if (node->visual_detection_level > _detection_none)
						actor_notice_prop(actor_index, iterator.index, NONE);
					else
					{
						s_prop_tracking_view *view = NULL;
						if (node->tracking_index != NONE)
						{
							s_prop_tracking *tracking = tracking_get(node->tracking_index);
							if (tracking)
								view = &tracking->view;
						}
						point3f position;
						object_get_world_position(node->object_index, &position);
						// Horizontal movement away from the last sampled position ends the grace period early.
						if (view && view->lost_sight_grace_ticks)
						{
							point3f const *known = &prop_observation_get_from_ref(node)->position;
							real dx = known->x - position.x;
							real dy = known->y - position.y;
							if (dx * dx + dy * dy > k_lost_sight_grace_distance_squared)
								actor_remember_prop(iterator.index);
						}
						else
							actor_remember_prop(iterator.index);
					}
				}
				else
				{
					actor_on_prop_reference_removed(actor_index, iterator.index);
					actor_forget_prop(iterator.index, actor_index);
				}
				break;
			// Only props worth remembering get a grace period.
			case _prop_perceived:
				if (!node->visual_detection_level && prop_ref_can_test_perception(node))
				{
					if (prop_ref_can_be_remembered(node))
					{
						s_prop_tracking_view *view = prop_view_get_from_ref(node);
						node->state = _prop_just_lost;
						if (view)
							view->lost_sight_grace_ticks =
								(short)real_to_long(g_game_time_globals->ticks_per_second * k_lost_sight_grace_seconds);
					}
					else
						actor_forget_prop(iterator.index, actor_index);
				}
				break;
			case _prop_remembered:
				if (prop_ref_can_be_remembered(node))
				{
					s_prop_tracking_view *view = prop_view_get_by_index(iterator.index);
					if (view && !view->is_last_position_checked)
					{
						// With a positive scatter distance, keep checking the last known position longer.
						real check_seconds = k_position_check_seconds;
						s_character_weapon_settings *properties =
							(s_character_weapon_settings *)actor_get_current_weapon_settings(actor_index);
						if (properties && properties->scatter_distance > 0.0f)
							check_seconds = k_scatter_position_check_seconds;
						if (view->last_position_detection >= _detection_clear)
						{
							view->position_check_ticks++;
							if (view->position_check_ticks * g_game_time_globals->seconds_per_tick >= check_seconds)
								view->is_last_position_checked = true;
						}
						else
							view->position_check_ticks = 0;
					}
					if (node->visual_detection_level > _detection_none)
					{
						node->state = _prop_being_reacquired;
						node->notice_progress = 0.0f;
					}
					else if (view)
					{
						// Once the search ends, the target starts fading from memory and other
						// props fade faster.
						view->memory_remaining_ticks -= iterator.index == actor->current_target_prop_ref_index ?
							(view->is_search_complete ? k_target_memory_decay_after_search : k_target_memory_decay) :
							(view->is_search_complete ? k_other_memory_decay_after_search : k_other_memory_decay);
						if (view->memory_remaining_ticks < 0)
						{
							actor_on_prop_reference_removed(actor_index, iterator.index);
							actor_forget_prop(iterator.index, actor_index);
						}
					}
				}
				else
				{
					actor_on_prop_reference_removed(actor_index, iterator.index);
					actor_forget_prop(iterator.index, actor_index);
				}
				break;
			}
			// A change of awareness can change the target score even without a new sample.
			if (old_state != node->state)
			{
				s_prop_tracking_view *view = prop_view_get_from_ref(node);
				if (view)
					view->target_score = actor_score_target(actor_index, iterator.index);
			}
			if (use_sample)
				prop_ref_update_tracking(actor_index, iterator.index, &sample, &motion, false);
			if (prop_observation_get_by_index(iterator.index)->has_perception_update && node->state >= _prop_perceived)
				prop_announce_allegiance_change(iterator.index, actor_index);
		}
	}
	while (node);
	// Recent sightings count as threats. Perception, just-lost contact or a recent hit resets the timer.
	if (actor_get_target_threat_level((s_actor_view *)actor) >= _threat_recently_seen)
		actor->has_detected_threat = true;
	if (actor_get_target_threat_level((s_actor_view *)actor) >= _threat_perceived)
		actor->low_threat_ticks = 0;
	else if (actor->low_threat_ticks != NONE)
		actor->low_threat_ticks++;
	actor->sight_check_threshold = next_threshold;
}

// Selects the props the actor tracks closely by their shared priorities.
// Tracked props need positive priority to stay on the list. An untracked prop the actor
// has noticed can enter with zero priority, even if the actor has since lost sight of it.
// @retail 0x263210
void __stdcall actor_select_tracked_props(long actor_index)
{
	s_iterator iterator;
	actor_prop_iterator_begin(actor_index, &iterator);
	short count = 0;
	short active_count = 0;
	short current = 0;
	bool reclaimed = false;
	s_tracking_candidate candidates[k_clump_prop_limit];
	s_prop_motion_sample motion;
	s_actor_perception_origin sample;
	s_actor_prop_view *actor = actor_prop_view_get(actor_index);
	// The marks distinguish tracked objects from new candidates.
	++g_object_search_marks.stamp;
	g_object_search_marks.active = true;
	long *tracked = actor->tracked_prop_ref_indices;
	long slots_remaining = k_actor_tracked_prop_limit;
	do
	{
		long index = *tracked;
		if (index != NONE)
		{
			s_prop_ref *reference = (s_prop_ref *)datum_get_inlined(g_prop_references, index);
			if (reference && reference->tracking_index != NONE)
			{
				long absolute_index = reference->object_index & k_object_pool_index_mask;
				if (g_object_search_marks.marks[absolute_index] != g_object_search_marks.stamp)
					g_object_search_marks.marks[absolute_index] = g_object_search_marks.stamp;
				short priority = prop_get(reference->prop_index)->shared_priority;
				reference->tracking_priority = priority;
				if (priority > k_prop_no_priority &&
					g_ai_prop_types_table[reference->type].tracking_mode == _prop_track_by_priority)
				{
					candidates[count].prop_ref_index = index;
					candidates[count].priority = priority;
					count++;
				}
				else
					prop_tracking_release(actor_index, index);
			}
			else
				*tracked = NONE;
		}
		tracked++;
	}
	while (--slots_remaining);
	s_prop_ref *reference;
	// New candidates have no tracking slot yet.
	while ((reference = (s_prop_ref *)actor_prop_iterator_step(&iterator)) != NULL)
	{
		if (reference->state >= _prop_perceived)
		{
			long absolute_index = reference->object_index & k_object_pool_index_mask;
			if (g_object_search_marks.marks[absolute_index] != g_object_search_marks.stamp)
			{
				g_object_search_marks.marks[absolute_index] = g_object_search_marks.stamp;
				short priority = prop_get(reference->prop_index)->shared_priority;
				reference->tracking_priority = priority;
				if (g_ai_prop_types_table[reference->type].tracking_mode == _prop_track_by_priority &&
					count < k_clump_prop_limit)
				{
					candidates[count].prop_ref_index = iterator.index;
					candidates[count].priority = priority;
					count++;
				}
			}
		}
	}
	g_object_search_marks.active = false;
	// Priority decides which candidates fit when there are too few slots.
	if (count > k_actor_tracked_prop_limit)
		qsort(candidates, count, sizeof(s_tracking_candidate), prop_tracking_compare_priority);
	while (active_count < k_actor_tracked_prop_limit && current < count)
	{
		long index = candidates[current].prop_ref_index;
		s_prop_ref *reference = prop_ref_get(index);
		if (reference->tracking_index == NONE)
		{
			reference->tracking_index = record_pool_allocate(g_prop_trackings);
			// Each selection gets one attempt to reclaim inactive records.
			if (reference->tracking_index == NONE && !reclaimed)
			{
				if (prop_tracking_reclaim_inactive())
					reference->tracking_index = record_pool_allocate(g_prop_trackings);
				reclaimed = true;
			}
			if (reference->tracking_index != NONE)
			{
				s_prop_tracking *tracking = tracking_get(reference->tracking_index);
				prop_observation_initialize(&tracking->observation);
				prop_view_initialize(&tracking->view);
				prop_sample_object_motion(reference->object_index, &motion);
				s_actor_view *actor_record =
					(s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
				// A swarm observes from its nearest creature.
				bool sampled = true;
				if (actor_record->is_swarm && actor_record->swarm_index != NONE)
					sampled = swarm_sample_nearest_creature(actor_record->swarm_index, &motion.position,
						&sample);
				else
					// The observer sample runs from head_position through velocity.
					memcpy(&sample, &actor_record->head_position, sizeof(sample));
				if (sampled)
				{
					prop_ref_update_tracking(actor_index, index, &sample, &motion, false);
				}
			}
		}
		if (reference->tracking_index != NONE)
			actor->tracked_prop_ref_indices[active_count++] = index;
		current++;
	}
	// Unused slots become empty and the actor forgets displaced props.
	for (; active_count < k_actor_tracked_prop_limit; active_count++)
		actor->tracked_prop_ref_indices[active_count] = NONE;
	for (; current < count; current++)
	{
		long index = candidates[current].prop_ref_index;
		if (prop_ref_get(index)->tracking_index != NONE)
			actor_forget_prop(index, actor_index);
	}
}

// Combines sight, sound and recent events to rate how well the actor detects the prop.
// A mounted weapon in a vehicle takes the driver's detection levels instead.
// For a tracked prop, the actor records the last contact and updates its target and interest scores.
// @retail 0x264b50
void __stdcall prop_ref_update_awareness(long actor_index, long prop_ref_index,
	s_actor_perception_origin *sample, s_prop_motion_sample *motion)
{
	s_actor_view *actor = actor_get(actor_index);
	if (!actor->awake_flag)
		return;
	s_squad_datum *squad;
	if (actor->squad_index == NONE)
		squad = NULL;
	else
		squad = (s_squad_datum *)(g_squads->data + (actor->squad_index & k_record_pool_index_mask) * (long)sizeof(s_squad_datum));
	s_prop_ref *reference = prop_ref_get(prop_ref_index);
	s_prop_tracking_view *view = NULL;
	if (reference->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(reference->tracking_index);
		if (tracking)
			view = &tracking->view;
	}
	s_ai_prop *prop = prop_get(reference->prop_index);
	s_object_common_datum *object = OBJECT_DATUM_AT(reference->object_index);
	long now = g_game_time_globals->game_time;
	s_object_common_datum *biped = NULL;
	bool suppressed = (squad &&
		(squad->flags_low & k_squad_blind_flag)) || actor->activity_mode == _activity_low || actor->blind_flag;
	bool is_target = actor->current_target_prop_ref_index == prop_ref_index;
	if (object->object_type == _object_kind_biped)
		biped = object;
	// Mounted weapons use their driver's perceptions, or none if the driver has no matching prop.
	if (actor->behavior_class == _behavior_class_mounted_weapon && actor->vehicle_index != NONE)
	{
		s_unit_record *vehicle = UNIT_RECORD_AT(actor->vehicle_index);
		long driver_index = vehicle->driver_index;
		long driver_ref_index = NONE;
		if (driver_index != NONE && driver_index != actor->unit_index)
		{
			s_unit_record *driver = (s_unit_record *)OBJECT_DATUM_AT(driver_index);
			if (driver->actor_index != NONE)
				driver_ref_index = actor_resolve_object_prop(reference->object_index, driver->actor_index, false);
		}
		if (driver_ref_index != NONE)
		{
			// The driver can detect a prop without tracking it.
			s_prop_ref *driver_ref = prop_ref_get(driver_ref_index);
			s_prop_tracking_view *driver_view = prop_view_get_from_ref(driver_ref);
			reference->detection_level = driver_ref->detection_level;
			reference->visual_detection_level = driver_ref->visual_detection_level;
			if (view)
			{
				if (driver_view)
				{
					view->visibility = driver_view->visibility;
					view->auditory_detection_level = driver_view->auditory_detection_level;
					view->event_detection_level = driver_view->event_detection_level;
					view->last_position_detection = driver_view->last_position_detection;
					view->last_position_visibility = driver_view->last_position_visibility;
				}
				else
				{
					view->visibility = _perception_blocked;
					view->last_position_visibility = _perception_blocked;
					view->event_detection_level = _detection_none;
					view->auditory_detection_level = _detection_none;
					view->last_position_detection = _detection_none;
				}
			}
		}
		else
		{
			reference->visual_detection_level = _detection_none;
			reference->detection_level = _detection_none;
			if (view)
			{
				view->visibility = _perception_blocked;
				view->last_position_visibility = _perception_blocked;
				view->event_detection_level = _detection_none;
				view->auditory_detection_level = _detection_none;
				view->last_position_detection = _detection_none;
			}
		}
	}
	else
	{
		long root_index;
		if (biped && biped->parent_index != NONE)
			root_index = object_get_controlling_parent(biped->parent_index);
		else
			root_index = object_get_controlling_parent(reference->object_index);
		// The cluster index uses a byte offset to match the original's code. Direct access changes register allocation.
		// Only the current target needs the nearest blocker.
		short sight = ai_rate_line_of_sight(sample->location.cluster_index, &sample->sight_point,
			&motion->sight_point, *(short *)((byte *)motion + (long)offsetof(s_prop_motion_sample, location.cluster_index)),
			root_index, prop->is_player_controlled && prop->is_hostile ? _sight_probe_offset_target : _sight_probe_center,
			false, actor->vehicle_index != NONE, !is_target, is_target ? &actor->sight_blocker_index : NULL);
		// The clump counts partial sight of a nearby player as contact.
		if (actor->clump_index != NONE && prop->is_player_controlled && k_player_contact_range > reference->distance &&
			(sight == _perception_full || sight == _perception_limited))
			clump_record_player_contact(actor->clump_index);
		if (view)
			view->visibility = (short)sight;
		// Suppression applies to sound and events as well as sight.
		if (!prop->ignored_flag && !suppressed)
		{
			// The unused output and repeated expressions match the original's code. Only the detection level is used
			// here.
			bool out_of_range;
			short visual_detection = (short)prop_rate_visibility(actor_index, prop_ref_index, prop->is_player_controlled, sight,
				sample, (byte *)motion, (long)&out_of_range);
			// The actor also checks the last known position of a remembered or rediscovered prop.
			if (reference->state >= _prop_remembered && view)
			{
				s_actor_object_observation *state = prop_observation_get_from_ref(reference);
				if (!view->is_last_position_checked)
				{
					short last_position_sight = ai_rate_line_of_sight(sample->location.cluster_index,
						&sample->sight_point, &state->sight_point,
						state->location.cluster_index, root_index,
						prop->is_player_controlled && prop->is_hostile ? _sight_probe_offset_target : _sight_probe_center,
						false, actor->vehicle_index != NONE, !is_target, is_target ? &actor->sight_blocker_index : NULL);
					view->last_position_visibility = (short)last_position_sight;
					view->last_position_detection = actor_rate_visual_detection(&sample->sight_point, actor_index,
						&state->sight_point, NULL, _posture_full_sight_range, (short)last_position_sight, true, NULL);
				}
				else
				{
					view->last_position_detection = _detection_high;
					if (is_target)
						actor->sight_blocker_index = NONE;
				}
			}
			// The strongest cue determines detection even when the actor cannot see the prop.
			short audibility = prop_rate_audibility(actor_index, reference->object_index, reference->recent_event_type,
				sample, &motion->position, &motion->location, sight);
			short event_detection = prop_ref_get_event_detection_level(prop_ref_index);
			reference->visual_detection_level = (char)visual_detection;
			if (view)
			{
				view->auditory_detection_level = (short)audibility;
				view->event_detection_level = (short)event_detection;
			}
			reference->detection_level = (char)MAX(visual_detection, MAX(audibility, event_detection));
			// Even faint detection counts as clear once the actor has noticed the prop.
			if (reference->detection_level == _detection_faint && reference->state >= _prop_perceived)
				reference->detection_level = _detection_clear;
		}
		else
		{
			reference->visual_detection_level = _detection_none;
			reference->detection_level = _detection_none;
			if (view)
			{
				view->event_detection_level = _detection_none;
				view->auditory_detection_level = _detection_none;
			}
		}
	}
	// Remember where the actor last saw the object and reconsider its scores.
	if (view)
	{
		if (reference->detection_level >= _detection_clear)
			view->last_detection_time = now;
		if (reference->visual_detection_level > _detection_none)
		{
			// The ground lookup writes only the path point. The sector has a separate output,
			// so last_seen_position needs no room for the rest of s_location_view.
			path_find_root_ground_point(reference->object_index, NULL, (s_location_view *)&view->last_seen_position);
			view->last_seen_time = now;
		}
		view->target_score = actor_score_target(actor_index, prop_ref_index);
		view->interest = actor_score_prop_interest(actor_index, prop_ref_index);
	}
	prop_observation_get_from_ref(reference)->has_perception_update = 1;
}

// Returns true if the actor selects the unit as its hazard. The caller checks for a death in the last observation
// or a current melee animation overlay. This function does not check either condition.
// The danger radius comes from the observer's vitality settings.
// The original never stores the prop reference here. It stays zero, so the actor cannot dive and the
// next update drops the hazard.
// @retail 0x265550
bool __stdcall actor_consider_unit_hazard(long actor_index, long prop_ref_index)
{
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
	s_prop_ref *reference = prop_ref_get(prop_ref_index);
	bool result = false;
	real range = 0.0f;
	s_character_vitality_settings *definition =
		(s_character_vitality_settings *)character_vitality_settings_get(actor->character_index);
	if (definition)
		range = definition->unit_hazard_radius;
	if ((double)range > 0.0 &&
		reference->state >= _prop_perceived && range + k_hazard_distance_margin > reference->distance)
	{
		short current_type = actor->hazard_type;
		if (current_type < _hazard_unit || (current_type == _hazard_unit &&
			actor->hazard_object_index != reference->object_index &&
			actor->hazard_distance > reference->distance))
		{
			s_ai_prop *prop = prop_get(reference->prop_index);
			memset((byte *)actor + (long)offsetof(s_actor_view, hazard_type), 0, k_actor_hazard_size);
			actor->hazard_type = _hazard_unit;
			actor->hazard_object_index = reference->object_index;
			actor->hazard_radius = range;
			// False means _hazard_hostile_or_unassigned and true means _hazard_friendly.
			actor->hazard_allegiance = !prop->hostile_flag;
			actor_set_dive_eligibility(actor_index, prop_ref_index);
			result = true;
		}
	}
	return result;
}

// Returns true if the actor selects the vehicle as its hazard because of pending damage or motion.
// A driverless vehicle with pending damage takes precedence over a moving vehicle.
// @retail 0x265290
bool __stdcall actor_consider_vehicle_hazard(long actor_index, long prop_ref_index)
{
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
	s_prop_ref *reference = prop_ref_get(prop_ref_index);
	long object_index = reference->object_index;
	s_unit_record *object = UNIT_RECORD_AT(object_index);
	s_vehicle_tag_definition *definition =
		(s_vehicle_tag_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	bool result = false;
	// The references to locals match the original's code.
	bool const *result_reference = &result;
	// Check for pending damage first, even if the vehicle is stationary.
	if (object->driver_index == NONE && k_damaged_vehicle_range > reference->distance)
	{
		short current_type = actor->hazard_type;
		if (current_type < _hazard_damaged_vehicle || (current_type == _hazard_damaged_vehicle &&
			actor->hazard_object_index != object_index &&
			actor->hazard_distance > reference->distance))
		{
			result = object_has_pending_region_damage(object_index, NULL);
			if (*result_reference)
			{
				memset((byte *)actor + (long)offsetof(s_actor_view, hazard_type), 0, k_actor_hazard_size);
				actor->hazard_type = _hazard_damaged_vehicle;
				actor->hazard_object_index = reference->object_index;
				actor->hazard_radius = k_damaged_vehicle_radius;
				actor->hazard_allegiance = _hazard_hostile_or_unassigned;
				actor->hazard_prop_ref_index = prop_ref_index;
				actor->hazard_owner_index = NONE;
				actor_set_dive_eligibility(actor_index, prop_ref_index);
				goto done;
			}
		}
	}
	// A rider ignores moving hazards ranked at or below its own vehicle. The same tag field
	// selects a transport seat type in squad_board_transport_vehicles.
	long own_vehicle_index = actor->vehicle_index;
	if (own_vehicle_index != NONE)
	{
		s_object_common_datum *own_vehicle = OBJECT_DATUM_AT(own_vehicle_index);
		s_vehicle_tag_definition *own_definition =
			(s_vehicle_tag_definition *)g_tag_instances[own_vehicle->definition_index & k_tag_index_mask].bytes;
		bool own_vehicle_has_lower_rank = own_definition->ai_hazard_rank < definition->ai_hazard_rank;
		bool const *own_vehicle_has_lower_rank_reference = &own_vehicle_has_lower_rank;
		if (!*own_vehicle_has_lower_rank_reference)
			goto done;
	}
	// Moving hazards inherit their driver's allegiance.
	if ((bool)(((dword)definition->flags >> _vehicle_ai_collision_hazard_bit) & 1))
	{
		vector3f *velocity = &object->linear_velocity;
		if (velocity->i * velocity->i + velocity->j * velocity->j + velocity->k * velocity->k >
			k_vehicle_hazard_entry_speed_squared &&
			definition->object.cull_radius + k_hazard_distance_margin > reference->distance)
		{
			short current_type = actor->hazard_type;
			if (current_type < _hazard_moving_vehicle || (current_type == _hazard_moving_vehicle &&
				actor->hazard_object_index != reference->object_index &&
				actor->hazard_distance > reference->distance))
			{
				memset((byte *)actor + (long)offsetof(s_actor_view, hazard_type), 0, k_actor_hazard_size);
				actor->hazard_type = _hazard_moving_vehicle;
				actor->hazard_object_index = reference->object_index;
				// The radius is copied as four bytes and not as a real, as in the original.
				dword const &radius_bits = *(dword *)&definition->object.cull_radius;
				actor->hazard_owner_index = object->driver_index;
				actor->hazard_radius_bits = radius_bits;
				actor->hazard_allegiance = _hazard_hostile_or_unassigned;
				actor->hazard_prop_ref_index = prop_ref_index;
				long driver_index = actor->hazard_owner_index;
				if (driver_index != NONE)
				{
					s_unit_record *driver = UNIT_RECORD_AT(driver_index);
					if (!game_is_team_hostile(actor->team, driver->team))
						actor->hazard_allegiance = _hazard_friendly;
				}
				actor_set_dive_eligibility(actor_index, prop_ref_index);
				result = true;
			}
		}
	}
done:
	return *result_reference;
}

// Compares props an actor could track, putting higher priorities first. Even a tie returns a nonzero result.
// @retail 0x2631f0 standard
int __cdecl prop_tracking_compare_priority(void const *first, void const *second)
{
	short first_priority = ((s_tracking_candidate const *)first)->priority;
	short second_priority = ((s_tracking_candidate const *)second)->priority;
	return first_priority < second_priority ? 1 : -1;
}
