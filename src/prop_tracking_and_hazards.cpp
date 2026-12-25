// @flags /O2 /arch:SSE /Gr
/* How an actor keeps up with the objects around it (its props, see props.h): which ones it checks for sight,
   when it notices, loses, remembers and forgets them, and how it selects up to eight to track closely.
   It picks one hazard at a time from units, projectiles and moving or damaged vehicles. */

#include "object_kinds.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "projectile_datum.h"
#include "props.h"
#include "actor_datum.h"
#include "unit_record.h"
#include <stdlib.h>
#include "globals.h"
#include "ai_dialogue_requests.h"
#include "prop_tracking_samples.h"
#include "ai_clumps.h"
#include <string.h>
#include "vector_products.h"

#include "object_masks_storage.h"

#include "prop_tracking_and_hazards.h"
#include "object_queries.h"
#include "game_allegiances.h"
#include "actor_props.h"
#include "simulation_entity_create.h"
#include "render_light_setup.h"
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
#include "firing_position_ownership.h"
#include "actor_unit_management.h"
#include "character_tag_accessors.h"
#include "ai_clump_iterators.h"
#include "ai_visibility_probes.h"
#include "ai_path_locations.h"
#include "actor_aim_and_gaze.h"

#define MAX(a, b) ((a) > (b) ? (a) : (b))

bool __stdcall actor_consider_vehicle_hazard(long actor_index, long prop_ref_index);
bool __stdcall actor_consider_unit_hazard(long actor_index, long prop_ref_index);
__declspec(noinline) long unit_animation_get_overlay_name(long object_index);

/* The fields of an actor's hazard, from +0x358: the type (1 a unit, 2 a projectile, 3 a moving vehicle, 4 a
   driverless vehicle with pending damage, 0 none), whose it is (+0x35a, 0 for hostile or unassigned, 1 for
   friendly, 2 for the actor), whether the actor may dive (+0x35c), whether it is attached (+0x35e), the
   object (+0x360), owner (+0x364), prop_ref (+0x368), danger radius (+0x36c), position (+0x370) and
   velocity (+0x37c), the position in 1.5 seconds (+0x388), the distance (+0x394), the squared distance to the
   previous midpoint (+0x398), the radius covering the path (+0x39c), the new midpoint (+0x3a0), and
   the timer in ticks (+0x3ac, NONE if unknown). A new hazard replaces one of a lower type, or a different
   object of its own type that is farther away. */

// Updates the hazard's 1.5-second path and drops it if its object or prop reference is gone.
// A vehicle stops being a hazard when pending damage clears (type 4), or when its speed falls below
// 0.2 or its distance exceeds its radius plus 10 (type 3).
// @retail 0x265680
void __stdcall actor_update_tracked_hazard(long actor_index)
{
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
	if (actor->hazard_type <= 0) return;
	s_unit_record *object = (s_unit_record *)object_try_get(actor->hazard_object_index, NONE);
	if (!object) { actor->hazard_type = 0; return; }
	point3f &position = actor->hazard_position;
	object_get_world_position(actor->hazard_object_index, &position);
	vector3f &velocity = actor->hazard_velocity;
	velocity = object->linear_velocity;
	point3f &midpoint = actor->hazard_midpoint;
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
	point3f &prediction = actor->predicted_hazard_position;
	prediction.x = velocity.i * 1.5f + position.x;
	prediction.y = velocity.j * 1.5f + position.y;
	prediction.z = velocity.k * 1.5f + position.z;
	point3f const *origin = &actor->hazard_position;
	point3f_midpoint(origin, &prediction, &midpoint);
	vector3f offset;
	vector3d_from_points3d(&actor->hazard_midpoint, &position, &offset);
	actor->hazard_bounds_radius = (real)sqrt(length_sq3f(&offset)) + actor->hazard_radius;
	s_record_pool *references = g_prop_references;
	byte *reference = record_pool_lookup(references, actor->hazard_prop_ref_index);
	if (!reference) { actor->hazard_type = 0; return; }
	s_projectile *projectile = (s_projectile *)object;
	bool related = false;
	bool attached = false;
	bool active = *(short *)(reference + 0x24) >= 1 && *(short *)(reference + 0x24) <= 2;
	switch (actor->hazard_type)
	{
	case 2:
		if (actor->unit_index != NONE && object->parent_index == actor->unit_index)
			attached = true;
		// Estimate the ticks until detonation, or use NONE if the timer is unknown.
		if (projectile->lifetime_fraction > 0.0f && projectile->lifetime_step > 0.0f)
			actor->hazard_ticks = (short)real_to_long((1.0f - projectile->lifetime_fraction) / projectile->lifetime_step);
		else actor->hazard_ticks = NONE;
		// The actor calls out once when the projectile sticks to it.
		if (attached && !((byte *)actor)[0x35e])
			ai_dialogue_request_actor_line(0xae, actor_index, NULL, actor->hazard_object_index, NONE);
		break;
	case 4:
		{
			short index = NONE;
			if (object_has_pending_region_damage(actor->hazard_object_index, &index)) actor->hazard_region_index = index;
			else { actor->hazard_region_index = NONE; actor->hazard_type = 0; }
		}
		break;
	case 3:
		{
			vector3f const &v = object->linear_velocity;
			byte *definition = g_tag_instances[object->definition_index & 0xffff].bytes;
			if (0.2f * 0.2f > v.i * v.i + v.j * v.j + v.k * v.k ||
				actor->hazard_distance > *(real *)(definition + 4) + 10.0f)
				actor->hazard_type = 0;
			else if (active) goto finished;
			else if (object->driver_index != NONE)
			{
				long index = actor_find_known_prop(actor_index, object->driver_index);
				if (index != NONE)
				{
					byte *other = references->data + (index & 0xffff) * 0x3c;
					active = *(short *)(other + 0x24) >= 1 && *(short *)(other + 0x24) <= 2;
					related = active;
				}
			}
		}
		break;
	case 1:
		if (unit_animation_get_name(actor->hazard_object_index) == _animation_death_grounded)
		{
			real duration;
			real elapsed = unit_animation_get_elapsed_time(actor->hazard_object_index, &duration);
			actor->hazard_ticks = (short)game_time_seconds_to_ticks(duration - elapsed);
		}
		else actor->hazard_ticks = NONE;
		break;
	}
	if (!active)
	{
		// This branch never runs because related is set only together with active.
		if (related && actor->override_priority <= 0)
		{
			actor->override_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * 2.0f);
			actor->override_direction_type = 5;
			actor->override_priority = 0;
		}
		// Refresh knowledge of friendly, self-fired or attached hazards even without direct perception.
		if (actor->hazard_allegiance != 0 || attached)
			actor_update_object_knowledge(actor_index, actor->hazard_object_index, 0, actor->hazard_prop_ref_index, NONE, NONE);
	}
finished:
	((byte *)actor)[0x35e] = attached;
	if (attached)
	{
		// An attached projectile rules out diving and prompts threat aggression (0x19) and
		// g_actor_behavior_flee_projectile (0xc).
		((byte *)actor)[0x35c] = 0;
		actor_behavior_queue_request(actor_index, 0x19, 1, 3, 1, NONE, 0);
		actor_behavior_queue_request(actor_index, 0xc, 1, 3, 1, NONE, 0);
	}
}

// Considers a projectile closer than its danger radius plus 10. It can replace a unit hazard or a
// farther projectile. The actor records whether it or a friendly unit fired the projectile.
// @retail 0x265050
void actor_consider_projectile_hazard(long actor_index, long prop_ref_index)
{
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
	s_prop_datum *reference = prop_ref_get(prop_ref_index);
	long object_index = reference->object_index;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_projectile_definition *definition = *(s_projectile_definition **)((byte *)g_tag_instances + (object->definition_index & 0xffff) * 16 + 8);
	if (definition->hazard_radius + 10.0f > reference->distance)
	{
		short state = actor->hazard_type;
		if (state < 2 || (state == 2 && actor->hazard_object_index != object_index &&
			actor->hazard_distance > reference->distance))
		{
			long owner_index = NONE;
			memset((byte *)actor + 0x358, 0, 0x58);
			actor->hazard_type = 2;
			actor->hazard_object_index = reference->object_index;
			actor->hazard_radius = definition->hazard_radius;
			actor->hazard_allegiance = 0;
			actor->hazard_prop_ref_index = prop_ref_index;
			if (object->owner_object_index != NONE)
			{
				s_unit_record *parent = (s_unit_record *)object_try_get(object->owner_object_index, NONE);
				if (parent && ((1 << parent->object_type) & k_object_unit_mask))
				{
					owner_index = object->owner_object_index;
					long unit_index = actor->unit_index;
					if (unit_index != NONE && owner_index == unit_index)
						actor->hazard_allegiance = 2;
					else if (!game_is_team_hostile(actor->team, parent->team))
						actor->hazard_allegiance = 1;
				}
			}
			actor->hazard_owner_index = owner_index;
			actor_set_dive_eligibility(actor_index, prop_ref_index);
		}
	}
}

// A nonhostile player less than 3 units away with visual detection of at least 3 can prompt a remark.
// The first remark (0xa3) requires a facing angle under 60 degrees or a forward aim passing within
// 1.5 units of the actor. Later checks use the stricter facing category 0 to detect a stare.
// @retail 0x264940
void actor_update_player_gaze(long actor_index, long prop_ref_index)
{
	byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
	s_prop_datum *reference = prop_ref_get(prop_ref_index);
	byte *prop = g_props->data + (reference->prop_index & 0xffff) * 0xc4;
	actor[0x30c] = false;
	if (!prop[0x23] && 3.0f > reference->distance && reference->visual_detection_level >= 3)
	{
		long object_index = reference->object_index;
		point3f position;
		object_get_world_position(object_index, &position);
		vector3f facing;
		unit_get_aim_direction(object_index, &facing);
		vector3f direction;
		direction.i = position.x - *(real *)(actor + 0x238);
		direction.j = position.y - *(real *)(actor + 0x23c);
		direction.k = position.z - *(real *)(actor + 0x240);
		if (vector3f_normalize_get_length(&direction) == 0.0f)
			direction = *g_real_math_forward3d;
		short category = (short)prop_classify_facing(&direction, &facing, reference->distance);
		if (!prop[0x31])
		{
			if (category <= 2)
			{
				ai_dialogue_request_actor_line(0xa3, actor_index, NULL, object_index, NONE);
				prop[0x31] = true;
				*(short *)(actor + 0x30e) = 0;
			}
		}
		else
		{
			s_unit_record *owner = *(s_unit_record **)(g_object_headers->data + (reference->object_index & 0xffff) * 12 + 8);
			if (owner->controlling_player != NONE)
			{
				// The player at +0x310 and flag at +0x30c let the actor time the stare at +0x30e for further remarks.
				if (category <= 0)
				{
					actor[0x30c] = true;
					*(short *)(actor + 0x310) = ai_player_index_get(owner->controlling_player);
				}
				else
				{
					actor[0x30c] = false;
					*(short *)(actor + 0x310) = NONE;
					*(short *)(actor + 0x30e) = 0;
				}
			}
		}
	}
	// A tracked player with threat level 4 or higher less than 25 units away counts as clump contact
	// regardless of gaze.
	long child_index = *(long *)(actor + 0x7c);
	if (child_index != NONE && reference->tracking_index != NONE)
	{
		byte *tracking = g_prop_trackings->data + (reference->tracking_index & 0xffff) * 0x124;
		if (tracking && tracking + 0x70 && ((s_prop_tracking *)tracking)->view.threat_level >= 4 &&
			25.0f > reference->distance)
			clump_record_player_contact(child_index);
	}
}

// Updates distance, target score and hazards from the actor's knowledge of the prop. The actor refreshes
// a tracked observation in states 1 and 2, in later states with positive detection, or when forced.
// Without tracking, only allies and projectiles (kind 1) get a fresh observation here, once per tick at most.
// @retail 0x264330
void __stdcall prop_ref_update_tracking(long actor_index, long prop_ref_index, s_actor_perception_origin *context,
	s_prop_motion_sample *motion, bool force)
{
	byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
	if (!actor[9]) return;
	s_prop_datum *reference = prop_ref_get(prop_ref_index);
	s_object_common_datum *object = OBJECT_DATUM_AT(reference->object_index);
	s_ai_prop *prop = prop_get(reference->prop_index);
	s_unit_record *unit = NULL;
	s_prop_tracking_view *view = NULL;
	bool update = false;
	long time = g_game_time_globals->game_time;
	if ((1 << object->object_type) & k_object_unit_mask)
		unit = (s_unit_record *)object;
	if ((reference->state >= 1 && reference->state <= 2) || force ||
		(reference->state >= 1 && reference->detection_level > 0))
		update = true;
	// Outside states 1 and 2, only an enemy's death changes the type here, after more than five seconds.
	if (reference->state >= 1 && reference->state <= 2)
		reference->type = prop->type;
	else if (reference->type != prop->type && unit && prop->type == 6 &&
		(real)(time - unit->death_time) * g_game_time_globals->seconds_per_tick > 5.0f)
		reference->type = 6;
	s_actor_object_observation *state = NULL;
	if (reference->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(reference->tracking_index);
		state = &tracking->state;
		view = &tracking->view;
	}
	else if (g_ai_prop_types_table[prop->type].kind == 1 && g_game_time_globals->game_time > prop->state.sample_ticks)
		state = &prop->state;
	if (state && update)
	{
		if (view && prop->swarm_flag && prop->actor_index != NONE)
		{
			s_actor_view *other = (s_actor_view *)(g_actors->data + (prop->actor_index & 0xffff) * sizeof(s_actor_view));
			long target = swarm_choose_tracked_creature(other->swarm_index, (s_swarm_observer_context const *)context, reference->object_index);
			if (target != reference->object_index) reference->object_index = target;
		}
		prop_state_update_from_object(state, reference->object_index, reference->recent_event_type, motion);
	}
	s_actor_object_observation *known_state = prop_state_get_from_ref(reference);
	if (view)
	{
		vector3f *direction = &view->direction_to_object;
		direction->i = known_state->position.x - context->position.x;
		direction->j = known_state->position.y - context->position.y;
		direction->k = known_state->position.z - context->position.z;
		reference->distance = vector3f_normalize_get_length(direction);
		if (reference->distance == 0.0f) *direction = *g_real_math_forward3d;
		// The unreachable mark expires after five seconds.
		if (view->unreachable_time != NONE && view->unreachable_time + real_to_long((real)g_game_time_globals->ticks_per_second * 5.0f) < time)
			prop_mark_unreachable(prop_ref_index, actor_index, false);
	}
	else
	{
		real x = known_state->position.x - context->position.x;
		real y = known_state->position.y - context->position.y;
		real z = known_state->position.z - context->position.z;
		reference->distance = (real)sqrt(z * z + y * y + x * x);
	}
	if (view && update)
	{
		vector3f *direction = &view->direction_to_object;
		vector3f velocity;
		object_root_read_velocities(reference->object_index, &velocity, NULL);
		real speed = (real)sqrt(velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k);
		byte *fields = (byte *)view;
		// The view groups speed at +0x3a (0 to 3), inward speed at +0x3b (0 to 6, 3 for little radial motion)
		// and distance at +0x38 (0 to 4).
		if (speed < 0.1f) fields[0x3a] = 0;
		else if (speed < 0.5f) fields[0x3a] = 1;
		else if (speed < 1.0f) fields[0x3a] = 2;
		else fields[0x3a] = 3;
		real approach = 0.0f - (direction->k * velocity.k + direction->j * velocity.j + direction->i * velocity.i);
		if (approach < -1.0f) fields[0x3b] = 0;
		else if (approach < -0.5f) fields[0x3b] = 1;
		else if (approach < -0.1f) fields[0x3b] = 2;
		else if (approach < 0.1f) fields[0x3b] = 3;
		else if (approach < 0.5f) fields[0x3b] = 4;
		else if (approach < 1.0f) fields[0x3b] = 5;
		else fields[0x3b] = 6;
		// Approach requires 0.2 seconds of updates with inward speed at least 0.1.
		if (*(char *)(fields + 0x3b) < 4)
		{
			view->is_approaching = false;
			view->approach_ticks = 0;
		}
		else
		{
			++view->approach_ticks;
			if (view->approach_ticks >= real_to_long((real)g_game_time_globals->ticks_per_second * 0.2f))
			{
				view->approach_ticks = g_game_time_globals->ticks_per_second;
				view->is_approaching = true;
			}
		}
		if (reference->distance < 1.0f) fields[0x38] = 0;
		else if (reference->distance < 6.0f) fields[0x38] = 1;
		else if (reference->distance < 10.0f) fields[0x38] = 2;
		else if (reference->distance < 30.0f) fields[0x38] = 3;
		else fields[0x38] = 4;
		vector3f facing;
		if (unit) unit_get_aim_direction(reference->object_index, &facing);
		else facing = object->forward;
		view->facing_category = (char)prop_classify_facing(direction, &facing, reference->distance);
	}
	if (known_state->drives_collision_hazard)
	{
		long related_index = actor_resolve_object_prop(known_state->vehicle_index, actor_index, false);
		if (related_index != NONE)
		{
			s_prop_datum *related = prop_ref_get(related_index);
			point3f position;
			object_get_world_position(related->object_index, &position);
			real x = position.x - context->position.x;
			real y = position.y - context->position.y;
			real z = position.z - context->position.z;
			related->distance = (real)sqrt(z * z + y * y + x * x);
			actor_consider_vehicle_hazard(actor_index, related_index);
		}
	}
	else if (unit && (known_state->has_just_died || unit_animation_get_overlay_name(reference->object_index) == _animation_melee))
		actor_consider_unit_hazard(actor_index, prop_ref_index);
	else if (reference->type == 3)
		actor_consider_projectile_hazard(actor_index, prop_ref_index);
	else if (reference->type == 4)
		actor_consider_vehicle_hazard(actor_index, prop_ref_index);
	if (prop->player_controlled_flag) actor_update_player_gaze(actor_index, prop_ref_index);
	if (view) view->target_score = actor_score_target(actor_index, prop_ref_index);
}

void __stdcall actor_select_tracked_props(long actor_index);
void __stdcall actor_update_tracked_hazard(long actor_index);
void __stdcall prop_ref_update_awareness(long actor_index, long node_index, s_actor_perception_origin *sample, s_prop_motion_sample *motion);

/* The part of the actor's weapon settings, from actor_get_current_weapon_settings, that is used here. */
struct s_prop_update_weapon_view
{
	byte unknown00[0x1c];
	real blind_fire_allowance;
};

// Updates what the actor perceives and remembers. At most one prop gets a full sight check per update,
// using the previous maximum priority as the threshold. Unchecked props gain priority by type and the
// current target gains an extra 25 when unchecked.
// @retail 0x262ba0
void actor_refresh_sight_and_memory(long actor_index)
{
	s_actor_prop_view *actor = actor_prop_view_get(actor_index);
	short maximum = 1;
	bool updated = false;
	if (actor->is_tracking_update_due)
		actor_select_tracked_props(actor_index);
	actor_update_tracked_hazard(actor_index);
	s_iterator iterator;
	actor_prop_iterator_begin(actor_index, &iterator);
	s_prop_datum *node;
	do
	{
		node = (s_prop_datum *)actor_advance_contact_walk(&iterator);
		if (node)
		{
			bool sampled = false;
			bool full = false;
			short old_state = node->state;
			s_actor_perception_origin sample;
			s_prop_motion_sample motion;
			prop_ref_tick_timers(node);
			if (!updated && node->sight_check_priority >= actor->sight_check_threshold && actor->can_run_sight_check)
			{
				sampled = true;
				full = true;
				node->sight_check_priority = 0;
				updated = true;
			}
			else
			{
				node->sight_check_priority += g_ai_prop_types_table[node->type].sight_priority_increment;
				if (iterator.index == actor->prop_ref_index)
					node->sight_check_priority += 25;
			}
			if (node->sight_check_priority > maximum)
				maximum = node->sight_check_priority;
			if (iterator.index == actor->prop_ref_index)
			{
				node->tracking_priority = 3;
				sampled = true;
			}
			if (sampled)
			{
				prop_sample_object_motion(node->object_index, (s_object_motion_view *)&motion);
				if (actor_get_perception_origin(actor_index, &sample, &motion.position))
				{
					if (full && prop_ref_can_test_perception(node))
						prop_ref_update_awareness(actor_index, iterator.index, &sample, &motion);
				}
				else
					sampled = false;
			}
			real step;
			switch (node->state)
			{
			// Shared awareness can bypass the usual wait for notice_progress to reach 1.
			case 0:
				if (prop_get(node->prop_index)->awareness_state == 1 && g_ai_prop_types_table[node->type].kind == 0)
				{
					actor_notice_prop(actor_index, iterator.index, 0);
					node->notice_progress = 1.0f;
				}
				else if (node->detection_level > 0)
				{
					step = actor_get_prop_notice_increment(actor_index, iterator.index, node->detection_level);
					node->notice_progress += step;
					if (node->notice_progress >= 1.0f)
					{
						actor_notice_prop(actor_index, iterator.index, 0);
						if (node->visual_detection_level < 1 && prop_ref_can_be_remembered(node))
							actor_remember_prop(iterator.index);
						node->notice_progress = 1.0f;
					}
				}
				else
					node->notice_progress = 0.0f;
				break;
			case 4:
				if (!node->visual_detection_level)
				{
					actor_remember_prop(iterator.index);
					node->notice_progress = 0.0f;
				}
				else
				{
					step = actor_get_prop_notice_increment(actor_index, iterator.index, node->detection_level);
					node->notice_progress += step;
					if (node->notice_progress >= 1.0f)
						actor_notice_prop(actor_index, iterator.index, NONE);
				}
				break;
			case 2:
				if (prop_ref_can_be_remembered(node))
				{
					if (node->visual_detection_level > 0)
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
						// Moving more than one horizontal unit from the known position ends
						// the 0.33-second grace period early.
						if (view && view->lost_sight_grace_ticks)
						{
							point3f const *known = &prop_state_get_from_ref(node)->position;
							real dx = known->x - position.x;
							real dy = known->y - position.y;
							if (dx * dx + dy * dy > 1.0f)
								actor_remember_prop(iterator.index);
						}
						else
							actor_remember_prop(iterator.index);
					}
				}
				else
				{
					actor_on_prop_removed(actor_index, iterator.index);
					actor_forget_prop(iterator.index, actor_index);
				}
				break;
			case 1:
				if (!node->visual_detection_level && prop_ref_can_test_perception(node))
				{
					if (prop_ref_can_be_remembered(node))
					{
						s_prop_tracking_view *view = prop_view_get_from_node((s_prop_node *)node);
						node->state = 2;
						if (view)
							view->lost_sight_grace_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 0.33f);
					}
					else
						actor_forget_prop(iterator.index, actor_index);
				}
				break;
			case 3:
				if (prop_ref_can_be_remembered(node))
				{
					s_prop_tracking_view *view = prop_view_get_by_index(iterator.index);
					if (view && !view->is_last_position_checked)
					{
						// Checking the last known position takes 1.5 seconds of detection at level 2 or higher,
						// or 10 seconds if the weapon allows blind fire.
						real limit = 1.5f;
						s_prop_update_weapon_view *properties = (s_prop_update_weapon_view *)actor_get_current_weapon_settings(actor_index);
						if (properties && properties->blind_fire_allowance > 0.0f)
							limit = 10.0f;
						if (view->last_position_detection >= 2)
						{
							view->position_check_ticks++;
							if (view->position_check_ticks * g_game_time_globals->seconds_per_tick >= limit)
								view->is_last_position_checked = true;
						}
						else
							view->position_check_ticks = 0;
					}
					if (node->visual_detection_level > 0)
					{
						node->state = 4;
						node->notice_progress = 0.0f;
					}
					else if (view)
					{
						// Once the search ends, the target starts fading from memory and other
						// props fade faster.
						view->memory_remaining_ticks -= iterator.index == actor->prop_ref_index ? (view->is_search_complete ? 2 : 0) : (view->is_search_complete ? 3 : 1);
						if (view->memory_remaining_ticks < 0)
						{
							actor_on_prop_removed(actor_index, iterator.index);
							actor_forget_prop(iterator.index, actor_index);
						}
					}
				}
				else
				{
					actor_on_prop_removed(actor_index, iterator.index);
					actor_forget_prop(iterator.index, actor_index);
				}
				break;
			}
			if (old_state != node->state)
			{
				s_prop_tracking_view *view = prop_view_get_from_node((s_prop_node *)node);
				if (view)
					view->target_score = actor_score_target(actor_index, iterator.index);
			}
			if (sampled)
				prop_ref_update_tracking(actor_index, iterator.index, &sample, &motion, false);
			if (prop_state_get_by_index(iterator.index)->has_perception_update && node->state >= 1)
				prop_announce_allegiance_change(iterator.index, actor_index);
		}
	}
	while (node);
	if (actor_get_target_threat_level((s_actor_view *)actor) >= 5)
		actor->has_detected_threat = true;
	if (actor_get_target_threat_level((s_actor_view *)actor) >= 6)
		actor->lost_contact_ticks = 0;
	else if (actor->lost_contact_ticks != NONE)
		actor->lost_contact_ticks++;
	actor->sight_check_threshold = maximum;
}

/* A prop_ref that asks for one of the actor's eight trackings. */
struct s_tracking_candidate
{
	long index;
	short priority;
};

/* The walk over an actor's props: actor_prop_iterator_begin starts it, actor_advance_contact_walk returns the
   next prop_ref, or NULL at the end. */
struct s_node_view;

// Marks existing objects to avoid adding them again. The actor sorts up to 50 candidates by
// priority only if more than eight qualify. It makes at most one attempt to reclaim inactive records
// and forgets tracked candidates left over after the eight slots fill.
// @retail 0x263210
void __stdcall actor_select_tracked_props(long actor_index)
{
	s_iterator iterator;
	actor_prop_iterator_begin(actor_index, &iterator);
	short count = 0;
	short active_count = 0;
	short current = 0;
	bool reclaimed = false;
	s_tracking_candidate candidates[50];
	s_prop_motion_sample motion;
	s_actor_perception_origin sample;
	s_actor_prop_view *actor = actor_prop_view_get(actor_index);
	++g_object_masks_storage.stamp;
	g_object_masks_storage.active = true;
	long *tracked = actor->tracked_prop_indices;
	long slots_remaining = 8;
	do
	{
		long index = *tracked;
		if (index != NONE)
		{
			s_prop_datum *reference = (s_prop_datum *)datum_get_inlined(g_prop_references, index);
			if (reference && reference->tracking_index != NONE)
			{
				long absolute_index = reference->object_index & 0xffff;
				if (g_object_masks_storage.marks[absolute_index] != g_object_masks_storage.stamp)
					g_object_masks_storage.marks[absolute_index] = g_object_masks_storage.stamp;
				short priority = prop_get(reference->prop_index)->shared_priority;
				reference->tracking_priority = priority;
				if (priority > 0 && g_ai_prop_types_table[reference->type].tracking_mode == 2)
				{
					candidates[count].index = index;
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
	s_prop_datum *reference;
	while ((reference = (s_prop_datum *)actor_advance_contact_walk(&iterator)) != NULL)
	{
		if (reference->state >= 1)
		{
			long absolute_index = reference->object_index & 0xffff;
			if (g_object_masks_storage.marks[absolute_index] != g_object_masks_storage.stamp)
			{
				g_object_masks_storage.marks[absolute_index] = g_object_masks_storage.stamp;
				short priority = prop_get(reference->prop_index)->shared_priority;
				reference->tracking_priority = priority;
				if (g_ai_prop_types_table[reference->type].tracking_mode == 2 && count < 50)
				{
					candidates[count].index = iterator.index;
					candidates[count].priority = priority;
					count++;
				}
			}
		}
	}
	g_object_masks_storage.active = false;
	if (count > 8)
		qsort(candidates, count, sizeof(s_tracking_candidate), prop_tracking_compare_priority);
	while (active_count < 8 && current < count)
	{
		long index = candidates[current].index;
		s_prop_datum *reference = prop_ref_get(index);
		if (reference->tracking_index == NONE)
		{
			reference->tracking_index = record_pool_allocate(g_prop_trackings);
			if (reference->tracking_index == NONE && !reclaimed)
			{
				if (prop_tracking_reclaim_inactive())
					reference->tracking_index = record_pool_allocate(g_prop_trackings);
				reclaimed = true;
			}
			if (reference->tracking_index != NONE)
			{
				s_prop_tracking *tracking = tracking_get(reference->tracking_index);
				prop_state_initialize(&tracking->state);
				prop_view_initialize(&tracking->view);
				prop_sample_object_motion(reference->object_index, (s_object_motion_view *)&motion);
				s_actor_view *actor_record = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
				bool sampled = true;
				if (*(byte *)&actor_record->is_swarm && actor_record->swarm_index != NONE)
					sampled = swarm_sample_nearest_creature(actor_record->swarm_index, &motion.position, (s_actor_object_sample *)&sample);
				else
					memcpy(&sample, &actor_record->head_position, sizeof(sample));
				if (sampled)
				{
					prop_ref_update_tracking(actor_index, index, &sample, &motion, false);
				}
			}
		}
		if (reference->tracking_index != NONE)
			actor->tracked_prop_indices[active_count++] = index;
		current++;
	}
	for (; active_count < 8; active_count++)
		actor->tracked_prop_indices[active_count] = NONE;
	for (; current < count; current++)
	{
		long index = candidates[current].index;
		if (prop_ref_get(index)->tracking_index != NONE)
			actor_forget_prop(index, actor_index);
	}
}

// Rates detection by the strongest of sight, sound and recent events. A mounted weapon (class 15)
// on a vehicle copies the driver's ratings instead, or clears them if the driver has no matching prop.
// Tracked props also get updated detection times and target and interest scores.
// @retail 0x264b50
void __stdcall prop_ref_update_awareness(long actor_index, long prop_ref_index, s_actor_perception_origin *sample, s_prop_motion_sample *motion)
{
	s_actor_view *actor = actor_get(actor_index);
	if (!actor->awake_flag)
		return;
	byte *squad;
	if (actor->squad_index == NONE)
		squad = NULL;
	else
		squad = g_squads->data + (actor->squad_index & 0xffff) * 0x98;
	s_prop_datum *reference = prop_ref_get(prop_ref_index);
	s_prop_tracking_view *view = NULL;
	if (reference->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(reference->tracking_index);
		if (tracking)
			view = &tracking->view;
	}
	s_ai_prop *prop = prop_get(reference->prop_index);
	byte *object = (byte *)OBJECT_DATUM_AT(reference->object_index);
	long time = g_game_time_globals->game_time;
	s_object_common_datum *unit = NULL;
	bool suppressed = (squad && (squad[2] & 1)) || actor->activity_mode == 1 || actor->blind_flag;
	bool current = actor->prop_ref_index == prop_ref_index;
	if (object[0xaa] == _object_kind_biped)
		unit = (s_object_common_datum *)object;
	if (actor->behavior_class == 15 && actor->vehicle_index != NONE)
	{
		s_unit_record *parent = UNIT_RECORD_AT(actor->vehicle_index);
		long other_unit = parent->driver_index;
		long other_index = NONE;
		if (other_unit != NONE && other_unit != actor->unit_index)
		{
			s_unit_record *other = (s_unit_record *)OBJECT_DATUM_AT(other_unit);
			if (other->actor_index != NONE)
				other_index = actor_resolve_object_prop(reference->object_index, other->actor_index, false);
		}
		if (other_index != NONE)
		{
			s_prop_datum *other_reference = prop_ref_get(other_index);
			s_prop_tracking_view *other_view = prop_view_get_from_node((s_prop_node *)other_reference);
			reference->detection_level = other_reference->detection_level;
			reference->visual_detection_level = other_reference->visual_detection_level;
			if (view)
			{
				if (other_view)
				{
					view->visibility = other_view->visibility;
					view->object_priority = other_view->object_priority;
					view->extra_priority = other_view->extra_priority;
					view->last_position_detection = other_view->last_position_detection;
					view->last_position_visibility = other_view->last_position_visibility;
				}
				else
				{
					view->visibility = 4;
					view->last_position_visibility = 4;
					view->extra_priority = 0;
					view->object_priority = 0;
					view->last_position_detection = 0;
				}
			}
		}
		else
		{
			reference->visual_detection_level = 0;
			reference->detection_level = 0;
			if (view)
			{
				view->visibility = 4;
				view->last_position_visibility = 4;
				view->extra_priority = 0;
				view->object_priority = 0;
				view->last_position_detection = 0;
			}
		}
	}
	else
	{
		long root;
		if (unit && unit->parent_index != NONE)
			root = object_get_controlling_parent(unit->parent_index);
		else
			root = object_get_controlling_parent(reference->object_index);
		short sight = ai_rate_line_of_sight(sample->location.cluster_index, (point3f const *)sample,
			&motion->sight_point, *(short *)((byte *)motion + 0x28), root, prop->is_player_controlled && prop->is_hostile ? 2 : 0, false, actor->vehicle_index != NONE, !current,
			current ? &actor->sight_blocker_index : NULL);
		if (actor->clump_index != NONE && prop->is_player_controlled && 25.0f > reference->distance &&
			(sight == 0 || sight == 1))
			clump_record_player_contact(actor->clump_index);
		if (view)
			view->visibility = (short)sight;
		// Ignored props, blind squads, activity mode 1 and suppressed perception give zero detection here.
		if (!prop->ignored_flag && !suppressed)
		{
			// The unused output and repeated expressions match the original's code.
			bool out_of_range;
			short priority = (short)prop_rate_visibility(actor_index, prop_ref_index, prop->is_player_controlled, sight,
				sample, (byte *)motion, (long)&out_of_range);
			// While remembering or rediscovering a prop, also check its last known position.
			if (reference->state >= 3 && view)
			{
				s_actor_object_observation *state = prop_state_get_from_ref(reference);
				if (!view->is_last_position_checked)
				{
					short other_sight = ai_rate_line_of_sight(sample->location.cluster_index,
						(point3f const *)sample, &state->sight_point,
						state->location.cluster_index, root, prop->is_player_controlled && prop->is_hostile ? 2 : 0, false, actor->vehicle_index != NONE, !current,
						current ? &actor->sight_blocker_index : NULL);
					view->last_position_visibility = (short)other_sight;
					view->last_position_detection = actor_rate_visual_detection((point3f const *)sample, actor_index, &state->sight_point, NULL, 2, (short)other_sight, true, NULL);
				}
				else
				{
					view->last_position_detection = 3;
					if (current)
						actor->sight_blocker_index = NONE;
				}
			}
			short object_priority = prop_rate_audibility(actor_index, reference->object_index, reference->recent_event_type,
				sample, &motion->position, &motion->location, sight);
			short extra_priority = prop_ref_get_event_priority(prop_ref_index);
			reference->visual_detection_level = (char)priority;
			if (view)
			{
				view->object_priority = (short)object_priority;
				view->extra_priority = (short)extra_priority;
			}
			reference->detection_level = (char)MAX(priority, MAX(object_priority, extra_priority));
			// Even weak detection counts as level 2 once the actor has noticed the prop.
			if (reference->detection_level == 1 && reference->state >= 1)
				reference->detection_level = 2;
		}
		else
		{
			reference->visual_detection_level = 0;
			reference->detection_level = 0;
			if (view)
			{
				view->extra_priority = 0;
				view->object_priority = 0;
			}
		}
	}
	if (view)
	{
		if (reference->detection_level >= 2)
			view->last_detection_time = time;
		if (reference->visual_detection_level > 0)
		{
			path_find_root_ground_point(reference->object_index, NULL, (s_location_view *)((byte *)view + 0x18));
			view->last_seen_time = time;
		}
		view->target_score = actor_score_target(actor_index, prop_ref_index);
		view->interest = actor_score_prop_interest(actor_index, prop_ref_index);
	}
	prop_state_get_from_ref(reference)->has_perception_update = 1;
}

// Returns true if a noticed unit becomes the hazard after death or during a melee animation.
// The actor's own vitality settings must give a positive danger radius and the unit must be closer
// than that radius plus 10. The reference stays zero, so actor_update_tracked_hazard drops it next time.
// @retail 0x265550
bool __stdcall actor_consider_unit_hazard(long actor_index, long prop_ref_index)
{
 s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
 s_prop_datum *reference = prop_ref_get(prop_ref_index);
 bool result = false;
 real range = 0.0f;
 s_character_vitality_settings *definition = (s_character_vitality_settings *)character_vitality_settings_get(actor->character_index);
 if (definition)
  range = definition->minimum_range;
 if ((double)range > 0.0 && reference->state >= 1 && range + 10.0f > reference->distance)
 {
  short state = actor->hazard_type;
  if (state < 1 || (state == 1 && actor->hazard_object_index != reference->object_index &&
   actor->hazard_distance > reference->distance))
  {
   byte *prop = g_props->data + (reference->prop_index & 0xffff) * 0xc4;
   memset((byte *)actor + 0x358, 0, 0x58);
   actor->hazard_type = 1;
   actor->hazard_object_index = reference->object_index;
   actor->hazard_radius = range;
   actor->hazard_allegiance = !prop[0x23];
   actor_set_dive_eligibility(actor_index, prop_ref_index);
   result = true;
  }

 }
 return result;
}

// Returns true if the vehicle becomes the hazard. A driverless vehicle with pending damage qualifies
// within 13.5 units and has a danger radius of 3.5. Otherwise the vehicle must pass the collision hazard
// test, move faster than 1 and be closer than its radius plus 10.
// @retail 0x265290
bool __stdcall actor_consider_vehicle_hazard(long actor_index, long prop_ref_index)
{
 s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
 s_prop_datum *reference = prop_ref_get(prop_ref_index);
 long object_index = reference->object_index;
 s_unit_record *object = UNIT_RECORD_AT(object_index);
 byte *definition = g_tag_instances[object->definition_index & 0xffff].bytes;
 bool result = false;
 // The references to locals match the original's code.
 bool const *result_reference = &result;
 if (object->driver_index == NONE && 13.5f > reference->distance)
 {
  short state = actor->hazard_type;
  if (state < 4 || (state == 4 && actor->hazard_object_index != object_index &&
   actor->hazard_distance > reference->distance))
  {
   result = object_has_pending_region_damage(object_index, NULL);
   if (*result_reference)
   {
    memset((byte *)actor + 0x358, 0, 0x58);
    actor->hazard_type = 4;
    actor->hazard_object_index = reference->object_index;
    actor->hazard_radius = 3.5f;
    actor->hazard_allegiance = 0;
    actor->hazard_prop_ref_index = prop_ref_index;
    actor->hazard_owner_index = NONE;
    actor_set_dive_eligibility(actor_index, prop_ref_index);
    goto done;
   }
  }
 }
 // For collision hazards, the value at +0x244 must exceed that of the actor's own vehicle.
 long other_index = actor->vehicle_index;
 if (other_index != NONE)
 {
  byte *other = (byte *)OBJECT_DATUM_AT(other_index);
  byte *other_definition = g_tag_instances[*(long *)other & 0xffff].bytes;
  bool lower = *(short *)(other_definition + 0x244) < *(short *)(definition + 0x244);
  bool const *lower_reference = &lower;
  if (!*lower_reference)
   goto done;
 }
 // Bit 7 is the flag tested by vehicle_is_ai_collision_hazard.
 if ((bool)(((dword)*(dword *)(definition + 0x1ec) >> 7) & 1))
 {
  vector3f *velocity = &object->linear_velocity;
  if (velocity->i * velocity->i + velocity->j * velocity->j + velocity->k * velocity->k > 1.0f &&
   *(real *)(definition + 4) + 10.0f > reference->distance)
  {
   short state = actor->hazard_type;
   if (state < 3 || (state == 3 && actor->hazard_object_index != reference->object_index &&
    actor->hazard_distance > reference->distance))
   {
    memset((byte *)actor + 0x358, 0, 0x58);
    actor->hazard_type = 3;
    actor->hazard_object_index = reference->object_index;
    dword const &range = *(dword *)(definition + 4);
    actor->hazard_owner_index = object->driver_index;
    actor->hazard_radius_bits = range;
    actor->hazard_allegiance = 0;
    actor->hazard_prop_ref_index = prop_ref_index;
    long owner = actor->hazard_owner_index;
    if (owner != NONE)
    {
     s_unit_record *unit = UNIT_RECORD_AT(owner);
     if (!game_is_team_hostile(actor->team, unit->team))
      actor->hazard_allegiance = 1;
    }
    actor_set_dive_eligibility(actor_index, prop_ref_index);
    result = true;
   }
  }
 }
done:
 return *result_reference;
}
