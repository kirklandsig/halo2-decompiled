// @flags /O2 /arch:SSE /Gr
// Creates, equips, updates and removes actors. An actor is an AI character. It controls a unit or leads a swarm of
// creatures. Squad and temporary placements specify where they start. Nearby teammates form a clump. Each clump shares
// records called props, one for each known object or swarm. A dying unit can keep firing, drop supplies or spawn
// another actor. Also handles damage, impulses, weapon trades and attached projectiles, and finds actors near a point.
// Small functions near the top give an actor's arrival radius, its steering and firing directions and its jump speed.
// Start at actor_update_all near the end for the tick that samples units, runs behaviors and applies controls.

#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "unit_request_ticks.h"
#include "string_handles.h"
#include "scenario_squads.h"
#include "base_definitions.h"
#include "tag_links.h"
#include "weapon_definition.h"
#include "scenario_object_placement.h"
#include "vehicle_tag_definition.h"
#include "player_datum.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "ai_dialogue_requests.h"
#include "props.h"
#include "ai_actor.h"
#include "globals.h"
#include "hud_messages.h"
#include "slot_handler.h"
#include "actor_path_movement.h"
#include "vector_products.h"
#include <math.h>
#include <string.h>
#include "ai_actor_traversal.h"
#include "ai_clumps.h"

#include "actor_lifecycle.h"
#include "character_tag_accessors.h"
#include "game_allegiances.h"
#include "actor_props.h"
#include "vector_magnitudes.h"
#include "actor_behavior_command_script.h"
#include "ai_path_locations.h"
#include "unit_object_type.h"
#include "units.h"
#include "simulation_world_and_updates.h"
#include "actor_unit_management.h"
#include "swarm_creature_motion.h"
#include "object_queries.h"
#include "creature_object_type.h"
#include "view_projection_and_weather.h"
#include "actor_threat_assessment.h"
#include "ai.h"
#include "unit_animation_layers.h"
#include "actor_behavior.h"
#include "damage.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "object_deletion.h"
#include "swarm_placement.h"
#include "squad_management.h"
#include "path_node_bindings.h"
#include "euler_vector_conversion.h"
#include "object_attachment.h"
#include "simulation_entity_create.h"
#include "unit_weapon_queries.h"
#include "unit_requests.h"
#include "simulation_objects.h"
#include "swarm.h"
#include "actor_object_knowledge.h"
#include "actor_behavior_choice.h"
#include "prop_tracking_and_hazards.h"
#include "dynamic_firing_points.h"
#include "actor_state_and_controls.h"
#include "command_scripts.h"
#include "swarm_update.h"
#include "actor_movement.h"
#include "actor_aim_and_gaze.h"
#include "actor_firing_update.h"
#include "ai_assault.h"
#include "biped_platform_contact.h"
#include "moving_platform_velocity.h"
#include "actor_location_and_unit_state.h"
#include "random_fraction.h"
#include "game_time_conversion.h"
#include "weapons.h"

#include "unit_control_input.h"
#include "object_placement_data.h"
#include "projectile_datum.h"
#include "simulation_view_records.h"
#include "ai_globals_definition.h"
#include "game_loop.h"
#include "location_zones.h"
#include "object_tag_definitions.h"

// A tag is a game data record. Its type determines how to interpret the bytes in the tag table.
// Character settings lookups return addresses of blocks within character tags.
// s_actor_view and s_actor_moving are two layouts of the same actor record. For one index, actor_get and
// actor_moving_get return the same address. Objects also have several layouts for the same memory,
// such as s_moving_object, s_ai_object and s_unit_record.

// The actor can override either radius with a value from its current movement goal.
#define k_vehicle_arrival_radius 0.5f
#define k_actor_arrival_radius 0.3f
#define k_minimum_arrival_radius 0.2f
#define k_periodic_update_interval 0.5f /* seconds */
#define k_airborne_delay 0.2f /* seconds */
#define k_jump_gravity 6.4173226f /* world units per second squared */
#define k_unlimited_jump_speed 100000.0f

enum { k_sight_check_slots_per_tick = 5 };

// Reset controls to the sampled facing, aim and look directions with no movement or firing.
// @retail 0x1e3860
void actor_reset_unit_controls(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	actor->output_facing = actor->forward;
	actor->output_aiming = actor->aim_direction;
	actor->output_looking = actor->look_direction;
	actor->unit_action_requests = 0;
	actor->primary_weapon_trigger = 0.0f;
	actor->offhand_weapon_trigger = 0.0f;
	actor->movement = *g_real_math_zero_vector3d;
	actor->unused_control_value = NONE;
	actor->animation_mode = _animation_mode_default;
}

// Returns the distance from the goal that counts as arrival, in world units.
// A nonzero override bypasses the settings. The minimum of 0.2 applies either way.
// A flying unit can have its own vehicle entry.
// @retail 0x1e3920
real actor_get_arrival_radius(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	real radius = actor->arrival_radius_override;

	if (radius == 0.0f)
	{
		s_moving_object *unit = moving_object_get(actor->unit_index);

		if (actor->vehicle_index != NONE)
		{
			s_character_vehicle_entry *vehicle_settings = actor_get_character_vehicle_entry(actor_index,
				moving_object_get(actor->vehicle_index)->tag_index);

			if (vehicle_settings)
				radius = vehicle_settings->arrival_radius;
			if (radius <= 0.0f)
				radius = k_vehicle_arrival_radius;
		}
		else
		{
			s_character_vehicle_entry *vehicle_settings;

			if (actor->is_flying && (vehicle_settings = actor_get_character_vehicle_entry(actor_index, unit->tag_index)) != 0)
			{
				radius = vehicle_settings->arrival_radius;
				if (radius <= 0.0f)
					radius = k_actor_arrival_radius;
			}
			else
			{
				s_character_movement_view *movement = (s_character_movement_view *)character_movement_settings_get(actor->character_index);

				if (movement)
					radius = movement->arrival_radius;
			}
			if (radius <= 0.0f)
				radius = k_actor_arrival_radius;
		}
	}

	if (radius > k_minimum_arrival_radius)
		return radius;
	return k_minimum_arrival_radius;
}

// Moves the search to the next clump, a group of actors that share information.
// Returns NULL after the last one and while the AI is not active.
PRIVATE __forceinline s_clump *actor_point_next_clump(s_actor_point_request *request)
{
	s_clump *result = NULL;
	if (g_ai_shared_state->active)
	{
		s_record_pool *pool = request->pool;
		long index = record_pool_get_next_used_index(pool, request->slot_index + 1);
		s_clump *clump;
		if (index != NONE)
		{
			// The pool stores clumps as bytes. The salt distinguishes successive occupants of a slot.
			clump = (s_clump *)(pool->data + pool->size * index);
			request->slot_index = index;
			request->datum_index = (clump->salt << k_record_pool_salt_shift) | index;
		}
		else
		{
			request->slot_index = pool->maximum_count;
			request->datum_index = NONE;
			clump = NULL;
		}
		request->clump = clump;
		if (clump)
			result = clump;
		request->group_index = request->datum_index;
	}
	return result;
}

// Returns the next actor strictly inside the radius and saves its index and squared distance.
// The search tests clump centers first, skipping those six or more units beyond the radius.
// At the end, return NULL and leave the last result intact.
// @retail 0x1e47d0
s_actor_moving *actor_find_next_nearby(s_actor_point_request *request)
{
	s_actor_view *actor;
	for (;;)
	{
		if (request->current_clump_index == NONE)
		{
			bool eligible = false;
			s_clump *clump;
			while ((clump = actor_point_next_clump(request)) != NULL)
			{
				// The filter uses the clump's team even if a member has since changed sides.
				switch (request->filter)
				{
				case _actor_radius_nonhostile:
					eligible = !game_is_team_hostile(clump->team, request->team);
					break;
				case _actor_radius_hostile:
					eligible = game_is_team_hostile(clump->team, request->team);
					break;
				case _actor_radius_all:
					eligible = true;
					break;
				}
				// Allow for members near the edge of the clump.
				if (eligible)
				{
					vector3f delta;
					vector3d_from_points3d(&request->point, &clump->center, &delta);
					if (sqrt(length_sq3f(&delta)) < request->radius + k_clump_outer_radius)
					{
						request->current_clump_index = request->group_index;
						// The original looks the clump up again by its pool slot.
						request->actors.next_index = ((s_clump *)g_clumps->data)[request->current_clump_index & k_record_pool_index_mask].first_actor_index;
						break;
					}
				}
			}
		}
		if (request->current_clump_index == NONE)
		{
			actor = NULL;
			break;
		}
		// Resume with the next member and use the exact radius.
		while ((actor = clump_next_member(&request->actors)) != NULL)
		{
			vector3f delta;
			vector3d_from_points3d(&actor->position, &request->point, &delta);
			real squared = length_sq3f(&delta);
			if (squared < request->radius_squared)
			{
				request->result_index = request->actors.index;
				request->squared_distance = squared;
				goto done;
			}
		}
		request->current_clump_index = NONE;
	}
done:
	// The search exposes the movement fields of the actor record.
	return (s_actor_moving *)actor;
}

// Starts the clump search before the first entry when the AI is active.
__forceinline void actor_point_iterator_initialize(s_record_pool_iterator *iterator)
{
	if (g_ai_shared_state->active)
	{
		iterator->data = g_clumps;
		iterator->index = NONE;
		iterator->datum_index = NONE;
	}
}

// Sets up a search for actors within a radius with a choice of clump filter by hostility toward the given team.
// @retail 0x1e4770
void actor_radius_iterator_initialize(s_actor_point_request *request, short team, const point3f *point, short filter, real radius)
{
	// Taking the address keeps the filter on the stack.
	const short *filter_reference = &filter;
	request->team = team;
	request->filter = *filter_reference;
	request->radius = radius;
	request->radius_squared = radius * radius;
	request->point = *point;
	request->current_clump_index = NONE;
	request->result_index = NONE;
	// The clump iterator starts at pool inside the request.
	actor_point_iterator_initialize((s_record_pool_iterator *)&request->pool);
	request->current_clump_index = NONE;
}

// Record the strength and unit direction of an impulse above the character's threshold.
// Use the world's forward axis if the direction is shorter than 0.0001.
// The direction pointer must be valid.
// @retail 0x1e28b0
void actor_record_impulse(long actor_index, const vector3f *direction, real magnitude)
{
	s_actor_view *actor = actor_get(actor_index);
	s_character_vitality_settings *vitality_settings = (s_character_vitality_settings *)character_vitality_settings_get(actor->character_index);
	if (vitality_settings && magnitude > vitality_settings->impulse_threshold)
	{
		actor->has_pending_impulse = true;
		actor->impulse_magnitude = magnitude;
		actor->impulse_direction = *direction;
		if (vector3f_normalize_get_length(&actor->impulse_direction) == 0.0f)
			actor->impulse_direction = *g_real_math_forward3d;
	}
}

// Writes the steering direction while moving or the direction to the path destination at rest.
// Returns true for a unit vector. The caller needs room for three reals even on failure.
// A vector shorter than 0.0001 stays in the output unscaled and gives false.
// Swarms and stationary actors without a valid path return false without writing.
// The destination keeps its stored coordinates if world conversion fails.
// @retail 0x1e3370
bool actor_get_movement_direction(long actor_index, void *direction_out)
{
	// Callers pass either a vector3f or an array of reals.
	vector3f *direction = (vector3f *)direction_out;
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;
	if (!actor->is_swarm)
	{
		if (actor->is_moving)
			*direction = actor->path_direction;
		else if (actor->has_valid_path)
		{
			const s_path_node_position *target = &actor->destination;
			const point3f *position = &actor->position;
			path_point_vector_from_world(position, target, direction);
		}
		else
			goto done;
		result = true;
		if (vector3f_normalize_get_length(direction) == 0.0f)
			result = false;
	}
done:
	return result;
}

// Copies the actor's combat direction and returns true only if its squared length is positive.
// Leave the output alone unless the actor is running combat, has a firing target and tracks
// its current prop (a known object or swarm) above the perceived threat level.
// The behavior and tracking lookups stay out of line to match the original's code.
#pragma inline_depth(0)
// @retail 0x1e1e50
bool actor_get_firing_direction(long actor_index, vector3f *direction)
{
	// The actor index stays on the stack across the lookups to match the original's code.
	// The direct pool lookup avoids a call to actor_get with inlining disabled.
	const long *index_reference = &actor_index;
	s_actor_view *actor = (s_actor_view *)(g_actors->data +
		(*index_reference & k_record_pool_index_mask) * sizeof(s_actor_view));
	bool result = false;
	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_tracking_view *view = prop_view_get_by_index(actor->current_target_prop_ref_index);
		if (view && view->threat_level > _threat_perceived &&
			actor_behavior_find_level(*index_reference, _behavior_combat) != NONE && actor->target_type > _actor_target_none)
		{
			*direction = actor->combat_direction;
			result = direction->i * direction->i + direction->j * direction->j + direction->k * direction->k > 0.0f;
		}
	}
	return result;
}
#pragma inline_depth()

// Decide separately whether this actor may retry its path search and whether it may
// choose which props to track this tick. An actor can get both turns.
// Give each turn to at most one actor per tick. The first eligible actor to pass
// both tests gets the turn. Its wait must exceed half a second. It must also exceed
// the longest wait among eligible actors that missed that turn last tick.
// Only the path search requires actor_can_update_path_location.
// A new movement goal can request a path without waiting for this turn.
// @retail 0x1e3790
void actor_schedule_periodic_updates(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	actor->path_update_ticks++;
	actor->tracking_update_ticks++;
	bool update_path = false;
	bool path_eligible = actor_can_update_path_location(actor_index);
	if (path_eligible)
	{
		s_game_time_globals *time = g_game_time_globals;
		if (!g_ai_shared_state->path_update_used &&
			actor->path_update_ticks > g_ai_shared_state->path_wait_threshold &&
			actor->path_update_ticks * time->seconds_per_tick > k_periodic_update_interval)
		{
			actor->path_update_ticks = 0;
			g_ai_shared_state->path_update_used = true;
			update_path = true;
		}
		else if (actor->path_update_ticks > g_ai_shared_state->longest_path_wait)
			g_ai_shared_state->longest_path_wait = actor->path_update_ticks;
	}
	actor->can_update_path = update_path;

	bool update_tracking = false;
	s_game_time_globals *time = g_game_time_globals;
	if (!g_ai_shared_state->tracking_update_used &&
		actor->tracking_update_ticks > g_ai_shared_state->tracking_wait_threshold &&
		actor->tracking_update_ticks * time->seconds_per_tick > k_periodic_update_interval)
	{
		actor->tracking_update_ticks = 0;
		g_ai_shared_state->tracking_update_used = true;
		update_tracking = true;
	}
	else if (actor->tracking_update_ticks > g_ai_shared_state->longest_tracking_wait)
		g_ai_shared_state->longest_tracking_wait = actor->tracking_update_ticks;
	actor->is_tracking_update_due = update_tracking;
}

// Return the vertical jump speed in world units per second used to judge long falls.
// Class 7 means unlimited height and bypasses the jump height table. Higher classes use
// the last listed height. A nonpositive class or a failed table lookup gives zero speed.
// @retail 0x1e20b0
real actor_get_jump_speed(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	s_character_movement_view *movement_settings = (s_character_movement_view *)character_movement_settings_get(actor->character_index);
	short jump_class = movement_settings->jump_height_class;
	real result;
	if (jump_class == k_first_unrestricted_jump_class)
		result = k_unlimited_jump_speed;
	else
	{
		short index = (jump_class < k_jump_height_count ? jump_class : k_jump_height_count) - 1;
		real height = 0.0f;
		s_tag_header_globals *globals = g_globals_tag;
		if (index >= 0 && index < k_jump_height_count && globals && globals->ai_globals_count > 0)
			height = globals->ai_globals->jump_heights[index];
		result = (real)sqrt((height * 2.0f) * k_jump_gravity);
	}
	return result;
}

// Apply the actor's controls unless a player has control.
// A running local or authoritative simulation also saves them in the occupied actor slot.
// @retail 0x1e4390
void actor_apply_unit_controls(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	// moving_object_get exposes only the tag and velocity. Player control belongs to the unit.
	s_unit_record *unit = (s_unit_record *)moving_object_get(actor->unit_index);
	if (unit->controlling_player == NONE || g_local_player_assignments->control_disabled)
	{
		s_unit_control_input state;
		unit_control_state_set_defaults(&state);
		state.stance_name = actor->animation_mode;
		state.buttons = actor->unit_action_requests;
		state.throttle = actor->movement;
		// The control record stores each trigger pressure as the bits of a real.
		*(real *)&state.main_fire_pull = actor->primary_weapon_trigger;
		*(real *)&state.offhand_fire_pull = actor->offhand_weapon_trigger;
		state.aiming_mode = actor->output_aiming_mode;
		state.desired_heading = actor->output_facing;
		state.target_direction = actor->output_aiming;
		state.head_direction = actor->output_looking;
		state.eye_target_point = actor->output_point;
		if (actor->needs_reactivation)
		{
			unit_set_active(actor->unit_index, true);
			actor->needs_reactivation = false;
		}
		unit_apply_control_state(actor->unit_index, &state);
		// The shared world pointer is opaque. Its actor slots are separate from AI actor indices.
		if (unit->actor_slot_index != NONE && !g_simulation_halted &&
			((c_simulation_world_state *)g_simulation_shared_game)->role != _world_unused)
			// The simulation copies the control record as an array of 32-bit words.
			simulation_world_set_actor_control((c_simulation_world_state *)g_simulation_shared_game,
				unit->actor_slot_index, (const dword *)&state);
	}
}

enum
{
	k_character_swarm_flag = 1, /* Bits of the flags in a character's general settings */
	k_character_try_offhand_flag = 4,
	k_boarding_seat_bit = 11, /* s_seat_definition_flags::is_boarding_seat */
	k_arc_unidentified_drive = 2 /* Vehicle type 2. How it drives is unidentified. */
};

/* Samples the actor's unit or swarm and stores the result in the actor for the behaviors to read.
   For a unit, cache its motion, vehicle role, flight and airborne states, vitality, combat strength,
   facing, aim and gaze. Check whether its body marker is submerged.
   Clear the cached player weight, which favors speakers near a player when the AI chooses a spoken line.
   A swarm averages positions for its center. It clears the actor's motion cache and
   samples only the first creature's sight point, position, facing, location and velocity. */
// @retail 0x1e3b60
void actor_refresh_movement_state(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	// Both views refer to the same actor. The full view also holds the unit's motion sample.
	s_actor_view *motion = (s_actor_view *)actor;
	if (actor->is_swarm)
	{
		swarm_refresh_actor_motion(motion->swarm_index);
	}
	else
	{
		// Sample the unit before checking whether it drives a vehicle.
		s_actor_creation_definition *general_settings = character_general_settings_get(actor->character_index);
		// The motion lookup returns a partial object. Only the common fields apply to every parent.
		s_unit_record *object = (s_unit_record *)moving_object_get(actor->unit_index);
		long parent_index = object->parent_index;
		s_unit_record *parent = (s_unit_record *)(parent_index == NONE ? NULL : (byte *)moving_object_get(parent_index));
		short type = object->signed_object_type;
		// The perception record starts at the actor's head position.
		actor_sample_object_motion(actor->unit_index, (s_actor_perception_origin *)&motion->head_position);
		point3f point;
		unit_get_body_marker_position(actor->unit_index, &point);
		motion->submerged_flag = location_point_in_zone_inline(&motion->object_location, &point, NULL);
		actor->is_flying = (general_settings->flags & k_character_flying_flag) != 0 ||
			(type == _object_kind_biped && ((s_biped_record *)moving_object_get(actor->unit_index))->physics_mode == _biped_physics_flying);
		actor->is_driver = false;
		motion->is_passenger = 0;
		actor->is_gunner = false;
		motion->is_in_boarding_seat = 0;
		actor->vehicle_index = NONE;
		motion->steering_mode = _actor_steer_unit;
		actor->weapon_holder_index = NONE;

		// Any vehicle parent counts, even without a seat. Otherwise the unit itself can be the vehicle.
		// Following links created by a model variant replaces that vehicle only with another vehicle.
		long carrier = parent && parent->object_type == _object_kind_vehicle ? parent_index :
			object->object_type == _object_kind_vehicle ? actor->unit_index : NONE;
		if (carrier != NONE)
		{
			long resolved = carrier;
			long controlling_parent_index = object_get_controlling_parent(carrier);
			if (((s_object_header_view *)g_object_headers->data)[
				controlling_parent_index & k_object_pool_index_mask].type == _object_kind_vehicle)
				resolved = controlling_parent_index;
			s_unit_record *carrier_object = (s_unit_record *)moving_object_get(resolved);
			actor->vehicle_index = resolved;
			if (carrier_object->driver_index == actor->unit_index)
			{
				s_vehicle_tag_definition *definition = (s_vehicle_tag_definition *)g_tag_instances[carrier_object->definition_index & k_tag_index_mask].bytes;
				if (definition->type != _vehicle_no_drive)
				{
					actor->is_driver = true;
					motion->steering_mode = _actor_skip_steering;
					if ((bool)((definition->flags >> k_vehicle_actor_steering_bit) & 1))
					{
						if ((bool)((definition->flags >> k_vehicle_flight_bit) & 1))
						{
							actor->is_flying = true;
							motion->steering_mode = ((bool)((definition->flags >> k_vehicle_strafe_bit) & 1)) ?
								_actor_steer_flight : _actor_steer_forward_flight;
						}
						else if ((bool)((definition->flags >> k_vehicle_strafe_bit) & 1))
							motion->steering_mode = _actor_steer_strafing_vehicle;
						else
						{
							// Only these three vehicle types steer along turning circles.
							short vehicle_type = definition->type;
							if (vehicle_type == _vehicle_wheel_drive || vehicle_type == _vehicle_differential_drive ||
								vehicle_type == k_arc_unidentified_drive)
								motion->steering_mode = _actor_steer_by_arc;
						}
					}
				}
			}
		}

		// A gunner needs a weapon the character knows how to use.
		parent_index = object->parent_index;
		if (parent_index != NONE)
		{
			s_object_header_view *header = &((s_object_header_view *)g_object_headers->data)[parent_index & k_object_pool_index_mask];
			if ((1 << header->type) & k_object_unit_mask)
			{
				parent = (s_unit_record *)header->object;
				if (parent->gunner_index == actor->unit_index)
				{
					long holder = NONE;
					long held = unit_find_usable_weapon(parent_index, &holder);
					if (held != NONE && actor_get_character_weapon_settings(actor_index,
						moving_object_get(held)->tag_index))
					{
						actor->is_gunner = true;
						actor->weapon_holder_index = holder;
					}
				}
				if (!actor->is_gunner && !actor->is_driver && object->parent_seat_index != NONE)
				{
					// The unit tag stores the seat definitions in an untyped array.
					s_unit_definition const *definition = (s_unit_definition const *)g_tag_instances[parent->definition_index & k_tag_index_mask].bytes;
					motion->is_in_boarding_seat = (byte)((((s_unit_seat_definition *)definition->unit.seats.address)
						[object->parent_seat_index].flag_bits >> k_boarding_seat_bit) & 1);
				}
			}
		}
		if (object->parent_index != NONE)
			motion->is_passenger = !actor->is_driver;
		if (actor_can_update_path_location(actor_index))
		{
			actor->sector_index = NONE;
			motion->cached_location_flag = 0;
		}

		// Only a biped with no vehicle or active pose counts as airborne after 0.2 seconds
		// off the ground. A pose is an action such as a vault, a climb or taking cover.
		actor->is_airborne = false;
		if (object->object_type == _object_kind_biped && actor->vehicle_index == NONE)
		{
			s_biped_record *unit = (s_biped_record *)moving_object_get(actor->unit_index);
			if (unit->airborne_ticks * g_game_time_globals->seconds_per_tick >= k_airborne_delay &&
				UNIT_ACTIONS_GET(unit)->pose_mode == _unit_pose_none)
				actor->is_airborne = true;
		}

		// Drivers face along the vehicle. Ground movement only needs a horizontal heading.
		if (actor->is_driver)
			object_get_facing_vector(actor->vehicle_index, &actor->forward);
		else
			object_get_facing_vector(actor->unit_index, &actor->forward);
		if (!actor->is_flying)
		{
			if (normalize2d(&actor->forward.xy) > 0.0f)
				actor->forward.k = 0.0f;
			else
				actor->forward = *g_real_math_forward3d;
		}

		// A gunner aims from the weapon holder but still looks from the unit.
		if (actor->is_gunner)
		{
			long holder_index = actor->weapon_holder_index;
			s_object_header_view *header = &((s_object_header_view *)g_object_headers->data)[holder_index & k_object_pool_index_mask];
			s_unit_record *holder = (s_unit_record *)header->object;
			byte aim_along_facing = 0;
			if (header->type == _object_kind_vehicle)
				aim_along_facing = (byte)((((s_vehicle_tag_definition *)g_tag_instances[holder->definition_index & k_tag_index_mask].bytes)->flags >>
					k_vehicle_aim_along_facing_bit) & 1);
			if (aim_along_facing)
				object_get_facing_vector(holder_index, &motion->aim_direction);
			else
				motion->aim_direction = holder->aim_direction;
		}
		else
			motion->aim_direction = object->aim_direction;
		motion->look_direction = object->look_vector;
		vector3f *left = &motion->look_left;
		vector3f *upward = &motion->look_upward;
		cross3f_staged(g_real_math_up3d, &motion->look_direction, left);
		vector3f_normalize_get_length(left);
		cross3f_staged(&motion->look_direction, left, upward);

		// Cover checks use the unit's vitality, and threat assessment uses its lingering damage.
		motion->body_vitality_bits = object->body_vitality_bits;
		motion->shield_vitality_bits = object->shield_vitality_bits;
		motion->recent_body_damage = object->lingering_body_damage;
		motion->recent_shield_damage = object->lingering_shield_damage;
	}
	motion->combat_strength = unit_get_combat_strength(actor->unit_index);
	motion->has_cached_player_weight = 0;
}

enum
{
	k_damage_callout = 3,
	k_dialogue_animation_channel = 12,
	k_damage_animation_seconds = 2,
	k_check_attached_projectiles_damage_type = 11,
	k_default_projectile_limit = 50,
	k_trade_for_stronger_weapon = 0xbc,
	k_trade_for_weaker_weapon = 0xbd,
	k_trade_for_equivalent_weapon = 0xbe
};
#define k_player_damage_weight 0.2f
#define k_nonhostile_hit_attention_seconds 0.6f
#define k_damage_animation_blend_seconds 0.5f

// Record the attacker and damage, space spoken reactions more than a second apart and check whether to flee from
// attached projectiles.
// @retail 0x1e2570
void __stdcall actor_on_damage(long actor_index, word damage_type, long attacker_index, real amount, long damage_direction_address)
{
	// The victim needs its own reference to the clump's prop. An awake actor can request a missing one.
	long prop_ref_index = NONE;
	if (attacker_index != NONE)
	{
		prop_ref_index = actor_resolve_object_prop(attacker_index, actor_index, true);
		if (prop_ref_index != NONE)
		{
			s_prop_ref *reference = prop_ref_get(prop_ref_index);
			if (reference->tracking_index == NONE && g_ai_prop_types_table[reference->type].tracking_mode == _prop_track_by_priority)
				prop_tracking_ensure(actor_index, prop_ref_index, k_prop_high_priority);
			actor_force_prop_update(actor_index, prop_ref_index);
			s_prop_tracking_view *view = NULL;
			if (reference->tracking_index != NONE)
			{
				s_prop_tracking *tracking = tracking_get(reference->tracking_index);
				if (tracking)
					view = &tracking->view;
			}
			s_ai_prop *prop = prop_get(reference->prop_index);
			if (view)
			{
				if (prop->is_player_controlled)
					view->weighted_damage_from_prop = amount * k_player_damage_weight + view->weighted_damage_from_prop;
				else
					view->weighted_damage_from_prop = amount + view->weighted_damage_from_prop;
				view->attacker_age_ticks = 0;
				view->is_recent_attacker = true;
			}
			// The clump counts at most one per hit, even before the victim perceives the attacker.
			prop->damage_to_clump += amount > 1.0f ? 1.0f : amount;
			if (reference->state < _prop_perceived)
				prop_ref_index = NONE;

			// For a victim with a vehicle, a hit from a nonhostile player can add 0.6 seconds
			// to the attention timer. The attacker needs a player index. Its AI slot must
			// match the selected slot or be NONE, which clears the selection but still adds time.
			if (prop->is_player_controlled && !prop->is_hostile)
			{
				s_actor_view *actor = actor_get(actor_index);
				if (actor->vehicle_index != NONE)
				{
					long player_index = object_get(attacker_index)->player_index;
					if (player_index != NONE)
					{
						short ai_player_slot = ai_player_index_get(player_index);
						if (ai_player_slot == actor->attention_player_slot || ai_player_slot == NONE)
						{
							actor->attention_player_slot = ai_player_slot;
							actor->player_attention_ticks += (short)real_to_long((real)g_game_time_globals->ticks_per_second * k_nonhostile_hit_attention_seconds);
						}
					}
				}
			}
		}
		// Damage reports carry the optional direction as a 32-bit address.
		actor_react_to_attacker(actor_index, prop_ref_index, (vector3f const *)damage_direction_address);
	}

	s_actor_view *actor = actor_get(actor_index);
	// Only positive damage counts toward a taunt or a spoken reaction.
	// If the actor has a unit, it also requests a half-second blend toward a dialogue animation channel,
	// even if nothing is said. The two-second dialogue_animation_ticks timer requests a fade-out when it expires.
	if (amount > 0.0f)
	{
		long time = g_game_time_globals->game_time;
		// The first positive hit opens a chance to speak. The next needs a gap of more
		// than a second. Each chance resets the timer, even without a unit to speak.
		// Separate lookups keep the compiler from reusing the actor pointer here.
		if (actor_get(actor_index)->last_damage_callout_time == NONE
			|| time - actor_get(actor_index)->last_damage_callout_time > g_game_time_globals->ticks_per_second)
		{
			if (actor->unit_index != NONE)
				vocalization_request(k_damage_callout, actor->unit_index, attacker_index, NONE, damage_type, NULL);
			actor->last_damage_callout_time = time;
		}
		actor->damage_since_taunt += amount;
		if (actor->unit_index != NONE)
		{
			actor = actor_get(actor_index);
			short ticks = g_game_time_globals->ticks_per_second * k_damage_animation_seconds;
			unit_animation_channel_blend_set(actor->unit_index, k_dialogue_animation_channel, 1.0f, k_damage_animation_blend_seconds);
			actor->dialogue_animation_ticks = ticks;
		}
	}

	// This test runs even at zero damage. The first combining projectile sets the flee threshold.
	// All attached projectiles with the flag count, even those with a different definition.
	if (damage_type == k_check_attached_projectiles_damage_type)
	{
		actor = actor_get(actor_index);
		if (actor->unit_index != NONE)
		{
			long child_index = object_get(actor->unit_index)->first_child_index;
			s_projectile_definition *first_definition = NULL;
			short count = 0;
			short limit = k_default_projectile_limit;
			while (child_index != NONE)
			{
				s_slot_object_view *child = object_get(child_index);
				if (child->type == _object_kind_projectile)
				{
					s_projectile_definition *definition = (s_projectile_definition *)g_tag_instances[child->tag_index & k_tag_index_mask].bytes;
					if (TEST_FIELD_BIT(definition->flag_bits.combines_attached_projectiles))
					{
						if (!first_definition)
						{
							limit = definition->maximum_attached_count;
							first_definition = definition;
						}
						count++;
					}
				}
				child_index = child->next_sibling_index;
			}
			// Insertion mode 0 asks the chooser to try fleeing first in the top group.
			if (count >= limit)
				actor_behavior_queue_request(actor_index, _behavior_flee_projectile, k_flee_request_ticks,
					k_flee_request_priority, _behavior_top, NONE, _insertion_first);
		}
	}
}

// Request a spoken reaction to a player trade by comparing the weapons' combat strengths.
// An empty hand counts as zero. Only an actor with a unit can request a line.
// @retail 0x1e18f0
void __fastcall actor_on_weapon_trade(long actor_index, long old_weapon, long player_index, long new_weapon)
{
	// The player and new weapon indices stay on the stack across tag lookups to match the original's code.
	long const *player_reference = &player_index;
	long const *weapon_reference = &new_weapon;
	s_player_datum *player = PLAYER_DATUM_AT(*player_reference);
	real old_strength = 0.0f;
	real new_strength = 0.0f;
	if (old_weapon != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(old_weapon);
		old_strength = ((s_weapon_definition const *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes)->combat_strength;
	}
	if (*weapon_reference != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(*weapon_reference);
		new_strength = ((s_weapon_definition const *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes)->combat_strength;
	}
	if (new_strength > old_strength)
	{
		if (actor_get(actor_index)->unit_index != NONE)
			vocalization_request(k_trade_for_stronger_weapon, actor_get(actor_index)->unit_index, player->unit_index, NONE, NONE, NULL);
	}
	else if (old_strength > new_strength)
	{
		if (actor_get(actor_index)->unit_index != NONE)
			vocalization_request(k_trade_for_weaker_weapon, actor_get(actor_index)->unit_index, player->unit_index, NONE, NONE, NULL);
	}
	else if (actor_get(actor_index)->unit_index != NONE)
		vocalization_request(k_trade_for_equivalent_weapon, actor_get(actor_index)->unit_index, player->unit_index, NONE, NONE, NULL);
}

// Bits of s_squad_starting_location::flags, then values of its movement_mode.
enum
{
	k_start_unalerted_flag = 1,
	k_start_hidden_flag = 0x10,
	k_start_climbing = 1,
	k_start_flying = 2,
	// Indices of these fields when actor_initialize_unit_loadout reads the vitality settings as an array of reals.
	// Keep the array reads there. Direct field access changes how the compiler pairs the loads.
	k_body_vitality = offsetof(s_character_vitality_settings, body_vitality) / sizeof(real),
	k_shield_vitality = offsetof(s_character_vitality_settings, shield_vitality) / sizeof(real),
	k_high_difficulty_body_vitality = offsetof(s_character_vitality_settings, high_difficulty_body_vitality) / sizeof(real),
	k_high_difficulty_shield_vitality = offsetof(s_character_vitality_settings, high_difficulty_shield_vitality) / sizeof(real)
};

// Creates a unit or swarm and returns its actor index or NONE. With substitute set, the squad can
// follow a chain of character replacements. Placement weapons and grenades override squad defaults.
// If actor creation fails, the new unit or swarm is discarded.
// @retail 0x1e0850
long __stdcall actor_create_from_placement(long character_index, long squad_index, s_squad_starting_location const *placement, bool substitute)
{
	long actor_index = NONE;
	{
		s_character_definition *definition = (s_character_definition *)g_tag_instances[character_index & k_tag_index_mask].bytes;
		long unit_index = NONE, swarm_index = NONE;
		s_actor_creation_definition *general_settings = character_general_settings_get(character_index);
		// Indexing squads directly changes the generated code for this optional placement.
		s_squad_placement_definition *squad = squad_index == NONE ? NULL :
			(s_squad_placement_definition *)(g_scenario->squad_bytes + (squad_index & k_record_pool_index_mask) * sizeof(s_squad_placement_definition));

		// A replacement can itself name another character to try.
		if (substitute && squad && squad_index != NONE)
		{
			bool replace = true;
			while (replace && definition->substitute_character_index != NONE)
			{
				bool use_probability_roll = false;
				real probability = 0.0f;
				bool forced = false;
				squad_get_character_substitution_chance(character_index, squad->substitution_mode, &use_probability_roll, &forced, &probability);
				replace = use_probability_roll ? squad_roll_character_substitution((short)squad_index, probability) : forced;
				if (replace)
				{
					character_index = definition->substitute_character_index;
					definition = (s_character_definition *)g_tag_instances[character_index & k_tag_index_mask].bytes;
					general_settings = character_general_settings_get(character_index);
				}
			}
		}
		if (general_settings)
		{
			bool start_inactive = false;
			if (squad)
				start_inactive = (squad->flags >> k_start_inactive_bit) & 1;

			// A swarm reads the same placement with 32-bit flags and supplies its own creatures.
			// A single unit needs a model and a loadout.
			if (general_settings->flags & k_character_swarm_flag)
			{
				swarm_index = swarm_create_from_placement(character_index, (s_swarm_placement const *)placement);
			}
			else
			{
				s_object_placement_data creation;
				object_placement_set_defaults(&creation, definition->unit_definition_index, NONE, NULL);
				path_point_get_world_position(&placement->position, &creation.position);
				long variant = placement->variant;
				if (!variant)
					variant = actor_choose_character_variant(character_index);
				creation.model_variant_override = variant;
				yaw_pitch_get_forward_and_up(&creation.forward, &creation.up, &placement->facing);
				unit_index = object_new_from_placement(&creation);
				if (unit_index != NONE)
				{
					// For each weapon the starting location takes precedence over the squad.
					// The scenario stores the palette as bytes. Each entry names a weapon tag.
					long primary = NONE, secondary = NONE;
					short grenade = NONE;
					s_loaded_scenario *scenario = g_scenario;
					long primary_index = NONE;
					if (placement->primary_weapon_index != NONE)
						primary_index = placement->primary_weapon_index;
					else if (squad && squad->primary_weapon_index != NONE)
						primary_index = squad->primary_weapon_index;
					if (primary_index >= 0 && primary_index < scenario->weapon_palette_count)
						primary = ((s_scenario_palette_entry *)scenario->weapon_palette)[primary_index].tag_index;
					long secondary_index = NONE;
					if (placement->secondary_weapon_index != NONE)
						secondary_index = placement->secondary_weapon_index;
					else if (squad && squad->secondary_weapon_index != NONE)
						secondary_index = squad->secondary_weapon_index;
					if (secondary_index >= 0 && secondary_index < scenario->weapon_palette_count)
						secondary = ((s_scenario_palette_entry *)scenario->weapon_palette)[secondary_index].tag_index;

					// Zero inherits the squad's choice or leaves grenade at NONE without one.
					// Other choices are one-based. The temporary placement's NONE thus passes -2.
					// A direct squad field read changes the generated branch.
					short grenade_index = placement->grenade_type;
					if (grenade_index - 1 != NONE)
						grenade = grenade_index - 1;
					else if (squad && *(short *)((byte *)squad + (long)offsetof(s_squad_placement_definition, grenade_type)) - 1 != NONE)
						grenade = *(short *)((byte *)squad + (long)offsetof(s_squad_placement_definition, grenade_type)) - 1;
					actor_initialize_unit_loadout(primary, character_index, unit_index, secondary, grenade);
					actor_index = actor_initialize_unit_controller(character_index, squad_index, unit_index, start_inactive);
				}
			}

			// A swarm gets one actor for all the creatures that joined.
			if (swarm_index != NONE)
				actor_index = actor_create_with_swarm_support(character_index, squad_index, NONE, swarm_index, start_inactive);
			if (actor_index != NONE)
			{
				s_actor_view *actor = actor_get(actor_index);
				if (placement->flags & k_start_unalerted_flag)
					actor->alert_state = k_alert_inactive;
				/* A positive distance sends the actor straight ahead from its starting position. */
				if (placement->movement_distance > 0.0f)
				{
					point3f position;
					path_point_get_world_position(&placement->position, &position);
					vector3f direction;
					direction.i = (real)(cos(placement->facing.i) * cos(placement->facing.j));
					direction.j = (real)(sin(placement->facing.i) * cos(placement->facing.j));
					direction.k = (real)sin(placement->facing.j);
					actor_start_directional_move(actor_index, &position, &direction, placement->movement_distance, NONE);
				}
				if (actor->unit_index != NONE)
				{
					// Request flight or climbing without the entry animation.
					switch (placement->movement_mode)
					{
					case k_start_flying:
					{
						s_character_movement_view *movement = (s_character_movement_view *)character_movement_settings_get(actor->character_index);
						if (movement && (movement->flags & k_movement_flight_flag))
						{
							s_unit_request request;
							request.type = _unit_request_takeoff;
							request.takeoff.immediate = true;
							unit_request_dispatch(actor->unit_index, &request);
						}
						break;
					}
					case k_start_climbing:
					{
						vector3f forward;
						object_get_facing_in_world(actor->unit_index, &forward, NULL);
						forward.k = 0.0f;
						if (vector3f_normalize_get_length(&forward) > 0.0f)
						{
							s_unit_request request;
							request.type = _unit_request_enter_vertical;
							object_get_world_position(actor->unit_index, &request.vertical.point);
							request.vertical.facing.x = forward.i * -1.0f;
							request.vertical.facing.y = forward.j * -1.0f;
							request.vertical.immediate = true;
							unit_request_dispatch(actor->unit_index, &request);
						}
						break;
					}
					}
				}
				if (actor->unit_index != NONE)
				{
					// The actor records whether its current weapon has a deployed form.
					long weapon = unit_inventory_weapon_index(actor->unit_index, ai_object_get(actor->unit_index)->current_weapon);
					if (weapon != NONE &&
						((s_weapon_definition const *)g_tag_instances[ai_object_get(weapon)->definition_index & k_tag_index_mask].bytes)->deployed_definition_index != NONE)
						actor->has_deployable_weapon = true;
				}
				if (actor->unit_index != NONE && (placement->flags & k_start_hidden_flag))
					object_hide_or_show(actor->unit_index, true);
				simulation_unit_begin_actor(unit_index);
			}
			else
			{
				// Either the unit or swarm failed to spawn, or its controller failed.
				// Only the latter leaves a unit or swarm to discard.
				if (unit_index != NONE)
					object_request_deletion(unit_index);
				else if (swarm_index != NONE)
					swarm_delete(swarm_index);
			}
		}
	}
	return actor_index;
}

// Sets body and shield limits before equipping the unit. Both limits change only if the character
// supplies vitality settings and at least one resulting limit is positive.
// Each weapon created but refused by the unit is marked for deletion.
// @retail 0x1e04a0
void actor_initialize_unit_loadout(long primary_tag, long character_index, long unit_index, long secondary_tag, short grenade_type)
{
	// Only the campaign uses the high limits. If either is positive, Legendary uses both
	// and Heroic averages them with the base limits. Otherwise both use the base limits.
	real *limits = (real *)character_vitality_settings_get(character_index);
	if (limits)
	{
		short difficulty = g_current_game->game_mode == _game_mode_campaign_level ?
			g_current_game->difficulty : (short)_game_difficulty_normal;
		real body, shield;
		switch (difficulty)
		{
		case _game_difficulty_legendary:
			body = limits[k_high_difficulty_body_vitality];
			shield = limits[k_high_difficulty_shield_vitality];
			if (body <= 0.0f && shield <= 0.0f)
			{
				body = limits[k_body_vitality];
				shield = limits[k_shield_vitality];
			}
			break;
		case _game_difficulty_heroic:
			if (limits[k_high_difficulty_body_vitality] <= 0.0f && limits[k_high_difficulty_shield_vitality] <= 0.0f)
			{
				body = limits[k_body_vitality];
				shield = limits[k_shield_vitality];
			}
			else
			{
				body = (limits[k_body_vitality] + limits[k_high_difficulty_body_vitality]) * 0.5f;
				shield = (limits[k_high_difficulty_shield_vitality] + limits[k_shield_vitality]) * 0.5f;
			}
			break;
		default:
			body = limits[k_body_vitality];
			shield = limits[k_shield_vitality];
			break;
		}
		if (g_current_game->game_mode == _game_mode_campaign_level && g_campaign_modifiers_active[_campaign_modifier_double_vitality])
		{
			body *= 2.0f;
			shield *= 2.0f;
		}
		if (body > 0.0f || shield > 0.0f)
			object_set_vitality_limits(unit_index, &body, &shield);
	}

	// Specifying a primary strips weapons before creation, even if creation fails. Grenades stay.
	byte placement[sizeof(s_object_placement_data)];
	if (primary_tag != NONE)
	{
		unit_strip_weapons(unit_index);
		object_placement_set_defaults(placement, primary_tag, unit_index, NULL);
		long weapon = object_new_from_placement(placement);
		if (weapon != NONE && !unit_give_weapon(unit_index, weapon, _give_weapon_best_immediate))
			object_request_deletion(weapon);
	}

	// The secondary can enter the regular inventory if the other hand is disallowed or fails.
	if (secondary_tag != NONE)
	{
		object_placement_set_defaults(placement, secondary_tag, unit_index, NULL);
		long weapon = object_new_from_placement(placement);
		if (weapon != NONE)
		{
			s_actor_creation_definition *general_settings = character_general_settings_get(character_index);
			if (!((general_settings->flags & k_character_try_offhand_flag) && unit_give_weapon(unit_index, weapon, _give_weapon_offhand)) &&
				!unit_give_weapon(unit_index, weapon, _give_weapon_best_immediate))
				object_request_deletion(weapon);
		}
	}

	// Both ends of the grenade count range are possible.
	if (grenade_type != NONE)
	{
		s_character_grenade_settings *settings = (s_character_grenade_settings *)character_grenade_settings_get(character_index, grenade_type);
		if (settings)
		{
			short lower = settings->minimum_count;
			short upper = (short)(settings->maximum_count + 1);
			long count = ((random_next(&g_random_seeds->deterministic_seed) * (upper - lower)) >> (long)k_random_result_shift) + lower;
			unit_give_grenades(unit_index, grenade_type, count);
		}
	}
}

extern long g_ai_current_actor_index;
bool actor_can_update(long actor_index);

// Runs perception, decisions and behavior for one tick if the actor can update.
// It updates a swarm with a nonzero index or prepares movement, aim and fire for a unit.
// A player-controlled unit keeps the player's input while player control is enabled.
// @retail 0x1e34e0
void actor_run_behavior_tick(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	g_ai_current_actor_index = actor_index;
	if (actor->can_update)
	{
		actor_behavior_stamp_running(actor_index);
		actor_schedule_periodic_updates(actor_index);
		actor_refresh_sight_and_memory(actor_index);
		actor_update_squad_reassignment(actor_index);
		dynamic_firing_points_update_actor(actor_index);
		actor_assess_combat_situation(actor_index);
		actor_update_threat_and_friendly_fire(actor_index);
		actor_update_timers(actor_index);

		// The movement goal survives when last tick's orders are cleared.
		s_actor_view *current = actor_get(actor_index);
		memset(&current->aiming_mode, 0, offsetof(s_actor_view, goal_type) - offsetof(s_actor_view, aiming_mode));
		current->requested_animation_mode = NONE;
		current->axis_override = NONE;
		command_script_update_queue(actor_index);
		actor_behavior_run_decision_step(actor_index);
		actor_behavior_current_tick(actor_index);
		actor_reset_unit_controls(actor_index);
		actor_behavior_current_update_controls(actor_index);
		if (actor->is_swarm)
		{
			// This test excludes index zero. actor_can_update already rejects a missing swarm.
			if (actor->swarm_index)
				swarm_update(actor_index);
		}
		else
		{
			command_script_apply_controls(actor_index);
			actor_update_path_following(actor_index);
			actor_update_movement(actor_index);
			actor_update_looking(actor_index);
			actor_update_weapon_fire(actor_index);
			actor_apply_unit_controls(actor_index);
		}
	}
	g_ai_current_actor_index = NONE;
}

// Update awake actors for one tick. Give them turns at sight checks and remove those marked for deletion.
// Only actors above inactive activity mode that pass actor_can_update run behaviors.
// All their movement samples are ready before the first behavior runs.
// @retail 0x1e2f50
void actor_update_all()
{
	// Carry the longest unserved waits into this tick and reopen both update slots.
	s_ai_globals *globals = g_ai_shared_state;
	globals->path_wait_threshold = globals->longest_path_wait;
	globals->searched_firing_positions = false;
	globals->unused_update_flag = false;
	globals->path_update_used = false;
	globals->tracking_update_used = false;
	globals->longest_path_wait = 0;
	globals->tracking_wait_threshold = globals->longest_tracking_wait;
	globals->longest_tracking_wait = 0;

	// Selection resumes after the last actor offered a sight check. It precedes deletion
	// and activity tests, so a selected actor may never make the check.
	long last_actor_index = 0;
	short remaining = k_sight_check_slots_per_tick;
	s_actor_iterator iterator;
	if (globals->active)
	{
		iterator.iterator.data = g_actors;
		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.active_only = true;
	}
	s_actor_view *actor;
	// The iterator returns untyped records. The repeated setup matches the original's code.
	// Keep byte stores here so the compiler reloads the iterator index after a selection.
	while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
		((byte *)actor)[offsetof(s_actor_view, can_run_sight_check)] = false;
	if (globals->active)
	{
		iterator.iterator.data = g_actors;
		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.active_only = true;
	}
	while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
	{
		if (remaining <= 0)
			break;
		if ((short)iterator.actor_index > globals->sight_check_cursor)
		{
			((byte *)actor)[offsetof(s_actor_view, can_run_sight_check)] = true;
			--remaining;
		}
		last_actor_index = iterator.actor_index;
	}

	// Wrap once. If slots remain, start at the beginning again next tick.
	if (remaining > 0)
	{
		if (globals->active)
		{
			iterator.iterator.data = g_actors;
			iterator.iterator.index = NONE;
			iterator.iterator.datum_index = NONE;
			iterator.active_only = true;
		}
		while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
		{
			if (remaining <= 0)
				break;
			if ((short)iterator.actor_index > globals->sight_check_cursor)
				break;
			last_actor_index = iterator.actor_index;
			((byte *)actor)[offsetof(s_actor_view, can_run_sight_check)] = true;
			--remaining;
		}
		if (remaining > 0)
			last_actor_index = NONE;
	}
	globals->sight_check_cursor = (short)last_actor_index;

	// Save the unit and swarm indices before unlinking an actor marked for removal.
	ai_assault_update();
	actor_iterator_initialize(&iterator, true);
	while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
	{
		if (actor->pending_deletion)
		{
			long index = iterator.actor_index;
			s_actor_view *current = actor_get(index);
			long unit_index = current->unit_index, swarm_index = current->swarm_index;
			actor_remove_and_adjust_drops(index);
			if (unit_index != NONE)
				object_request_deletion(unit_index);
			else if (swarm_index != NONE)
				swarm_delete(swarm_index);
		}
		else if (actor->activity_mode > _activity_inactive)
		{
			long index = iterator.actor_index;
			g_ai_current_actor_index = index;
			if (actor_can_update(index))
				actor_refresh_movement_state(index);
		}
	}

	// Each behavior can now see the current positions of the other actors that update.
	actor_iterator_initialize(&iterator, true);
	while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
		if (actor->activity_mode > _activity_inactive)
			actor_run_behavior_tick(iterator.actor_index);
}

enum
{
	k_swarm_spawn_throw_flag = 2,
	k_default_death_spawn_attempts = 3
};

// Spawns an actor with point as the origin and returns its index or NONE.
// The dead unit's current actor, if any, supplies the squad and cleanup eligibility.
// A squadless actor gets an immediate activation attempt. A nonpositive count gives
// a swarm three spawn attempts. Only creatures that join count toward its size.
// @retail 0x1e0fe0
long actor_spawn_on_unit_death(point3f const *point, long unit_index, long character_index, short creature_count)
{
	s_unit_record *object = UNIT_RECORD_AT(unit_index);
	// The address keeps the requested count on the stack through placement construction.
	short const *creature_count_reference = &creature_count;
	long squad_index = NONE;
	bool cleanup_eligible = false;
	s_actor_spawn_placement placement;
	placement.position = *point;
	placement.binding_index = NONE;
	placement.yaw = 0.0f;
	placement.pitch = 0.0f;
	// The throw flag launches swarm creatures upward in random directions.
	// Each starts above the origin, offset further along its launch direction.
	placement.flags = k_swarm_spawn_throw_flag;
	short requested_spawn_count = *creature_count_reference;
	placement.creature_count = requested_spawn_count > 0 ? requested_spawn_count : k_default_death_spawn_attempts;
	long previous = object->actor_index;
	if (previous != NONE)
	{
		s_actor_view *actor = actor_get(previous);
		squad_index = actor->squad_index;
		cleanup_eligible = actor->is_cleanup_eligible;
	}
	// The temporary placement has the layout of a squad starting location.
	long result = actor_create_from_placement(character_index, squad_index, (s_squad_starting_location const *)&placement, false);
	if (result != NONE)
	{
		s_actor_view *actor = actor_get(result);
		if (actor->squad_index == NONE)
		{
			actor->reassignment_ticks = g_game_time_globals->ticks_per_second;
			actor->awaiting_squad_flag = true;
			actor_change_activation(result, true);
		}
		actor->is_cleanup_eligible = cleanup_eligible;
		if (actor->is_swarm && actor->swarm_index != NONE)
		{
			// A biped on stable support can pass platform velocity to the swarm as an impulse.
			// The platform must be active and rotate its riders.
			dword mask = 1;
			// The second pointer keeps the type test separate in the original code.
			s_unit_record *dead_unit = object;
			mask <<= dead_unit->object_type;
			if ((mask & k_object_biped_flag) && biped_has_stable_support(unit_index))
			{
				vector3f velocity;
				if (object_get_platform_velocity(unit_index, &velocity, true))
					swarm_apply_impulse(actor->swarm_index, &velocity);
			}
		}
	}
	return result;
}

// Try to add the attached projectile to the actor's known objects if its hazard radius is positive.
// @retail 0x1e2930
void __stdcall actor_on_projectile_attached(long object_index, long actor_index)
{
	// Taking the address keeps the index on the stack across the tag lookup.
	long const *actor_reference = &actor_index;
	s_ai_object *object = ai_object_get(object_index);
	if (((s_projectile_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes)->hazard_radius > 0.0f)
		actor_update_object_knowledge(*actor_reference, object_index, _knowledge_contact, NONE, NONE, NONE);
}

// Returns whether the actor can update this tick. A false result can mean the actor no longer exists.
// An actor whose level section (BSP) differs from the loaded one must be able to activate there.
// On failure it saves its squad for later reassignment, leaves it and sleeps.
// @retail 0x1e35f0
bool actor_can_update(long actor_index)
{
	bool is_swarm = actor_get(actor_index)->is_swarm;
	s_actor_view *actor = actor_get(actor_index);
	bool result = true;
	if (is_swarm && actor->swarm_index == NONE)
	{
		long object_index = actor->unit_index;
		// Volatile preserves the second read and the saved stack slot across removal.
		long const *swarm_index = &actor->swarm_index;
		volatile long saved_swarm_index = *swarm_index;
		// Losing the swarm releases the actor here. The original still checks the BSP
		// and writes can_update through the released slot before returning false.
		actor_remove_and_adjust_drops(actor_index);
		if (object_index != NONE)
			object_request_deletion(object_index);
		else
		{
			long captured_index = saved_swarm_index;
			if (captured_index != NONE)
				swarm_delete(captured_index);
		}
		result = false;
	}
	else
		actor->has_attempted_path_search = false;
	if (actor->bsp_index != g_scenario_loaded_structure && !actor_update_bsp_locations(actor_index))
	{
		actor->intended_squad_index = actor->squad_index;
		squad_remove_actor(actor_index, false);
		actor_add_to_unassigned_list(actor_index);
		s_actor_view *current = actor_get(actor_index);
		if (current->is_awake)
		{
			current->is_awake = false;
			current->deactivation_time = g_game_time_globals->game_time;
			--g_ai_shared_state->awake_actor_count;
		}
		result = false;
	}
	actor->can_update = result;
	return result;
}

// No object of this class exists. Its one function takes the actor index in place of the object's address.
class c_actor_removal
{
public:
	__declspec(noinline) void actor_remove_with_objects(bool free_immediately);
};

// Removes the actor and deletes its swarm or unit. The unit can be freed immediately or queued for deletion.
// The member call carries the actor index in the this register.
// @retail 0x1e2990
void c_actor_removal::actor_remove_with_objects(bool free_immediately)
{
	s_actor_view *actor = actor_get((long)this);
	long object_index = actor->unit_index;
	long swarm_index = actor->swarm_index;
	actor_remove_and_adjust_drops((long)this);
	if (object_index != NONE)
	{
		if (free_immediately)
		{
			object_prepare_for_freeing(object_index, true);
			object_free_with_children(object_index, true);
		}
		else
			object_request_deletion(object_index);
	}
	else if (swarm_index != NONE)
		swarm_delete(swarm_index);
}

// A dying unit requests primary fire for both hands. The main-hand button pulses every quarter second.
enum { k_death_fire_buttons = (1 << _unit_input_main_primary_bit) | (1 << _unit_input_offhand_primary_bit) };
#define k_death_fire_minimum_chance 0.1f
#define k_death_fire_maximum_chance 0.6f
#define k_death_fire_aim_distance 3.0f
#define k_death_fire_chance_multiplier 4.0f
#define k_death_fire_minimum_seconds 0.8f
#define k_death_fire_maximum_seconds 1.3f

// Removes the actor and frees its record, but keeps its unit or swarm.
// First adjusts the drops of its unit, if any, and counts the loss if the actor belongs to a clump.
// A caller that also deletes the unit or swarm must save unit_index and swarm_index before the call.
// A dying unit can keep firing until it drops its weapons.
// @retail 0x1e2a90
void actor_remove_and_adjust_drops(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_character_weapon_settings *weapon_options = (s_character_weapon_settings *)actor_get_current_weapon_settings(actor_index);
	// The actor must be in alert mode with alertness at or above k_alert_fast_notice.
	// Its unit must still be active, with time left before the drop and a weapon in either hand.
	if (actor->activity_mode == _activity_alert && actor->alert_state >= k_alert_fast_notice && actor->unit_index != NONE)
	{
		s_ai_object *unit = ai_object_get(actor->unit_index);
		s_record_pool *objects = g_object_headers;
		// The full unit record supplies the signed timer and offhand slot missing from the AI view.
		if ((unit->unit_flags & k_unit_active_flag) && ((s_unit_record *)unit)->signed_weapon_drop_ticks > 0 &&
			(unit_inventory_weapon_index(actor->unit_index,
				((s_ai_object_header *)objects->data)[actor->unit_index & k_object_pool_index_mask].object->current_weapon) != NONE ||
			unit_inventory_weapon_index(actor->unit_index,
				((s_unit_record *)((s_ai_object_header *)objects->data)[actor->unit_index & k_object_pool_index_mask].object)->weapon_slots[_unit_hand_offhand]) != NONE))
		{
			real probability;
			if (weapon_options)
			{
				probability = weapon_options->death_fire_chance < k_death_fire_minimum_chance ? k_death_fire_minimum_chance :
					(weapon_options->death_fire_chance > k_death_fire_maximum_chance ? k_death_fire_maximum_chance : weapon_options->death_fire_chance);
			}
			else
				probability = k_death_fire_minimum_chance;
			// Aggressive pursuit or a firing target at short aim distance raises the chance up to the same cap.
			if (actor->is_pursuing_aggressively || (actor->target_type > _actor_target_none &&
				actor->aim_distance < k_death_fire_aim_distance))
			{
				real increased = probability * k_death_fire_chance_multiplier;
				if (increased > k_death_fire_maximum_chance)
					increased = k_death_fire_maximum_chance;
				probability = probability > increased ? probability : increased;
			}
			if (probability > random_draw_fraction(&g_random_seeds->deterministic_seed))
			{
				real firing_seconds;
				if (weapon_options && weapon_options->death_fire_duration != 0.0f)
				{
					firing_seconds = weapon_options->death_fire_duration < k_death_fire_minimum_seconds ? k_death_fire_minimum_seconds :
						(weapon_options->death_fire_duration > k_death_fire_maximum_seconds ? k_death_fire_maximum_seconds : weapon_options->death_fire_duration);
				}
				else
					firing_seconds = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, k_death_fire_minimum_seconds, k_death_fire_maximum_seconds);
				// The same duration sets forced fire for both hands and the delay before the weapons drop.
				long ticks = game_time_seconds_to_ticks(firing_seconds);
				unit_force_buttons_for_ticks(actor->unit_index, (short)ticks, k_death_fire_buttons);
				((s_unit_record *)unit)->weapon_drop_ticks = (byte)ticks;
			}
		}
	}
	if (actor->unit_index != NONE)
	{
		s_ai_object *unit = ai_object_get(actor->unit_index);
		s_character_grenade_settings *grenade_options = (s_character_grenade_settings *)character_grenade_settings_get(actor->character_index,
			unit->selected_grenade_type);

		// Save each hand's weapon index, or NONE for an empty hand.
		// The AI view lists the weapons. The unit record supplies the slot for each hand.
		long weapons[k_unit_hand_count];
		for (long hand = 0; hand < k_unit_hand_count; hand++)
		{
			long const *unit_index = &actor->unit_index;
			s_record_pool *objects = g_object_headers;
			short slot = ((s_unit_record *)((s_ai_object_header *)objects->data)[*unit_index & k_object_pool_index_mask].object)->weapon_slots[hand];
			long weapon = NONE;
			if (slot != NONE)
				weapon = ((s_ai_object_header *)objects->data)[*unit_index & k_object_pool_index_mask].object->weapons[slot];
			weapons[hand] = weapon;
		}
		// The campaign modifier can preserve grenades even when the AI has them disabled.
		if (!campaign_modifier_is_active(_campaign_modifier_grenades_without_pause) &&
			(!g_ai_shared_state->grenades_enabled || (grenade_options &&
			grenade_options->discard_chance > random_next_real(&g_random_seeds->deterministic_seed, NULL, 0))))
			((s_unit_record *)unit)->both_grenade_counts = 0;

		// Set the ammunition left in the weapon of each hand. Both hands use the active weapon's settings.
		// There are two adjustments, first by a random fraction and then by a random round count.
		// Either can run alone.
		// The fraction sets battery charge or the first magazine's load, adjusting the reserve
		// to preserve total rounds where possible.
		// The round count applies only to existing magazines. It sets the first magazine's total and
		// empties the second. Loaded rounds stay up to the new total and the rest go into reserve
		// up to capacity.
		if (weapon_options)
		{
			for (long hand = 0; hand < k_unit_hand_count; hand++)
			{
				if (weapons[hand] != NONE)
				{
					if (weapon_options->minimum_ammunition_fraction > 0.0f || weapon_options->maximum_ammunition_fraction > 0.0f)
					{
						real fraction = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
							weapon_options->minimum_ammunition_fraction, weapon_options->maximum_ammunition_fraction);
						if (g_current_game->game_mode == _game_mode_campaign_level && g_campaign_modifiers_active[_campaign_modifier_half_ammunition])
							fraction *= 0.5f;
						weapon_set_ammunition_fraction(weapons[hand], fraction);
					}
					short minimum = weapon_options->minimum_rounds;
					if (minimum > 0 || weapon_options->maximum_rounds > 0)
					{
						short upper = (short)(weapon_options->maximum_rounds + 1);
						short rounds[k_weapon_magazine_slots];
						memset(rounds, 0, sizeof(rounds));
						rounds[_first_magazine] = (short)((((upper - minimum) * random_next(&g_random_seeds->deterministic_seed)) >> (long)k_random_result_shift) + minimum);
						if (g_current_game->game_mode == _game_mode_campaign_level && g_campaign_modifiers_active[_campaign_modifier_half_ammunition])
							rounds[_first_magazine] = (short)(rounds[_first_magazine] * 0.5f);
						weapon_assign_ammunition_per_magazine(weapons[hand], rounds);
					}
				}
			}
		}
	}

	// The clump counts the loss before the actor leaves.
	if (actor->clump_index != NONE)
	{
		s_clump *clump = clump_get_by_index(actor->clump_index);
		clump->casualty_count++;
	}
	actor_release_and_unlink(actor_index, true);
}
