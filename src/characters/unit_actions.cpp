// @flags /O2 /arch:SSE /Gr
/* Carries out what a unit (a biped or a vehicle) is asked to do: reload, fire and change weapons, throw grenades,
   strike, enter and leave vehicle seats, climb, take cover, fly, leap and more.

   To follow one action, start at g_unit_request_definition_table in unit_request_dispatch.cpp. It lists up to four
   handlers for each type of request: start, update, finish and interrupt. All except the empty ejection interruption
   handler are in this file. The start handler
   usually returns whether the unit accepts the request. An immediate grenade throw returns false even on release.
   If the action needs its update handler, or other code must be able to
   tell that it is under way, the start handler sets the action's active bit. Takeoff, landing and jump preparation set
   no bit. The end of their animation finishes them all the same.
   unit_action_advance_active_requests then calls the update handler once a tick. It tests the bits in the order of the
   types as it goes, so one handler can change which later ones run. An update that returns false clears the bit
   without calling the finish handler. unit_action_finish and unit_action_interrupt call the last two.

   Two functions near the top tie actions to animations: unit_action_on_animation_event deals the blows of attack
   animations and unit_action_on_animation_end finishes actions whose animation has ended. The actions follow by
   subject: reloading and firing, grenades, changing and trading weapons, opening and closing, melee, vehicle seats,
   turning a vehicle over, climbing, cover and other poses, obstacles, flight, perching and leaping, revival, squad
   members leaving a vehicle, flinching and deploying a weapon. unit_action_start_positioned_pose, which most poses
   share, stands near the end, before the weapon animations of the first-person view. Helpers for the biped's physics
   mode are beside the climbing and flight actions, and weapon_begin_draw is last.

   An animation has a mode, such as crouched, flying or the label of a seat, and an action, such as idle.
   s_animation_state holds them as current_mode and current_set. The base animation moves the whole
   unit and an overlay plays over it. An event marks a moment in an animation. The primary event is usually the blow or
   the release. A marker is a named point on a model. A tag is a definition stored in the map. The root node positions
   the whole pose. An actor controls a unit for the game's AI. A distributed client is a machine in a network game that
   leaves outcomes such as damage to the host. */

#include "collision_flags.h"
#include "object_kinds.h"
#include "object_region_choices.h"
#include "object_lifecycle.h"
#include "object_script_values.h"
#include "string_handles.h"
#include "object_placement_data.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "weapon_definition.h"
#include "player_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "real_math_types.h"
#include "effects.h"
#include "object_markers.h"
#include "data_array.h"
#include "animation_playback_sampling.h"
#include "animation_state.h"
#include "animation_graph_lookups.h"
#include "unit_requests.h"
#include "layout_checks.h"
#include "unit_request_ticks.h"
#include "projectile_datum.h"
#include "render_model_tag.h"
#include "damage_report.h"
#include "x87_round.h"
#include "units.h"
#include "matrix_transform.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "point2f_normalize.h"
#include "physlib_components.h"
#include "bit_vector.h"
#include "local_players.h"
#include "game_engine_events.h"
#include "impacts.h"
#include "object_tag_definitions.h"
#include "unit_weapon_views.h"
#include <math.h>
#include <string.h>

#include "unit_request_dispatch.h"
#include "unit_action_status.h"
#include "simulation_entity_create.h"
#include "object_attachment.h"
#include "object_memory_and_update.h"
#include "unit_seat_entry_animation.h"
#include "unit_object_type.h"
#include "unit_player_and_surface_entities.h"
#include "unit_animation_access.h"
#include "unit_animation_layers.h"
#include "unit_animation_control.h"
#include "unit_weapon_queries.h"
#include "weapons.h"
#include "unit_weapon_zoom.h"
#include "unit_view_scaling.h"
#include "weapon_magazine_busy.h"
#include "unit_actions.h"
#include "simulation_objects.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "vector_angle_and_perpendicular.h"
#include "vector_magnitudes.h"
#include "unit_eye_position.h"
#include "simulation_event_senders.h"
#include "object_deletion.h"
#include "actor_targeting.h"
#include "actor_shared_records.h"
#include "character_tag_accessors.h"
#include "moving_platform_velocity.h"
#include "projectiles.h"
#include "player_lifecycle.h"
#include "new_hud_warning_pulses.h"
#include "hud_status.h"
#include "game_time_conversion.h"
#include "game_loop.h"
#include "items.h"
#include "unit_dual_wielding.h"
#include "object_queries.h"
#include "hud_prompts_and_item_messages.h"
#include "ai_weapon_trade.h"
#include "biped_airborne.h"
#include "first_person_users.h"
#include "bipeds.h"
#include "biped_physics_reset.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "game_engine_shared_rules.h"
#include "actor_behavior_vehicle_enter.h"
#include "ai_vehicle_events.h"
#include "player_control_view.h"
#include "vehicle_seat_impulse.h"
#include "biped_platform_contact.h"
#include "damage.h"
#include "game_allegiances.h"
#include "vehicle_overturn_test.h"
#include "physlib_component_main_body.h"
#include "physics_model_shapes.h"
#include "material_impact_response.h"
#include "physlib_bsp_surface_shapes.h"
#include "vector_basis_and_quaternion.h"
#include "character_motion_and_contacts.h"
#include "game_physlib_world.h"
#include "squad_management.h"
#include "collision_queries.h"
#include "view_projection_and_weather.h"
#include "object_velocity_change.h"
#include "port_differences.h"

// Which of several melee, perch or revival animations a request asks for.
enum
{
	_unit_variant_0 = 0,
	_unit_variant_1 = 1,
	_unit_variant_2 = 2,
	_unit_variant_3 = 3
};

// Flags for finding an animation. The search for the start of a pose can fall back to idle.
enum
{
	k_animation_lookup_no_flags = 0,
	k_pose_start_lookup_flags = k_animation_set_is_unused_flag | k_animation_set_tries_default_set_flag
};

// The primary event, at which a blow lands, in a mask of animation events.
enum
{
	k_melee_event = 1 << _animation_event_primary
};

// Flags of the weapon definition. is_melee_weapon is bit 24, the lowest bit of the highest byte.
enum
{
	_weapon_blocks_melee_bit = 9,
	k_weapon_flags_high_byte = 3,
	k_melee_weapon_high_byte_mask = 1
};

// A flag of the unit definition. With it, a successful melee request also tries the grounded death animation.
enum
{
	_unit_melee_grounded_death_bit = 8
};

// Damage scale of a melee attack as a byte. It starts at 0. Fast forward movement gives half the scale.
// A biped long enough in the air gets all of it.
enum
{
	k_half_melee_scale = 0x7f,
	k_full_melee_scale = 0xff,
	k_full_melee_airborne_threshold = 0xf // In ticks.
};

// A blow against an obstacle: the event that selects its impact effect and the wait for the blow if no animation can
// play.
enum
{
	_smash_material_effect = _material_effect_impact_size_1,
	k_smash_without_animation_ticks = 2
};

// A seat flag: the damage state of a region of the vehicle's model decides whether the rider is hidden.
// From the given state onward the rider can be seen.
enum
{
	_seat_hide_by_region_bit = 19,
	k_seat_visible_damage_state = 3
};

// s_unit_actions::flags: the rider leaves in a hurry, or the game requests its death when ejection ends.
enum
{
	k_exit_hurried = 1,
	_ejection_request_death_bit = 1,
	k_ejection_request_death = 1 << _ejection_request_death_bit
};

enum
{
	_body_depleted_bit = 2, // Of the vitality flags: the body is marked depleted.
	k_grenade_creation_tick = 2, // The tick of an animated throw on which the unit tries to create the grenade.
	k_squad_spawn_fallback_seconds = 3, // The delay if the animation has no primary event.
	k_revival_duration_shift = 1 // Doubles the tick rate for a two-second hold.
};

// Times and fractions of times, a probe's height, then thresholds and weights for throws, flips, leaps and blows.
#define k_failed_landing_blend_seconds 8.0f
#define k_deployment_probe_height 0.2f
#define k_seat_impulse_seconds 0.2f // How long an entering, boarding or leaving biped pushes down on the vehicle.
#define k_fire_blend_seconds 0.3f
#define k_grenade_blend_seconds 0.1335f
#define k_short_blend_seconds 0.1f
#define k_long_blend_seconds 0.2f
#define k_animation_frame_seconds 0.033333335f
#define k_melee_lunge_timeout_seconds 2.0f
#define k_airborne_strike_lead_seconds 0.22f
#define k_ground_strike_lead_seconds 0.15f
#define k_melee_scale_per_step 0.003921569f // 1 / 255.
#define k_flinch_fallback_fraction 0.33333334f
#define k_flip_side_axis_pitch_threshold 0.70710677f // The sine of 45 degrees.
#define k_interrupted_throw_min_speed 0.6f
#define k_interrupted_throw_max_speed 1.4f
#define k_leap_speed_margin 0.01f
#define k_leap_wake_speed_squared 0.0001f // A faster leap wakes the unit.
#define k_smash_fallback_seconds 0.8f
#define k_smash_horizontal_weight 3.0f
#define k_smash_side_forward_weight 0.3f
#define k_smash_up_weight 1.5f
#define k_melee_forward_speed_fraction 0.9f

// Describes a unit's entry in g_object_headers. The two byte arrays hold the identifier,
// cluster index and allocation size from s_object_header_datum. A reference in
// unit_action_attach_to_seat binds directly to the unit pointer here.
struct s_unit_action_header
{
	byte identifier_bytes[2];
	byte flags;
	byte type;
	byte cluster_and_size_bytes[4];
	union
	{
		s_unit_record *unit;
		s_object_common_datum *object;  // A child can be any kind of object.
	};
};

CHECK_SIZE(s_unit_action_header, sizeof(s_object_header_datum));

/* The entry of a unit, or of a child object of any kind, in g_object_headers. */
#define UNIT_ACTION_HEADER_GET(index) (&((s_unit_action_header *)g_object_headers->data)[(index) & k_object_pool_index_mask])

/* The bit that is set while a request of this type is active. */
#define UNIT_ACTION_ACTIVE(actions, type) \
	(((actions)->active[(type) >> (long)k_unit_request_word_shift] >> ((type) & k_unit_request_bit_mask)) & 1)

void __stdcall unit_action_restore_after_pose(long unit_index, long mode_name, long action_name);

/* Returns the object index of the weapon in the selected hand, or NONE if the hand is empty.
   The hand holds an inventory slot number. The slot holds the object index. */
PRIVATE inline long unit_action_hand_weapon_get(s_unit_record *unit, long hand)
{
	short slot_index = unit->current_slots[hand];
	long weapon_index = NONE;

	if (slot_index != NONE)
		weapon_index = unit->weapon_object_indices[slot_index];
	return weapon_index;
}

// Ends an action: calls its finish handler, if it has one, and clears its active bit. Both happen even if
// the action is not active.
// @retail 0xe6960
void unit_action_finish(long unit_index, long request_type)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));
	s_unit_request_definition *definition = g_unit_request_definition_table[request_type];

	if (definition->finished)
		definition->finished(unit_index, request_type);
	actions->active[request_type >> (long)k_unit_request_word_shift] &= ~(1 << (request_type & k_unit_request_bit_mask));
}

// Breaks an action off: calls its interruption handler, if it has one, and clears its active bit. Both happen
// even if the action is not active.
// @retail 0xe69c0
void unit_action_interrupt(long unit_index, long request_type)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));
	s_unit_request_definition *definition = g_unit_request_definition_table[request_type];

	if (definition->interrupted)
		definition->interrupted(unit_index, request_type);
	actions->active[request_type >> (long)k_unit_request_word_shift] &= ~(1 << (request_type & k_unit_request_bit_mask));
}

// Deals the blow of a landing attack, a flurry or a melee animation once its primary event has passed.
// Both event arguments are masks, so several primary events in one call count as one blow. A melee animation
// needs an active _unit_request_melee, which its last primary event finishes. _unit_request_melee_attack times its
// own blows. Distributed clients leave the damage to the host.
// @retail 0xe6a20
void unit_action_on_animation_event(long unit_index, long animation_name, long passed_events, long remaining_events)
{
	// Taking the address keeps the event mask on the stack in the console build.
	long const *event_mask_reference = &passed_events;
	if (passed_events & k_melee_event)
	{
		switch (animation_name)
		{
		case _animation_landing_attack:
			unit_cause_area_damage(unit_index, _area_damage_landing);
			break;
		case _animation_melee_flurry:
			unit_cause_area_damage(unit_index, _area_damage_flurry);
			break;
		case _animation_melee:
		case _animation_melee_rising:
		case _animation_melee_variant_1:
		case _animation_lunge_strike:
		case _animation_melee_first:
		case _animation_melee_second:
		case _animation_melee_third:
		case _animation_melee_variant_3:
		case _animation_melee_airborne:
		case _animation_melee_variant_2:
		case _animation_melee_after_first:
		case _animation_melee_after_second:
		case _animation_airborne_lunge_strike:
			if (TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index)), _unit_request_melee)))
			{
				unit_cause_area_damage(unit_index, _area_damage_melee);
				if (!(remaining_events & k_melee_event))
					unit_action_finish(unit_index, _unit_request_melee);
			}
			break;
		}
	}
}

// Finishes the action whose animation has ended and can change the mode and action proposed to follow it.
// During seat entry, the base mode selects the request to finish. Otherwise the ending animation's name selects it.
// An overlay passes NULL for both names. A finish handler can still change the base animation.
// The end of a shot from the second barrel can also start the overheated loop.
// @retail 0xe6b00
void unit_action_on_animation_end(long unit_index, long animation_name, long *mode_name, long *action_name)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	long next_mode = _string_id_current;
	long next_action = _string_id_current;

	if (mode_name)
		next_mode = *mode_name;
	if (action_name)
		next_action = *action_name;

	// Cover, climbing and perching share the seat entry path. The mode identifies the request.
	if (unit_animation_is_seat_entry(unit_index))
	{
		long current = UNIT_ANIMATION_STATE(unit)->current_mode;

		if (current == _animation_cover_1 || current == _animation_cover_2 || current == _animation_cover_3)
		{
			unit_action_finish(unit_index, _unit_request_take_cover);
			next_mode = _string_id_current;
			next_action = _animation_idle;
		}
		else if (current == _animation_vault)
		{
			unit_action_finish(unit_index, _unit_request_vault_obstacle);
			next_action = _animation_airborne;
			next_mode = _animation_mode_default;
		}
		else if (current == _animation_climb)
		{
			unit_action_finish(unit_index, _unit_request_climb_obstacle);
			next_action = _animation_idle;
			next_mode = _animation_mode_default;
		}
		else if (current == _animation_perch_0 || current == _animation_perch_1 || current == _animation_perch_2 || current == _animation_perch_3)
		{
			unit_action_finish(unit_index, _unit_request_perch_pose);
			next_mode = _string_id_current;
			next_action = _animation_idle;
		}
		else
		{
			unit_action_finish(unit_index, _unit_request_vehicle_entry);
		}
	}
	else
	{
		// The name of the animation selects what follows. Most names finish a request. Squad spawn only returns to idle
		// and the overheat names ask for the loop.
		switch (animation_name)
		{
		case _animation_land:
			unit_action_finish(unit_index, _unit_request_land);
			next_mode = _animation_mode_default;
			next_action = _animation_idle;
			break;
		case _animation_exit:
		{
			// The same exit clip can lead to flight, a leap, a fall or a dismount.
			if (unit_action_get_pose_mode(unit_index).value != _unit_pose_none)
			{
				if (TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(actions, _unit_request_resume_flight)))
				{
					unit_action_finish(unit_index, _unit_request_resume_flight);
					next_mode = _animation_mode_flying;
					next_action = _animation_idle;
				}
				else if (TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(actions, _unit_request_leap_from_pose)))
				{
					unit_action_finish(unit_index, _unit_request_leap_from_pose);
					next_mode = _animation_mode_default;
					next_action = _animation_idle;
				}
				else
				{
					unit_action_finish(unit_index, _unit_request_exit_pose);
					next_mode = _animation_mode_default;
					next_action = _animation_airborne;
				}
			}
			else
			{
				unit_action_finish(unit_index, _unit_request_vehicle_exit);
				next_mode = _animation_mode_default;
				next_action = _animation_airborne;
			}
			break;
		}
		case _animation_board:
			unit_action_finish(unit_index, _unit_request_vehicle_board);
			break;

		// Finish the transition before selecting the climbing or airborne animation.
		case _animation_enter_vertical:
			unit_action_finish(unit_index, _unit_request_enter_vertical);
			next_mode = _animation_mode_vertical;
			next_action = _animation_idle;
			break;
		case _animation_exit_vertical:
			unit_action_finish(unit_index, _unit_request_exit_vertical);
			next_mode = _animation_mode_default;
			next_action = _animation_airborne;
			break;
		case _animation_plant_weapon:
			unit_action_finish(unit_index, _unit_request_plant_weapon);
			next_mode = _animation_mode_default;
			next_action = _animation_idle;
			break;
		case _animation_takeoff:
			unit_action_finish(unit_index, _unit_request_takeoff);
			next_mode = _animation_mode_flying;
			next_action = _animation_idle;
			break;
		case _animation_put_away:
			unit_action_finish(unit_index, _unit_request_weapon_switch);
			break;
		case _animation_eject:
			unit_action_finish(unit_index, _unit_request_vehicle_ejection);
			break;
		case _animation_squad_spawn:
			next_action = _animation_idle;
			next_mode = _string_id_current;
			break;
		case _animation_prepare_jump:
			unit_action_finish(unit_index, _unit_request_prepare_jump);
			next_action = _animation_rising;
			break;

		// Both the initial overheat and the loop request another cycle.
		case _animation_overheated:
			unit_request_by_type(unit_index, _unit_request_overheated);
			break;
		case _animation_overheat:
			unit_request_by_type(unit_index, _unit_request_overheated);
			break;
		case _animation_offhand_put_away:
			unit_action_finish(unit_index, _unit_request_offhand_weapon_switch);
			break;
		case _animation_revival_end_alternate:
		case _animation_revival_release:
			unit_action_finish(unit_index, _unit_request_revival_hold);
			next_action = _animation_idle;
			next_mode = _animation_mode_default;
			break;
		case _animation_offhand_overheated:
			unit_request_by_type(unit_index, _unit_request_offhand_overheated);
			break;
		case _animation_offhand_overheat:
			unit_request_by_type(unit_index, _unit_request_offhand_overheated);
			break;
		}
	}

	// Some weapons request the overheated loop after a second-barrel shot, even during seat entry.
	if (animation_name == _animation_fire_1)
	{
		s_record_pool *objects = g_object_headers;
		long weapon_index = unit_action_hand_weapon_get(UNIT_RECORD_AT(unit_index), _unit_hand_primary);

		if (weapon_index != NONE &&
			((s_weapon_definition const *)g_tag_instances[((s_object_header_datum *)objects->data)
				[weapon_index & k_object_pool_index_mask].object->definition_index & k_tag_index_mask].bytes)->weapon_behavior_style ==
				_weapon_style_second_barrel_overheat)
		{
			unit_request_by_type(unit_index, _unit_request_overheated);
		}
	}
	else if (animation_name == _animation_offhand_fire_1)
	{
		s_record_pool *objects = g_object_headers;
		long weapon_index = unit_action_hand_weapon_get(UNIT_RECORD_AT(unit_index), _unit_hand_offhand);

		if (weapon_index != NONE &&
			((s_weapon_definition const *)g_tag_instances[((s_object_header_datum *)objects->data)
				[weapon_index & k_object_pool_index_mask].object->definition_index & k_tag_index_mask].bytes)->weapon_behavior_style ==
				_weapon_style_second_barrel_overheat)
		{
			unit_request_by_type(unit_index, _unit_request_offhand_overheated);
		}
	}

	// Overlays do not ask for the next animation names.
	if (mode_name)
		*mode_name = next_mode;
	if (action_name)
		*action_name = next_action;
}

/* Drops everything the unit is doing: requests idle in the default mode, restores its physics and clears the pose and
   all active requests. No finish or interruption handler runs. All of this happens even if idle fails. */
// @retail 0xe6f90
void unit_action_reset(long unit_index)
{
	unit_action_restore_after_pose(unit_index, _animation_mode_default, _animation_idle);

	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));

	memset(actions->active, 0, sizeof(actions->active));
	actions->pose_mode = _unit_pose_none;
}

// Tells whether the unit has an overlay or base animation of that name in its current mode, or in the default mode if
// it has none. _animation_mode_after_script is a mode in which scripts can leave a unit. From that mode, passing
// use_default_mode allows a second search in the default mode. Only success in that search sets the flag to true.
// @retail 0xe7020
bool unit_action_has_animation(long unit_index, bool *use_default_mode, long animation_name)
{
	bool result = false;

	if (use_default_mode)
		*use_default_mode = false;
	if (unit_animation_has_overlay(unit_index, _string_id_current, animation_name))
	{
		result = true;
	}
	else if (unit_animation_has_action(unit_index, _string_id_current, animation_name))
	{
		result = true;
	}
	else if (use_default_mode)
	{
		long mode_name;
		long action_name;

		if (unit_animation_get_current_names(unit_index, &mode_name, &action_name) && mode_name == _animation_mode_after_script &&
			(unit_animation_has_overlay(unit_index, _animation_mode_default, animation_name) || unit_animation_has_action(unit_index, _animation_mode_default, animation_name)))
		{
			result = true;
			*use_default_mode = true;
		}
	}
	return result;
}

// Returns the unit's pose in an s_unit_pose_mode. Its value member holds the e_unit_pose number.
// @retail 0xe70b0
s_unit_pose_mode unit_action_get_pose_mode(long unit_index)
{
	return s_unit_pose_mode(UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index))->pose_mode);
}

// Tries to reload a magazine in either hand and returns true if the reload or its next stage starts.
// The current action, a grenade throw or a rough ride can block it. A ride is rough (_unit_ride_blocks_actions_bit)
// when any scaled local acceleration exceeds the positive action_limit in magnitude. The seat supplies the limit
// for a rider and the unit's own tag supplies it otherwise. Even failure can interrupt melee.
// The first stage of a multistage reload skips the unit's animation but allows the weapon's own animation.
// @retail 0xe7110
bool unit_action_start_magazine_reload(long unit_index, long hand, long magazine_index)
{
	bool result = false;
	long switch_request;
	long channel;
	long animation_name;

	// Hand zero is the primary hand. The plain test stands to match the original's code.
	if (!hand)
	{
		switch_request = _unit_request_weapon_switch;
		channel = _action_channel_default;
		animation_name = magazine_index != _first_magazine ? _animation_reload_1 : _animation_reload_0;
	}
	else
	{
		switch_request = _unit_request_offhand_weapon_switch;
		channel = _action_channel_secondary;
		animation_name = magazine_index != _first_magazine ? _animation_offhand_reload_1 : _animation_offhand_reload_0;
	}

	if (!unit_animation_blocks_new_action(unit_index))
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);

		if (!(TEST_FIELD_BIT((unit->state_flags >> _unit_ride_blocks_actions_bit) & 1) ||
			TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(unit), _unit_request_throw_grenade))))
		{
			// Interrupting the switch tries to draw the desired weapon before reloading.
			if (unit_action_active(unit_index, switch_request) &&
				unit_inventory_weapon_index(unit_index, unit->desired_slots[hand]) != NONE)
			{
				unit_action_interrupt(unit_index, switch_request);
			}
			unit_action_interrupt(unit_index, _unit_request_melee);
			unit_action_interrupt(unit_index, _unit_request_melee_attack);

			long weapon_index = unit_inventory_weapon_index(unit_index, UNIT_RECORD_AT(unit_index)->current_slots[hand]);

			if (weapon_index != NONE && weapon_reload_and_reset_triggers(weapon_index, magazine_index))
			{
				unit_zoom_cancel(unit_index, false);
				if (!weapon_is_starting_staged_reload(weapon_index, (short)magazine_index))
					unit_animation_play_name(unit_index, animation_name, k_action_blend_seconds, NULL, channel);
				result = true;
			}
		}
	}
	return result;
}

// Reloads one of the two magazines of the weapon in either hand. If the reload or its next stage starts, marks the
// request active and returns true.
// @retail 0xe7280
bool __stdcall unit_action_weapon_reload(long unit_index, s_unit_request *request)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));
	bool result = false;
	long hand = request->type > _unit_request_reload_1;
	long magazine_index;

	switch (request->type)
	{
	case _unit_request_reload_0:
	case _unit_request_offhand_reload_0:
		magazine_index = _first_magazine;
		break;
	case _unit_request_reload_1:
	case _unit_request_offhand_reload_1:
		magazine_index = _second_magazine;
		break;
	default:
		__assume(0);
	}
	if (unit_action_start_magazine_reload(unit_index, hand, magazine_index))
	{
		actions->active[request->type >> (long)k_unit_request_word_shift] |= 1 << (request->type & k_unit_request_bit_mask);
		result = true;
	}
	return result;
}

// Returns true while the selected magazine reloads or chambers a round, including pauses between stages and the wait to
// chamber.
// @retail 0xe7320
bool __stdcall unit_action_weapon_reload_update(long unit_index, long request_type)
{
	bool result = false;
	long weapon_index;
	long magazine_index;

	if (request_type > _unit_request_reload_1)
		weapon_index = unit_inventory_weapon_index(unit_index, UNIT_RECORD_AT(unit_index)->secondary_weapon_slot);
	else
		weapon_index = unit_inventory_weapon_index(unit_index, UNIT_RECORD_AT(unit_index)->primary_weapon_slot);

	switch (request_type)
	{
	case _unit_request_reload_0:
	case _unit_request_offhand_reload_0:
		magazine_index = _first_magazine;
		break;
	case _unit_request_reload_1:
	case _unit_request_offhand_reload_1:
		magazine_index = _second_magazine;
		break;
	default:
		__assume(0);
	}
	if (weapon_index != NONE)
		result = weapon_magazine_is_busy(weapon_index, (short)magazine_index);
	return result;
}

// Stops all reloads and resets the triggers in that hand. A single-stage reload still tries to add its rounds
// if it is past halfway to its load event or if both load timers are NONE.
// @retail 0xe73c0
void __stdcall unit_action_weapon_reload_interrupted(long unit_index, long request_type)
{
	long weapon_index;

	if (request_type > _unit_request_reload_1)
		weapon_index = unit_action_hand_weapon_get(UNIT_RECORD_AT(unit_index), _unit_hand_offhand);
	else
		weapon_index = unit_action_hand_weapon_get(UNIT_RECORD_AT(unit_index), _unit_hand_primary);
	if (weapon_index != NONE)
		weapon_finish_late_reloads(weapon_index);
}

// Requests the unit's animation for a weapon that fires, chambers a round, charges, overheats or recovers. Returns true
// if it starts or matches the base request by name, even if the base plays a different clip. A gunner can receive the
// same request as the weapon's holder.
// @retail 0xe7440
bool __stdcall unit_action_play_weapon_animation(long unit_index, s_unit_request *request)
{
	real blend = k_animation_quarter_blend_seconds;
	long channel;
	long animation_name;

	// Both hands fire on the default channel. Zero skips the overlay blend, but the base animation can still blend.
	switch (request->type)
	{
	case _unit_request_fire_0:
	case _unit_request_fire_1:
	case _unit_request_offhand_fire_0:
	case _unit_request_offhand_fire_1:
		blend = 0.0f;
		// Fall through to select the default channel.
	case _unit_request_chamber_0:
	case _unit_request_chamber_1:
	case _unit_request_charge_0:
	case _unit_request_charge_1:
	case _unit_request_overheat:
	case _unit_request_overheated:
	case _unit_request_recover:
		channel = _action_channel_default;
		break;
	case _unit_request_offhand_chamber_0:
	case _unit_request_offhand_chamber_1:
	case _unit_request_offhand_charge_0:
	case _unit_request_offhand_charge_1:
	case _unit_request_offhand_overheat:
	case _unit_request_offhand_overheated:
	case _unit_request_offhand_recover:
		channel = _action_channel_secondary;
		break;
	default:
		__assume(0);
	}

	// Firing, chambering and charging also select a barrel, magazine or trigger.
	switch (request->type)
	{
	case _unit_request_fire_0:
		animation_name = _animation_fire_0;
		break;
	case _unit_request_fire_1:
		animation_name = _animation_fire_1;
		break;
	case _unit_request_chamber_0:
		animation_name = _animation_chamber_0;
		break;
	case _unit_request_chamber_1:
		animation_name = _animation_chamber_1;
		break;
	case _unit_request_charge_0:
		animation_name = _animation_charge_0;
		break;
	case _unit_request_charge_1:
		animation_name = _animation_charge_1;
		break;
	case _unit_request_offhand_fire_0:
		animation_name = _animation_offhand_fire_0;
		break;
	case _unit_request_offhand_fire_1:
		animation_name = _animation_offhand_fire_1;
		break;
	case _unit_request_offhand_chamber_0:
		animation_name = _animation_offhand_chamber_0;
		break;
	case _unit_request_offhand_chamber_1:
		animation_name = _animation_offhand_chamber_1;
		break;
	case _unit_request_offhand_charge_0:
		animation_name = _animation_offhand_charge_0;
		break;
	case _unit_request_offhand_charge_1:
		animation_name = _animation_offhand_charge_1;
		break;
	case _unit_request_overheat:
		animation_name = _animation_overheat;
		break;
	case _unit_request_overheated:
		animation_name = _animation_overheated;
		break;
	case _unit_request_recover:
		animation_name = _animation_recover;
		break;
	case _unit_request_offhand_overheat:
		animation_name = _animation_offhand_overheat;
		break;
	case _unit_request_offhand_overheated:
		animation_name = _animation_offhand_overheated;
		break;
	case _unit_request_offhand_recover:
		animation_name = _animation_offhand_recover;
		break;
	default:
		__assume(0);
	}
	return unit_animation_play_name(unit_index, animation_name, blend, NULL, channel);
}

/* Tries to create a grenade in the unit's hand. A unit without an actor spends one of its grenades unless the throw
   only shows what another machine reported (grenade_is_only_shown). On failure the grenade counts as released, so an
   animated throw lasts until its animation is gone. */
// @retail 0xe7730
void __stdcall unit_action_create_held_grenade(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);

	if (unit->current_grenade_index != NONE)
	{
		s_tag_header_globals *globals = g_globals_tag;
		s_unit_action_grenade *grenade = globals->grenade_type_count ?
			&globals->action_grenades[unit->current_grenade_index] : NULL;
		bool has_grenade = true;

		// A failed placement gives no refund.
		if (unit->actor_index == NONE && !actions->grenade_is_only_shown)
		{
			if (unit->grenade_counts[unit->current_grenade_index] > 0)
			{
				unit->grenade_counts[unit->current_grenade_index]--;
				simulation_object_mark_changed(unit_index, k_unit_update_grenades);
			}
			else
			{
				has_grenade = false;
			}
		}

		// Create and attach the grenade at its marker or, if missing, the unit's first node.
		if (grenade && has_grenade)
		{
			s_object_marker marker;
			s_effect_owner owner;
			s_object_placement_data placement;

			object_find_markers(unit_index, _marker_grenade, &marker, 1, false);
			owner.player_index = unit->controlling_player;
			owner.object_index = unit_index;
			owner.team = unit->team;
			object_placement_set_defaults(&placement, grenade->projectile_tag_index, unit_index, &owner);
			placement.flags |= k_placement_allow_no_cluster_flag;
			placement.forward = UNIT_RECORD_AT(unit_index)->aim_direction;
			vector3f_normalize_get_length(vector3f_get_any_perpendicular(&placement.forward, &placement.up));
			placement.position = marker.matrix.position;

			long projectile_index = object_new_from_placement(&placement);

			if (projectile_index != NONE)
			{
				object_link_to_parent_node(unit_index, projectile_index, (short)(marker.node_index));
				actions->grenade_projectile_index = projectile_index;
				actions->grenade_type = unit->current_grenade_index;
				actions->grenade_state = _grenade_in_hand;
				return;
			}
		}
	}
	actions->grenade_state = _grenade_released;
}

// The definition of a seat by its index in the vehicle's tag. The byte offset stands to match the original's code.
#define VEHICLE_SEAT_AT(tag, index) \
	((s_unit_seat_definition *)(*(byte **)((tag) + offsetof(s_unit_definition, unit.seats.address)) + (index) * sizeof(s_unit_seat_definition)))

/* Returns the seat definition from the parent vehicle's tag.
   The caller must supply a unit with a parent and a seat index. */
PRIVATE __forceinline s_unit_seat_definition *unit_action_seat_get(s_unit_record *unit)
{
	byte *parent_definition = g_tag_instances[UNIT_RECORD_AT(unit->parent_index)->definition_index & k_tag_index_mask].bytes;

	return VEHICLE_SEAT_AT(parent_definition, unit->parent_seat_index);
}

// Releases the held grenade by throwing it, attaching it to a boarding seat's marker or discarding it.
// For a local unit on a distributed client, tries to send the host a release request and discards the local
// copy, even on cancellation. The overrides replace the eyes and aim of a unit without an actor.
// A launch interrupted before a positive release time mixes in a random-speed toss along the aim.
// A player controlling the unit without an actor keeps full speed.
// @retail 0xe7900
void __stdcall unit_action_release_grenade(long unit_index, bool interrupted, point3f const *origin_override,
	vector3f const *direction_override)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	s_unit_definition *unit_tag = (s_unit_definition *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes;
	long projectile_index = actions->grenade_projectile_index;

	if (projectile_index == NONE)
	{
		actions->grenade_state = _grenade_released;
		return;
	}

	short grenade_type = actions->grenade_type;
	s_object_common_datum *projectile = OBJECT_DATUM_AT(projectile_index);
	long marker_name = NONE;
	bool attach_to_seat = false;
	bool delete_on_deactivation;
	vector3f velocity;

	// Detach without letting deactivation delete the projectile.
	actions->grenade_projectile_index = NONE;
	actions->grenade_type = NONE;
	delete_on_deactivation = TEST_FIELD_BIT((projectile->object_flags >> _object_delete_on_deactivation_bit) & 1);
	bit_vector_set(&projectile->object_flags, _object_delete_on_deactivation_bit, false);
	projectile->rigid_body_flags &= ~(long)k_was_carried_by_platform;
	object_detach_from_parent(projectile_index);
	bit_vector_set(&projectile->object_flags, _object_delete_on_deactivation_bit, delete_on_deactivation);

	if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
	{
		s_unit_seat_definition *seat = unit_action_seat_get(unit);

		if (TEST_FIELD_BIT((seat->flag_bits >> _seat_boarding_bit) & 1))
		{
			attach_to_seat = true;
			marker_name = seat->grenade_marker_name;
		}
	}

	// Send the aim to the host or release the projectile here.
	if (simulation_unit_is_local_on_client(unit_index, _control_fallback_gunner))
	{
		point3f origin;
		vector3f forward;

		unit_get_eye_position(unit_index, &origin);
		forward = unit->aim_direction;
		simulation_event_request_grenade_release(unit_index, grenade_type, &origin, &forward);
	}
	else if (!actions->grenade_is_only_shown)
	{
		point3f origin;
		bool wall_check_passed = true;

		// Boarding skips launch and wall checks. A missing marker uses the parent's first node.
		if (!attach_to_seat)
		{
			if (unit->actor_index != NONE)
			{
				point3f projectile_position;

				object_get_world_position(projectile_index, &projectile_position);
				actor_get_grenade_launch_velocity(unit->actor_index, &projectile_position, &velocity);
			}
			else
			{
				vector3f direction;

				if (origin_override && direction_override)
				{
					origin = *origin_override;
					direction = *direction_override;
				}
				else
				{
					unit_get_eye_position(unit_index, &origin);
					direction = unit->aim_direction;
				}

				// Offset the player's release point and keep full speed even on interruption.
				if (unit->controlling_player != NONE)
				{
					s_unit_player_settings *settings = g_globals_tag->player_settings;
					vector3f const *up = g_real_math_up3d;
					vector3f forward = direction;
					vector3f left;
					vector3f throw_up;
					point3f position;

					cross3f(up, &forward, &left);
					if (vector3f_normalize_get_length(&left) == 0.0f)
						left = *up;
					cross3f(&forward, &left, &throw_up);
					vector3f_normalize_get_length(&throw_up);
					// The vector helper treats the three coordinates of each point as components.
					vector3f_add_scaled((vector3f const *)&origin, &forward, settings->grenade_forward_offset, (vector3f *)&position);
					vector3f_add_scaled((vector3f const *)&position, &left, settings->grenade_left_offset, (vector3f *)&position);
					vector3f_add_scaled((vector3f const *)&position, &throw_up, settings->grenade_up_offset, (vector3f *)&position);
					object_set_position_and_axes(projectile_index, &position, NULL, NULL, NULL, false);
					interrupted = false;
				}

				// Keep this component live through the console compiler's vector copy.
				(void)direction.i;
				vector3f_scale(&direction, unit_tag->unit.grenade_velocity, &velocity);
			}

			// Earlier interruptions give more weight to a random-speed toss along the aim.
			if (interrupted && actions->grenade_release_ticks > 0)
			{
				real ratio = (real)actions->grenade_elapsed_ticks / (real)actions->grenade_release_ticks;

				if (1.0f > ratio)
				{
					vector3f aim;
					vector3f scaled_velocity;

					vector3f_scale(&unit->aim_direction, random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__,
						k_interrupted_throw_min_speed, k_interrupted_throw_max_speed), &aim);
					vector3f_scale(&velocity, ratio, &scaled_velocity);
					real aim_weight = 1.0f - ratio;

					velocity.i = aim.i * aim_weight + scaled_velocity.i;
					velocity.j = aim.j * aim_weight + scaled_velocity.j;
					velocity.k = aim.k * aim_weight + scaled_velocity.k;
				}
			}

			// A moving platform that turns its riders passes on its velocity. The impulse is the change in velocity
			// and also gives the grenade a random spin.
			vector3f platform_velocity;

			if (object_get_platform_velocity(unit_index, &platform_velocity, true))
				vector3f_add(&velocity, &platform_velocity, &velocity);
			velocity.i -= projectile->linear_velocity.i;
			velocity.j -= projectile->linear_velocity.j;
			velocity.k -= projectile->linear_velocity.k;
			projectile_apply_impulse(projectile_index, &velocity);
			// Limit the lifetime of this stack slot to the wall check.
			{
				point3f eye_position;

				unit_get_eye_position(unit_index, &eye_position);
				wall_check_passed = object_move_out_of_wall(projectile_index, &eye_position, unit_index);
			}
		}

		// The host tries to replicate before seat attachment, even if deletion is pending.
		if (wall_check_passed)
		{
			simulation_object_create_entities(projectile_index);
			if (attach_to_seat)
			{
				s_object_marker marker;

				object_find_markers(unit->parent_index, marker_name, &marker, 1, false);
				bit_vector_set(&((s_projectile *)OBJECT_DATUM_AT(projectile_index))->projectile.flags, _projectile_seat_grenade_bit, true);
				projectile_attach_at_impact(projectile_index, unit->parent_index, marker.node_index, &marker.matrix.position, NULL);
			}

			// The zero amount takes no strength from ready camouflage, and the zero limit caps its fading at the
			// default rate. In any other state, a player's timed camouflage is asked to switch off.
			unit_camouflage_weaken(unit_index, 0, 0);
			actions->grenade_state = _grenade_released;
			return;
		}
	}

	// A discarded grenade affects camouflage in the same way.
	object_request_deletion(projectile_index);
	unit_camouflage_weaken(unit_index, 0, 0);
	actions->grenade_state = _grenade_released;
}

void unit_action_face_aim(long unit_index);
void unit_set_first_person_state(long unit_index, long state);
long effect_start_at_object_position(long object_index, s_effect_owner const *owner, real scale_a, long tag_index, real scale_b,
	point3f const *tint_color, vector3f const *direction);

/* Returns the selected grenade's definition, or NULL for an empty table.
   Otherwise the caller must supply a valid selection. */
PRIVATE inline s_unit_action_grenade *unit_action_grenade_get(s_unit_record *unit)
{
	s_tag_header_globals *globals = g_globals_tag;

	return globals->grenade_type_count ?
		&globals->action_grenades[unit->current_grenade_index] : NULL;
}

/* Attempts a biped's grenade throw and returns true only if a timed throw starts.
   Weapons can block throws. Boarding seats need a valid grenade marker. The unit requests an offhand drop.
   Immediate throws bypass animation and ride checks, interrupt existing throws and return false. */
// @retail 0xe7fb0
bool __stdcall unit_grenade_begin_throw(long unit_index, s_unit_request *request)
{
	bool result;
	{
		s_record_pool *objects = g_object_headers;
		s_unit_record *unit = ((s_unit_action_header *)objects->data)[unit_index & k_object_pool_index_mask].unit;
		s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
		s_unit_action_grenade *grenade = NULL;
		long weapon_index = unit_action_hand_weapon_get(unit, _unit_hand_primary);
		result = false;

		// Check the weapon, ride and seat before spending a grenade.
		if (unit->current_grenade_index != NONE)
			grenade = unit_action_grenade_get(unit);

		if (unit->object_type != _object_kind_biped || weapon_blocks_grenades(weapon_index))
			goto done;
		if ((unit_animation_blocks_new_action(unit_index) || (TEST_FIELD_BIT((UNIT_RECORD_AT(unit_index)->state_flags >> _unit_ride_blocks_actions_bit) & 1))) &&
			!request->throw_grenade.immediate)
		{
			goto done;
		}

		bool warn_or_throw_alternate = true;

		if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
		{
			s_unit_seat_definition *seat = unit_action_seat_get(unit);
			dword seat_flags = seat->flag_bits;

			if (!(TEST_FIELD_BIT((seat_flags >> _seat_allows_weapons_bit) & 1)))
				warn_or_throw_alternate = false;
			if (TEST_FIELD_BIT((seat_flags >> _seat_boarding_bit) & 1))
			{
				long marker_name = seat->grenade_marker_name;
				s_object_marker marker;

				if (!marker_name || object_find_markers(unit->parent_index, marker_name, &marker, 1, false) != 1)
					goto done;
			}
		}

		if (!grenade || unit_grenades_left_of_type(unit_index, UNIT_RECORD_AT(unit_index)->current_grenade_index) <= 0)
		{
			// The seat can suppress the empty grenade warning.
			if (warn_or_throw_alternate && unit_get_player_index(unit_index) != NONE)
			{
				long user_index = PLAYER_DATUM_AT(unit_get_player_index(unit_index))->user_index;

				if (user_index != NONE)
					new_hud_flash_warning_icon(user_index, _hud_warning_no_grenade, 1, NONE);
			}
		}
		else
		{
			if (!request->throw_grenade.immediate && TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(actions, _unit_request_throw_grenade)))
				goto done;

			c_animation_channel *channel = NULL;

			// An overheated weapon that has not begun to recover selects the alternate throw. The answer is taken before
			// the interruptions and also selects the first-person animation.
			warn_or_throw_alternate = unit_weapon_is_awaiting_recovery(unit_index, _unit_hand_primary);
			unit_action_interrupt(unit_index, _unit_request_throw_grenade);
			unit_action_interrupt(unit_index, _unit_request_weapon_switch);
			unit_action_interrupt(unit_index, _unit_request_offhand_weapon_switch);
			unit_action_interrupt(unit_index, _unit_request_reload_0);
			unit_action_interrupt(unit_index, _unit_request_offhand_reload_0);
			unit_action_interrupt(unit_index, _unit_request_melee_attack);
			unit_request_by_type(unit_index, _unit_request_offhand_drop_weapon);

			// A throw with a supplied origin and direction can finish in this tick.
			if (request->throw_grenade.immediate)
			{
				actions->grenade_state = _grenade_waiting;
				actions->grenade_elapsed_ticks = 0;
				actions->grenade_is_only_shown = false;
				unit_action_create_held_grenade(unit_index);
				unit_action_release_grenade(unit_index, false, &request->throw_grenade.origin, &request->throw_grenade.direction);
				goto done;
			}

			// The first primary event sets the release time, even on a reused base clip.
			if (!(warn_or_throw_alternate && unit_animation_play_name(unit_index, _animation_throw_grenade_alternate,
				k_grenade_blend_seconds, &channel, _action_channel_default)) &&
				!unit_animation_play_name(unit_index, _animation_throw_grenade, k_grenade_blend_seconds, &channel, _action_channel_default))
			{
				goto done;
			}

			actions->grenade_state = _grenade_waiting;
			actions->grenade_elapsed_ticks = 0;
			actions->grenade_release_ticks = 0;
			// A network start event sets is_only_shown to show the grenade in hand. The throw itself comes with the
			// release event.
			actions->grenade_is_only_shown = request->throw_grenade.is_only_shown;

			real event_time = channel->get_event_time();

			if (event_time >= 0.0f)
				actions->grenade_release_ticks = (char)game_time_seconds_to_ticks(event_time);
			if (unit->parent_index == NONE)
			{
				unit_action_face_aim(unit_index);
				unit_set_first_person_state(unit_index, warn_or_throw_alternate ? _first_person_throw_grenade_alternate : _first_person_throw_grenade);
				unit_zoom_cancel(unit_index, false);
			}
			// The throw effect is optional. The event tells the other machines of a network game that the throw has begun.
			if (grenade->throw_effect_index != NONE)
				effect_start_at_object_position(unit_index, NULL, 0.0f, grenade->throw_effect_index, 0.0f, NULL, NULL);
			if (grenade->pickup_tag_index != NONE)
				object_definition_request_without_bitmaps(grenade->pickup_tag_index);
			simulation_event_send_grenade_start(unit_index);
			result = true;
		}
		if (result)
			actions->active[0] |= k_unit_request_throw_grenade_flag;
	}
done:
	return result;
}

/* Advances the throw and returns true while the grenade or its animation needs updates.
   Creates the grenade on tick two and releases it on the first later tick at or past
   the release event, or on tick three without an event. Pausing the clip does not stop the timer.
   After release or failed creation, a later update returns false when both throw names are gone. */
// @retail 0xe8380
bool __stdcall unit_action_throw_grenade_update(long unit_index, long request_type)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));
	bool result = true;
	char count = ++actions->grenade_elapsed_ticks;

	switch ((char)actions->grenade_state)
	{
	case _grenade_waiting:
		if (count >= k_grenade_creation_tick)
			unit_action_create_held_grenade(unit_index);
		break;
	case _grenade_in_hand:
		if (count >= actions->grenade_release_ticks)
			unit_action_release_grenade(unit_index, false, NULL, NULL);
		break;
	case _grenade_released:
		if (!unit_animation_is_playing_name(unit_index, _animation_throw_grenade) && !unit_animation_is_playing_name(unit_index, _animation_throw_grenade_alternate))
		{
			actions->grenade_state = _grenade_idle;
			result = false;
		}
		break;
	}
	return result;
}

/* Releases any grenade in hand and resets the interrupted throw to idle. */
// @retail 0xe8420
void __stdcall unit_action_throw_grenade_interrupted(long unit_index, long request_type)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));

	unit_action_release_grenade(unit_index, true, NULL, NULL);
	actions->grenade_state = _grenade_idle;
}

/* Takes the weapon out of a unit's hand and into its inventory at once. */
// @retail 0xe8460
void unit_action_stow_weapon(long unit_index, bool primary)
{
	s_record_pool *objects = g_object_headers;
	// Negating primary gives the hand index, zero for the primary hand (right) and one for the offhand (left).
	long hand = !primary;
	long weapon_index = unit_action_hand_weapon_get(UNIT_RECORD_AT(unit_index), hand);

	if (weapon_index != NONE)
	{
		s_unit_record *current = ((s_unit_action_header *)objects->data)[unit_index & k_object_pool_index_mask].unit;

		weapon_finish_late_reloads(weapon_index);
		weapon_begin_stow(weapon_index, true);
		((s_weapon_firing_view *)OBJECT_DATUM_AT(weapon_index))->input_commands = 0;
		weapon_clear_triggers_and_magazines(weapon_index);
		item_put_in_inventory(weapon_index);
		current->current_slots[hand] = NONE;
		unit_set_first_person_state(unit_index, primary ? _first_person_remove : _first_person_offhand_remove);
	}
}

/* Puts away the weapon and returns true when the hand is free.
   Only the unit's holster animation can delay stowing. Immediate skips the wait.
   Silent skips the first-person holster request and, with immediate, the unit's animation too.
   Stowing still requests first-person removal. */
// @retail 0xe8510
bool unit_action_holster_weapon(long unit_index, bool immediate, bool silent, bool primary)
{
	long weapon_index = unit_action_hand_weapon_get(UNIT_RECORD_AT(unit_index), !primary);
	bool stowed = true;

	if (weapon_index != NONE)
	{
		long holster_animation = primary ? _animation_put_away : _animation_offhand_put_away;

		if (unit_animation_is_playing_name(unit_index, holster_animation) && !immediate)
		{
			stowed = false;
		}
		else if (silent && immediate)
		{
			stowed = true;
		}
		else if (weapon_begin_stow(weapon_index, immediate))
		{
			unit_zoom_cancel(unit_index, false);
			if (!silent)
				unit_set_first_person_state(unit_index, primary ? _first_person_put_away : _first_person_offhand_put_away);
			stowed = unit_animation_play_name(unit_index, holster_animation, k_action_blend_seconds, NULL,
				primary ? _action_channel_default : _action_channel_secondary) ? immediate : true;
		}
		if (stowed)
			unit_action_stow_weapon(unit_index, primary);
	}
	return stowed;
}

void __stdcall weapon_begin_draw(long weapon_index, bool silent, bool immediate);

// Requests default weapon animations for the hand. A gunner who cannot steer uses
// the parent's drawn primary weapon as the default. Offhand changes affect dual wielding.
// @retail 0xe8620
void __stdcall unit_action_reset_weapon_animations(long unit_index, bool primary)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	long weapon_class = _string_id_default;
	long weapon_type = _string_id_default;

	if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
	{
		s_unit_seat_definition *seat = unit_action_seat_get(unit);
		long weapon_index = unit_action_hand_weapon_get(UNIT_RECORD_AT(unit->parent_index), _unit_hand_primary);

		if (TEST_FIELD_BIT(seat->flags.controls_weapon) && !TEST_FIELD_BIT(seat->flags.can_steer) && weapon_index != NONE)
		{
			s_weapon_definition const *weapon_tag_record = (s_weapon_definition const *)
				g_tag_instances[OBJECT_DATUM_AT(weapon_index)->definition_index & k_tag_index_mask].bytes;

			weapon_class = weapon_tag_record->animation_weapon_class;
			weapon_type = weapon_tag_record->animation_weapon_type;
		}
	}
	unit_animation_set_weapon(unit_index, weapon_type, weapon_class, primary);
}

// Tries to draw the desired weapon. Without a matching idle animation, an unseated
// biped keeps the weapon selected but leaves the hand empty. The draw animation is optional.
// @retail 0xe8720
void __stdcall unit_action_draw_weapon(long unit_index, long animation_mode, bool immediate, bool silent, bool primary)
{
	s_record_pool *objects = g_object_headers;
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	long hand = !primary;

	// The other hand's desired weapon counts for dual wielding even before the draw.
	long other_hand = primary != false;
	short other_slot = ((s_unit_action_header *)objects->data)
		[unit_index & k_object_pool_index_mask].unit->desired_slots[other_hand];
	long other_weapon_index = NONE;
	if (other_slot != NONE)
		other_weapon_index = ((s_unit_action_header *)objects->data)
			[unit_index & k_object_pool_index_mask].unit->weapon_object_indices[other_slot];
	long other_hand_selected;
	bool is_vehicle;

	other_hand_selected = other_weapon_index != NONE;
	is_vehicle = ((dword)(1 << unit->object_type) >> _object_kind_vehicle) & 1;

	long slot = unit->desired_slots[hand];

	if (slot != NONE)
	{
		long i;

		// A slot already in use cannot be drawn a second time.
		for (i = 0; i < (long)NUMBEROF(unit->current_slots); i++)
		{
			if (unit->current_slots[i] == slot)
			{
				unit_action_reset_weapon_animations(unit_index, primary);
				return;
			}
		}
		long weapon_index = unit->weapon_object_indices[slot];

		if (weapon_index != NONE)
		{
			s_weapon_definition const *weapon_tag_record = (s_weapon_definition const *)
				g_tag_instances[OBJECT_DATUM_AT(weapon_index)->definition_index & k_tag_index_mask].bytes;
			long weapon_class = weapon_tag_record->animation_weapon_class;

			// A rider may keep the seat animation when the weapon has no matching set.
			if (other_hand_selected)
				weapon_class = _animation_dual_weapon_class;
			if (unit_animation_supports_weapon(unit_index, animation_mode, weapon_class, weapon_tag_record->animation_weapon_type) || is_vehicle)
			{
				unit_animation_set_weapon(unit_index, weapon_tag_record->animation_weapon_type, weapon_class, primary);
			}
			else if (unit->parent_seat_index == NONE)
			{
				unit_action_reset_weapon_animations(unit_index, primary);
				return;
			}

			// Record the attachment tick before the draw delay.
			unit_attach_weapon_to_hand(weapon_index, unit_index, hand);
			unit->current_slots[hand] = (char)slot;
			unit->last_weapon_ready_time[slot] = g_game_time_globals->game_time;

			// An opposite weapon that awaits recovery from overheating selects the alternate draw.
			// The first-person view requests it for the primary hand, even when the offhand draws.
			bool other_hand_awaits_recovery = unit_weapon_is_awaiting_recovery(unit_index, primary != false);

			weapon_begin_draw(weapon_index, silent, immediate);
			if (!silent)
			{
				long draw_state = _first_person_draw;
				if (primary)
				{
					if (other_hand_awaits_recovery)
						draw_state = _first_person_draw_alternate_0;
				}
				else
				{
					draw_state = _first_person_offhand_draw;
					if (other_hand_awaits_recovery)
						draw_state = _first_person_draw_alternate_0;
				}
				unit_set_first_person_state(unit_index, draw_state);
			}
			unit_zoom_cancel(unit_index, false);

			// An immediate draw or a primary draw with the other hand selected skips the body animation.
			if (immediate || other_hand_selected && primary)
				return;
			if (other_hand_awaits_recovery &&
				unit_animation_play_name(unit_index, primary ? _animation_draw_alternate : _animation_offhand_draw_alternate,
					k_action_blend_seconds, NULL, primary ? _action_channel_default : _action_channel_secondary))
			{
				return;
			}
			unit_animation_play_name(unit_index, primary ? _animation_draw : _animation_offhand_draw,
				k_action_blend_seconds, NULL, primary ? _action_channel_default : _action_channel_secondary);
			return;
		}
	}
	unit_action_reset_weapon_animations(unit_index, primary);
}

// Requests a weapon switch for either hand and returns true if the unit accepts it.
// The switch can stay active while the unit waits for its holster animation or another action blocks the switch.
// An immediate switch skips the holster wait.
// If the unit cannot draw the desired weapon, the hand stays empty.
// @retail 0xe8980
bool __stdcall unit_action_weapon_switch(long unit_index, s_unit_request *request)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));
	bool primary = request->type == _unit_request_weapon_switch;
	long hand = !primary;
	bool result = false;

	if (request->weapon_switch.immediate ||
		unit->desired_slots[hand] != unit->current_slots[hand] && !unit_animation_blocks_new_action(unit_index) &&
		!TEST_FIELD_BIT((UNIT_RECORD_AT(unit_index)->state_flags >> _unit_ride_blocks_actions_bit) & 1) && !unit_action_active(unit_index, _unit_request_throw_grenade))
	{
		long weapon_index = unit_inventory_weapon_index(unit_index, UNIT_RECORD_AT(unit_index)->desired_slots[hand]);

		if (unit->desired_slots[hand] == NONE || weapon_index != NONE && unit_can_ready_weapon(unit_index, NONE, weapon_index))
		{
			unit_action_interrupt(unit_index, _unit_request_reload_0);
			unit_action_interrupt(unit_index, _unit_request_offhand_reload_0);
			unit_action_interrupt(unit_index, _unit_request_melee_attack);
			unit_action_interrupt(unit_index, _unit_request_throw_grenade);
			if (unit_action_holster_weapon(unit_index, request->weapon_switch.immediate, request->weapon_switch.silent, primary))
			{
				// Silent switches also skip the draw delay here. Immediate alone still allows the draw delay.
				unit_action_draw_weapon(unit_index, _string_id_current, request->weapon_switch.silent,
					request->weapon_switch.silent, primary);
			}
			else
			{
				long request_type = primary ? _unit_request_weapon_switch : _unit_request_offhand_weapon_switch;

				actions->active[request_type >> (long)k_unit_request_word_shift] |= 1 << (request_type & k_unit_request_bit_mask);
			}
			result = true;
		}
	}
	return result;
}

/* Advances a weapon switch and returns true while it is pending, including when another action blocks it.
   Returns false after trying to draw the new weapon or cancelling the switch. If the old weapon is wanted
   again, the unit tries to stop putting it away. */
// @retail 0xe8b20
bool __stdcall unit_action_advance_weapon_change(long unit_index, long request_type)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	bool primary = request_type == _unit_request_weapon_switch;
	long hand = !primary;
	bool result = true;

	if (unit->desired_slots[hand] == unit->current_slots[hand])
	{
		if (unit_animation_stop_name(unit_index, primary ? _animation_put_away : _animation_offhand_put_away))
		{
			long weapon_index = unit_action_hand_weapon_get(UNIT_RECORD_AT(unit_index), hand);

			if (weapon_index != NONE)
			{
				weapon_notify_player_view(weapon_index, _first_person_idle);
				weapon_cancel_stowing(weapon_index);
			}
		}
		result = false;
	}
	else if (!unit_animation_blocks_new_action(unit_index) && unit_action_holster_weapon(unit_index, false, false, primary))
	{
		unit_action_draw_weapon(unit_index, _string_id_current, false, false, primary);
		result = false;
	}
	return result;
}

// Completes an interrupted weapon switch if it is still active. Skips the wait for the holster
// animation but still tries to draw the desired weapon.
// @retail 0xe8c10
void __stdcall unit_action_weapon_switch_interrupted(long unit_index, long request_type)
{
	s_record_pool *objects = g_object_headers;
	// The reference keeps the pool lookup in its own stack slot on the console.
	s_record_pool *&pool = objects;
	s_unit_record *unit = ((s_unit_action_header *)pool->data)[unit_index & k_object_pool_index_mask].unit;
	bool primary = request_type == _unit_request_weapon_switch;

	if (bit_vector_test(UNIT_ACTIONS_GET(unit)->active, request_type))
	{
		unit_action_holster_weapon(unit_index, true, false, primary);
		unit_action_draw_weapon(unit_index, _string_id_current, false, false, primary);
	}
}

/* Stows the old weapon when its animation ends and tries to draw the new one.
   A slot already in use by the other hand leaves this hand empty. */
// @retail 0xe8d10
void __stdcall unit_action_weapon_switch_finished(long unit_index, long request_type)
{
	bool primary = request_type == _unit_request_weapon_switch;

	unit_action_holster_weapon(unit_index, true, false, primary);
	unit_action_draw_weapon(unit_index, _string_id_current, false, false, primary);
}

/* Returns the player's local user index, or NONE if the player has no user slot on this machine. */
PRIVATE inline short player_get_user_index(long player_index)
{
	return PLAYER_DATUM_AT(player_index)->user_index;
}

// Drops the selected hand's weapon and returns true if that hand held one.
// First fills the spare ammunition reserve of a matching weapon in the other hand as far as possible.
// Only a primary drop can select a replacement. A drop can delete the weapon.
// @retail 0xe8de0
bool __stdcall unit_action_drop_weapon(long unit_index, s_unit_request *request)
{
	s_record_pool *slot_pool = g_object_headers;
	s_record_pool *dropping_hand_pool = g_object_headers;
	// Separate pool pointers keep the two hand lookups independent in the console build.
	s_record_pool *other_hand_pool = g_object_headers;
	bool primary = request->type == _unit_request_drop_weapon;
	long hand = !primary;
	long slot = ((s_unit_action_header *)slot_pool->data)
		[unit_index & k_object_pool_index_mask].unit->current_slots[hand];
	long weapon_index = unit_action_pool_hand_weapon_get(dropping_hand_pool, unit_index, hand);
	long drop_mode;
	bool select_next;
	bool dropped = false;

	if (weapon_index != NONE)
	{
		// Each hand has its own toss marker when dual wielding.
		if (!primary)
		{
			drop_mode = _drop_offhand;
			select_next = primary;
		}
		else if (unit_is_dual_wielding(unit_index))
		{
			drop_mode = _drop_dual_primary;
			select_next = !request->drop_weapon.leave_hand_empty;
		}
		else
		{
			drop_mode = _drop_default;
			select_next = !request->drop_weapon.leave_hand_empty;
		}

		// The matching weapon in the other hand keeps the better battery.
		long other_weapon_index = unit_action_pool_hand_weapon_get(other_hand_pool, unit_index, primary != false);

		if (other_weapon_index != NONE &&
			OBJECT_DATUM_AT(weapon_index)->definition_index == OBJECT_DATUM_AT(other_weapon_index)->definition_index)
		{
			weapon_merge_ammunition(other_weapon_index, weapon_index);
		}
		// Dropping one weapon can interrupt actions in both hands.
		unit_action_interrupt(unit_index, _unit_request_weapon_switch);
		unit_action_interrupt(unit_index, _unit_request_offhand_weapon_switch);
		unit_action_interrupt(unit_index, _unit_request_reload_0);
		unit_action_interrupt(unit_index, _unit_request_offhand_reload_0);
		unit_action_interrupt(unit_index, _unit_request_melee_attack);
		unit_action_interrupt(unit_index, _unit_request_throw_grenade);
		unit_action_stow_weapon(unit_index, primary);
		unit_remove_weapon_from_slot(unit_index, slot, drop_mode, select_next);
		unit_action_draw_weapon(unit_index, _string_id_current, false, false, primary);

		// The local user's next pickup of this kind of weapon starts a new count in the HUD message.
		if (unit_get_player_index(unit_index) != NONE)
		{
			long user_index = player_get_user_index(unit_get_player_index(unit_index));

			if (user_index != NONE)
				hud_message_expire_item_count(user_index, OBJECT_DATUM_AT(weapon_index)->definition_index);
		}
		dropped = true;
	}
	return dropped;
}

// Tries to pick up an unheld weapon and returns true if it enters the unit's inventory.
// The weapon can stay stowed even on success. A failed pickup can still drop a weapon.
// @retail 0xe9000
bool __stdcall unit_action_pickup_weapon(long unit_index, s_unit_request *request)
{
	s_weapon_firing_view *weapon = (s_weapon_firing_view *)OBJECT_DATUM_AT(request->weapon_pickup.weapon_index);
	bool picked_up = false;
	bool options[k_weapon_pickup_option_count];

	if (weapon->unit_index == NONE && unit_get_weapon_pickup_options(unit_index, request->weapon_pickup.weapon_index, options))
	{
		bool allowed;

		// The best-weapon modes require an empty primary hand here.
		switch (request->weapon_pickup.mode)
		{
		case _give_weapon_best:
		case _give_weapon_best_immediate:
			allowed = options[_pickup_add_primary] &&
				unit_inventory_weapon_index(unit_index, UNIT_RECORD_AT(unit_index)->primary_weapon_slot) == NONE;
			break;
		case _give_weapon_primary:
			allowed = options[_pickup_add_primary];
			break;
		case _give_weapon_replace_primary:
			allowed = options[_pickup_replace_primary];
			break;
		case _give_weapon_offhand:
			allowed = options[_pickup_add_offhand];
			break;
		case _give_weapon_replace_offhand:
			allowed = options[_pickup_replace_offhand];
			break;
		default:
			goto done;
		}
		if (allowed)
		{
			unit_action_interrupt(unit_index, _unit_request_weapon_switch);
			unit_action_interrupt(unit_index, _unit_request_offhand_weapon_switch);
			unit_action_interrupt(unit_index, _unit_request_reload_0);
			unit_action_interrupt(unit_index, _unit_request_offhand_reload_0);
			unit_action_interrupt(unit_index, _unit_request_melee_attack);
			unit_action_interrupt(unit_index, _unit_request_throw_grenade);
			if (unit_give_weapon(unit_index, request->weapon_pickup.weapon_index, request->weapon_pickup.mode))
			{
				hud_message_show_item_pickup(weapon->definition_index,
					unit_get_player_index(unit_index) == NONE ? NONE : player_get_user_index(unit_get_player_index(unit_index)));
				unit_zoom_cancel(unit_index, false);
				picked_up = true;
			}
		}
	}
done:
	return picked_up;
}

// Offers a nonplayer unit's primary weapon to the player and returns true if the player takes it.
// The unit then tries to take the weapon that the player held, if any. If the offer fails, the unit
// tries to take its own weapon back.
// @retail 0xe9190
bool __stdcall unit_action_trade_weapons(long unit_index, s_unit_request *request)
{
	s_record_pool *unit_pool = g_object_headers;
	// Keep each unit's pool lookup separate for the console compiler.
	s_record_pool *player_unit_pool = g_object_headers;
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	long player_index = request->weapon_trade.player_index;
	bool player_took_offer = false;

	if (unit->controlling_player == NONE)
	{
		long player_unit_index = PLAYER_DATUM_AT(player_index)->unit_index;
		long offered_weapon_index = unit_action_pool_hand_weapon_get(unit_pool, unit_index, _unit_hand_primary);
		long player_weapon_index = unit_action_pool_hand_weapon_get(player_unit_pool, player_unit_index, _unit_hand_primary);

		if (offered_weapon_index != NONE)
		{
			s_unit_request drop;

			drop.type = _unit_request_drop_weapon;
			drop.drop_weapon.leave_hand_empty = true;
			unit_action_drop_weapon(unit_index, &drop);
			player_took_offer = unit_give_weapon(player_unit_index, offered_weapon_index, _give_weapon_replace_primary);

			// The offer can succeed even if the unit cannot take the player's weapon.
			if (player_took_offer)
			{
				bool unit_took_exchange = false;

				if (player_weapon_index != NONE)
					unit_took_exchange = unit_give_weapon(unit_index, player_weapon_index, _give_weapon_primary);
				if (unit->actor_index != NONE)
				{
					if (unit_took_exchange)
						ai_on_weapon_trade(unit->actor_index, offered_weapon_index, request->weapon_trade.player_index,
							player_weapon_index);
					else
						ai_on_weapon_trade(unit->actor_index, offered_weapon_index, request->weapon_trade.player_index, NONE);
				}
			}
			else
			{
				unit_give_weapon(unit_index, offered_weapon_index, _give_weapon_primary);
			}
		}
	}
	return player_took_offer;
}

// Requests an animation on the unit and recursively on child units attached by model variants.
// Returns true if any unit starts it or has a matching base request, even for a different clip.
// @retail 0xe92e0
bool __stdcall unit_action_play_animation_tree(long object_index, long animation_name)
{
	s_unit_record *unit = UNIT_RECORD_AT(object_index);
	bool result = unit_animation_play_name(object_index, animation_name, 0.0f, NULL, _action_channel_default);

	for (long child_index = unit->first_child_index; child_index != NONE; )
	{
		s_unit_action_header *header = UNIT_ACTION_HEADER_GET(child_index);
		s_object_common_datum *child = header->object;

		if ((TEST_FIELD_BIT((child->object_flags >> _object_variant_child_bit) & 1)) && ((1 << header->type) & k_object_unit_mask) &&
			unit_action_play_animation_tree(child_index, animation_name))
			result = true;
		child_index = child->next_sibling_index;
	}
	return result;
}

/* Returns a pointer to the animation state that plays the unit's base animation. */
PRIVATE inline s_animation_state *unit_action_animation_state_get(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);

	return UNIT_ANIMATION_STATE(unit);
}

/* Tells whether a channel has an animation. */
PRIVATE inline bool unit_action_channel_valid(c_animation_channel const *channel)
{
	return channel->graph_tag_index != NONE && channel->animation_id.index != NONE;
}

// Requests opening or closing and returns true if the unit or any of its variant children accepts.
// Immediate finishes matching base requests on the unit and its direct children. Hold pauses only the unit.
// Otherwise the unit resumes the transition, or base and slow movement if no transition clip exists.
PRIVATE __forceinline bool unit_action_open_or_close(long unit_index, s_unit_request *request, long animation_name)
{
	bool result = false;

	if (unit_action_play_animation_tree(unit_index, animation_name))
	{
		result = true;

		// Only a byte equal to one counts. Deployment can leave the hold byte unset.
		if (request->playback_options.finish_immediately == 1)
		{
			s_animation_state *state = unit_action_animation_state_get(unit_index);

			if (state->current_set == animation_name)
				state->channels_finish();
			for (long child_index = OBJECT_DATUM_AT(unit_index)->first_child_index; child_index != NONE; )
			{
				s_animation_state *child_state = unit_action_animation_state_get(child_index);

				if (child_state->current_set == animation_name)
					child_state->channels_finish();
				child_index = OBJECT_DATUM_AT(child_index)->next_sibling_index;
			}
		}
		else if (request->playback_options.should_hold_animation == 1)
		{
			s_animation_state *state = unit_action_animation_state_get(unit_index);

			if (unit_action_channel_valid(&state->channels[_animation_channel_transition]) &&
				TEST_FIELD_BIT(state->channels[_animation_channel_transition].is_playing))
				state->channels[_animation_channel_transition].status_flags |= k_channel_is_paused_flag;
			if (unit_action_channel_valid(&state->channels[_animation_channel_base]) &&
				TEST_FIELD_BIT(state->channels[_animation_channel_base].is_playing))
				state->channels[_animation_channel_base].status_flags |= k_channel_is_paused_flag;
			if (unit_action_channel_valid(&state->channels[_animation_channel_slow_movement]) &&
				TEST_FIELD_BIT(state->channels[_animation_channel_slow_movement].is_playing))
				state->channels[_animation_channel_slow_movement].status_flags |= k_channel_is_paused_flag;
		}
		else
		{
			s_animation_state *state = unit_action_animation_state_get(unit_index);

			if (unit_action_channel_valid(&state->channels[_animation_channel_transition]) &&
				TEST_FIELD_BIT(state->channels[_animation_channel_transition].is_playing))
				state->channels[_animation_channel_transition].status_flags &= ~k_channel_is_paused_flag;
			if (!unit_action_channel_valid(&state->channels[_animation_channel_transition]))
			{
				if (unit_action_channel_valid(&state->channels[_animation_channel_base]) &&
					TEST_FIELD_BIT(state->channels[_animation_channel_base].is_playing))
					state->channels[_animation_channel_base].status_flags &= ~k_channel_is_paused_flag;
				if (unit_action_channel_valid(&state->channels[_animation_channel_slow_movement]) &&
					TEST_FIELD_BIT(state->channels[_animation_channel_slow_movement].is_playing))
					state->channels[_animation_channel_slow_movement].status_flags &= ~k_channel_is_paused_flag;
			}
		}
	}
	return result;
}

/* Requests opening and returns true if the unit or any of its variant children accepts.
   The unit can be a vehicle or a newly deployed weapon. */
// @retail 0xe9370
bool __stdcall unit_action_begin_opening(long unit_index, s_unit_request *request)
{
	return unit_action_open_or_close(unit_index, request, _animation_open);
}

// Requests closing and returns true if the unit or any of its variant children accepts.
// The same playback options apply as for opening.
// @retail 0xe9500
bool __stdcall unit_action_begin_closing(long unit_index, s_unit_request *request)
{
	return unit_action_open_or_close(unit_index, request, _animation_close);
}

// Turn an unattached unit to a horizontal heading or cancel the blend from its previous pose.
// The impulse and facing handlers call these helpers out of line to match the original's code.
__declspec(noinline) void unit_action_set_horizontal_facing(long unit_index, point2f const *facing);
__declspec(noinline) void object_cancel_pose_blend(long unit_index);

// Requests a single animation, called an impulse, and returns true if it starts or its name matches the
// current base request. The unit must have the animation in its current mode, or in the default mode if it has none.
// From _animation_mode_after_script it can also search the default mode. A failed switch to the default mode still
// allows the request. An unattached unit can turn to the requested heading.
// @retail 0xe9690
bool __stdcall unit_action_play_impulse(long unit_index, s_unit_request *request)
{
	bool result = false;
	bool use_default_mode = false;

	if (unit_action_has_animation(unit_index, &use_default_mode, request->animation_impulse.animation))
	{
		real blend = 0.0f;

		switch (request->animation_impulse.mode)
		{
		case _impulse_blend_short:
			blend = k_short_blend_seconds;
			break;
		case _impulse_blend_long:
			blend = k_long_blend_seconds;
			break;
		}
		if (use_default_mode)
			unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current,
				_animation_idle, blend, false, k_animation_lookup_no_flags);
		if (unit_animation_play_name(unit_index, request->animation_impulse.animation, blend, NULL, _action_channel_default))
		{
			s_unit_record *unit = UNIT_RECORD_AT(unit_index);
			s_unit_animation_control *control = (s_unit_animation_control *)((byte *)unit + unit->animation_control_offset);

			control->playing_impulse = true;
			// Each long in facing_bits holds the bits of one horizontal component.
			if (request->animation_impulse.has_impulse_facing && unit->parent_index == NONE)
				unit_action_set_horizontal_facing(unit_index, (point2f const *)&request->animation_impulse.facing_bits);
			result = true;
		}
	}
	return result;
}

// The melee fallbacks call this function out of line to match the original's code.
__declspec(noinline) bool unit_action_play_facing_animation(long unit_index, long animation_name, bool keep_blend,
	vector3f const *facing, c_animation_channel **channel_out);

// Requests an animation and can turn the unit. Returns true if the animation starts or matches the base request, even
// for a different clip. Success cancels the pose blend unless keep_blend is set. Only a base clip can turn an
// unattached unit toward facing or its aim. Optional channel_out gets the channel on success and NULL on failure.
// @retail 0xe9780
bool unit_action_play_facing_animation(long unit_index, long animation_name, bool keep_blend,
	vector3f const *facing, c_animation_channel **channel_out)
{
	bool result = false;
	c_animation_channel *channel = NULL;

	if (unit_animation_play_name(unit_index, animation_name, 0.0f, &channel, _action_channel_default))
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);

		if (!keep_blend)
			object_cancel_pose_blend(unit_index);
		s_animation *animation = channel->animation_channel_get_clip();

		if (animation->type == _animation_type_base && unit->parent_index == NONE)
		{
			if (facing)
				unit_action_set_horizontal_facing(unit_index, &facing->xy);
			else
				unit_action_face_aim(unit_index);
		}
		result = true;
	}
	if (channel_out)
		*channel_out = channel;
	return result;
}

// Requests a melee animation for an actor or a script and returns true if the unit accepts it.
// The attack can deal damage at the animation's primary event. A player's attack is unit_action_melee_attack.
// Rising and airborne attacks take precedence over the requested melee variant.
// @retail 0xe9830
bool __stdcall unit_action_melee(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (!unit_animation_blocks_new_action(unit_index))
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);

		if (!TEST_FIELD_BIT((unit->state_flags >> _unit_ride_blocks_actions_bit) & 1))
		{
			s_unit_definition *definition =
				(s_unit_definition *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes;
			s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
			long current_name = unit_animation_get_name(unit_index);
			long animation_name = NONE;
			bool airborne = false;

			// The rising attack takes priority even in midair.
			if (unit->object_type == _object_kind_biped)
				airborne = biped_is_airborne(unit_index);
			if (current_name == _animation_rising)
			{
				animation_name = _animation_melee_rising;
			}
			else if (airborne || current_name == _animation_airborne)
			{
				animation_name = _animation_melee_airborne;
			}
			else
			{
				switch (request->melee_animation.animation_variant)
				{
				case _unit_variant_0:
					animation_name = _animation_melee;
					break;
				case _unit_variant_1:
					animation_name = _animation_melee_variant_1;
					break;
				case _unit_variant_2:
					animation_name = _animation_melee_variant_2;
					break;
				case _unit_variant_3:
					animation_name = _animation_melee_variant_3;
					break;
				}
			}

			// Without a heading, an unattached attacker can turn toward its aim.
			if (unit_action_play_facing_animation(unit_index, animation_name, true, request->melee_animation.has_melee_facing ? &request->melee_animation.facing : NULL, NULL))
			{
				if (TEST_FIELD_BIT((definition->unit.flags >> _unit_melee_grounded_death_bit) & 1))
					unit_animation_base_change(unit_index, _string_id_current, _string_id_current, _string_id_current,
						_animation_death_grounded, 0.0f, false, k_animation_set_tries_default_set_flag);
				actions->active[0] |= k_unit_request_melee_flag;
				result = true;
			}
		}
	}
	return result;
}

/* A random melee strike: the unit's animation, and the state and animation of the first-person weapon. */
struct s_unit_action_melee_animation
{
	long name;
	long first_person_state;
	long first_person_name;
};

s_unit_action_melee_animation const g_unit_action_melee_animation_table[] =
{
	{ _animation_melee_random_0, _first_person_melee_random_0, _animation_melee_random_0 },
	{ _animation_melee_random_1, _first_person_melee_random_1, _animation_melee_random_1 },
	{ _animation_melee_random_2, _first_person_melee_random_2, _animation_melee_random_2 },
	{ _animation_melee_random_3, _first_person_melee_random_3, _animation_melee_random_3 },
};

/* Returns one of the four strikes in the table at random, among those for which the weapon has a first-person
   animation, or NULL if there are none. */
// @retail 0xe99a0
s_unit_action_melee_animation const *__stdcall unit_action_choose_melee_animation(long weapon_index)
{
	long indices[NUMBEROF(g_unit_action_melee_animation_table)];
	long count = 0;
	long i;

	for (i = 0; i < NUMBEROF(g_unit_action_melee_animation_table); i++)
	{
		if (first_person_weapon_animation_get(weapon_index, g_unit_action_melee_animation_table[i].first_person_name, NULL))
			indices[count++] = i;
	}
	if (count > 0)
		return &g_unit_action_melee_animation_table[indices[random_index(&g_random_seeds->deterministic_seed, count)]];
	return NULL;
}

// Rounds a time in ticks to the byte that an action's timer holds.
__forceinline char unit_action_round_ticks(real ticks)
{
	return (char)real_to_long(ticks);
}

// Chooses the next melee action and returns true if a strike, recovery or lunge starts. A combo is up to three strikes.
// A recovery ends it after the first or second strike. A lunge first carries the attacker toward its target.
// It runs its timer even without a target and leaves damage to the next strike.
// mode is _melee_follow_up, _melee_strike or _melee_lunge.
// @retail 0xe9a20
bool __stdcall unit_action_start_melee_strike(long unit_index, long mode, long target_index, byte suppress_hit_damage)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	long weapon_index = unit_action_hand_weapon_get(unit, _unit_hand_primary);
	bool is_biped = (byte)(1 << unit->object_type) & k_object_biped_flag;
	long animation_name = NONE;
	long first_person_state;
	long first_person_name = NONE;
	bool result = false;

	// Continue the active combo or start a fresh attack.
	long current_attack = TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index)),
		_unit_request_melee_attack)) ? actions->melee_name : NONE;

	switch (current_attack)
	{
	case _animation_melee_first:
		// Only an explicit strike continues the combo. Other requests select recovery.
		if (mode == _melee_strike)
		{
			animation_name = _animation_melee_second;
			first_person_state = _first_person_melee_second;
			first_person_name = animation_name;
		}
		else
		{
			animation_name = _animation_melee_after_first;
			first_person_state = _first_person_melee_after_first;
		}
		break;
	case _animation_lunge:
		animation_name = _animation_lunge_strike;
		first_person_state = _first_person_lunge_strike;
		first_person_name = animation_name;
		break;
	case _animation_melee_second:
		if (mode == _melee_strike)
		{
			animation_name = _animation_melee_third;
			first_person_state = _first_person_melee_third;
			first_person_name = animation_name;
		}
		else
		{
			animation_name = _animation_melee_after_second;
			first_person_state = _first_person_melee_after_second;
		}
		break;
	case _animation_airborne_lunge:
		animation_name = _animation_airborne_lunge_strike;
		first_person_state = _first_person_airborne_lunge_strike;
		first_person_name = animation_name;
		break;

	// An opening attack or a new attack after a random strike can start a lunge.
	case NONE:
	case _animation_melee_random_0:
	case _animation_melee_random_1:
	case _animation_melee_random_2:
	case _animation_melee_random_3:
		if (mode == _melee_lunge)
		{
			if (is_biped && biped_is_airborne(unit_index))
			{
				animation_name = _animation_airborne_lunge;
				first_person_state = _first_person_airborne_lunge;
				first_person_name = animation_name;
			}
			else
			{
				animation_name = _animation_lunge;
				first_person_state = _first_person_lunge;
				first_person_name = animation_name;
			}
		}
		else if (mode == _melee_strike)
		{
			// A random weapon strike takes priority over starting a combo.
			if (weapon_index != NONE)
			{
				s_unit_action_melee_animation const *animation = unit_action_choose_melee_animation(weapon_index);

				if (animation)
				{
					animation_name = animation->name;
					first_person_state = animation->first_person_state;
					first_person_name = animation->first_person_name;
				}
				if (animation_name == NONE && first_person_weapon_animation_get(weapon_index, _animation_melee_first, NULL))
				{
					animation_name = _animation_melee_first;
					first_person_state = _first_person_melee_first;
					first_person_name = animation_name;
				}
			}
			if (animation_name == NONE)
			{
				animation_name = _animation_melee;
				first_person_state = _first_person_melee;
				first_person_name = animation_name;
			}
		}
		break;
	}
	if (animation_name != NONE)
	{
		c_animation_channel *channel = NULL;

		// For combos and later random strikes, only the body tries the first random strike, then generic melee.
		if (!unit_action_play_facing_animation(unit_index, animation_name, false, NULL, &channel))
		{
			switch (animation_name)
			{
			case _animation_melee_first:
			case _animation_melee_second:
			case _animation_melee_third:
			case _animation_melee_random_1:
			case _animation_melee_random_2:
			case _animation_melee_random_3:
				if (!unit_action_play_facing_animation(unit_index, _animation_melee_random_0, false, NULL, &channel))
					unit_action_play_facing_animation(unit_index, _animation_melee, false, NULL, &channel);
				break;
			case _animation_melee_random_0:
				unit_action_play_facing_animation(unit_index, _animation_melee, false, NULL, &channel);
				break;
			}
		}

		// Use the first-person strike clip for timing when available. Recovery uses the body animation.
		unit_set_first_person_state(unit_index, first_person_state);
		if (animation_name != _animation_lunge && animation_name != _animation_airborne_lunge)
		{
			s_animation const *animation = NULL;

			if (weapon_index != NONE && first_person_name != NONE)
				animation = first_person_weapon_animation_get(weapon_index, first_person_name, NULL);
			if (!animation && channel)
				animation = channel->animation_channel_get_clip();
			if (animation)
			{
				if (is_biped && target_index != NONE)
					biped_set_melee_target(unit_index, target_index, false);

				// The first primary event times damage. The first secondary sets the earliest tick for a new
				// attack request while this attack is active.
				long damage_frame = animation_primary_event_frame(animation);
				long next_attack_frame = animation_secondary_event_frame(animation);
				long frame_count = animation->frame_count;

				if (damage_frame != NONE)
					actions->melee_damage_ticks = (char)game_time_seconds_to_ticks(damage_frame * k_animation_frame_seconds);
				else
					actions->melee_damage_ticks = NONE;
				if (next_attack_frame != NONE)
					actions->melee_next_attack_ticks = (char)game_time_seconds_to_ticks(next_attack_frame * k_animation_frame_seconds);
				else
					actions->melee_next_attack_ticks = NONE;
				real seconds = frame_count * k_animation_frame_seconds;

				actions->melee_duration_ticks = unit_action_round_ticks(seconds * (real)g_game_time_globals->ticks_per_second);
				result = true;
			}
		}
		else
		{
			// During a lunge a fully acquired unit target takes precedence over the requested target.
			if (is_biped)
			{
				long lunge_target_index = NONE;

				if (unit->aim_target.primary_aim_strength >= 1.0f)
					lunge_target_index = unit->aim_target.target_object_index;
				if (lunge_target_index == NONE || !object_try_get_bounded(lunge_target_index, k_object_unit_mask))
					lunge_target_index = target_index;
				if (lunge_target_index != NONE)
					biped_set_melee_target(unit_index, lunge_target_index, true);
			}
			actions->melee_damage_ticks = NONE;
			actions->melee_next_attack_ticks = NONE;
			actions->melee_duration_ticks = unit_action_round_ticks((real)g_game_time_globals->ticks_per_second * k_melee_lunge_timeout_seconds);
			result = true;
		}

		// A strike or recovery needs a clip for timing. A lunge uses its own timer.
		if (result)
		{
			actions->active[0] |= k_unit_request_melee_attack_flag;
			actions->melee_name = animation_name;
			actions->suppress_melee_hit_damage = suppress_hit_damage;

			// Fast forward movement gives half the scale. Enough time airborne gives a biped full scale at any speed.
			actions->melee_damage_scale = 0;
			actions->melee_elapsed_ticks = 0;

			s_unit_player_settings *settings = g_globals_tag->player_settings;

			if (settings->melee_reference_speed > 0.0f &&
				dot3f(&unit->linear_velocity, &unit->forward) / settings->melee_reference_speed > k_melee_forward_speed_fraction)
			{
				actions->melee_damage_scale = k_half_melee_scale;
			}
			if (unit->object_type == _object_kind_biped && (char)((s_biped_record *)UNIT_RECORD_AT(unit_index))->airborne_ticks > k_full_melee_airborne_threshold)
				actions->melee_damage_scale = (char)k_full_melee_scale;
		}
	}
	return result;
}

// Requests a player melee attack and returns true if a strike, recovery or lunge starts.
// The secondary event allows a follow-up before the clip ends, but only after a random strike or the first or second
// strike of a combo. Weapons, charging or charged triggers, grenade throws and rough rides can block attacks.
// Failure can still cost the offhand weapon.
// @retail 0xe9ed0
bool __stdcall unit_action_melee_attack(long unit_index, s_unit_request *request)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	long weapon_index = unit_action_hand_weapon_get(unit, _unit_hand_primary);
	s_record_pool *objects = g_object_headers;
	bool can_melee = true;
	bool result = false;

	if (weapon_index != NONE)
	{
		s_weapon_firing_view *weapon = (s_weapon_firing_view *)
			((s_object_header_datum *)objects->data)[weapon_index & k_object_pool_index_mask].object;
		s_weapon_definition const *weapon_tag_record =
			(s_weapon_definition const *)g_tag_instances[weapon->definition_index & k_tag_index_mask].bytes;

		if ((TEST_FIELD_BIT((weapon_tag_record->flags >> _weapon_blocks_melee_bit) & 1)) ||
			weapon->primary_trigger_state == _trigger_charging || weapon->primary_trigger_state == _trigger_charged)
			can_melee = false;
	}

	s_unit_record *current = ((s_unit_action_header *)objects->data)[unit_index & k_object_pool_index_mask].unit;

	if ((TEST_FIELD_BIT((current->state_flags >> _unit_ride_blocks_actions_bit) & 1)) || TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(current), _unit_request_throw_grenade)))
		can_melee = false;
	if (!(TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(current), _unit_request_melee_attack)) &&
		(actions->melee_next_attack_ticks == NONE || actions->melee_elapsed_ticks < actions->melee_next_attack_ticks)) && can_melee)
	{
		unit_action_interrupt(unit_index, _unit_request_weapon_switch);
		unit_action_interrupt(unit_index, _unit_request_offhand_weapon_switch);
		unit_action_interrupt(unit_index, _unit_request_reload_0);
		unit_action_interrupt(unit_index, _unit_request_offhand_reload_0);

		s_unit_request drop_offhand;

		memset(&drop_offhand, 0, sizeof(drop_offhand));
		drop_offhand.type = _unit_request_offhand_drop_weapon;
		unit_request_dispatch(unit_index, &drop_offhand);
		unit_zoom_cancel(unit_index, false);
		if (unit_action_start_melee_strike(unit_index, request->melee_attack.mode,
			request->melee_attack.target_index, request->melee_attack.suppress_hit_damage))
		{
			simulation_event_send_melee_start(unit_index, request->melee_attack.target_index, request->melee_attack.mode);
			result = true;
		}
	}
	return result;
}

// Advances a melee attack and returns true while it or a follow-up continues.
// The unit tries to strike on the damage tick and tries a follow-up when the attack ends.
// A lunge can lead into the strike before the motion ends.
// @retail 0xea090
bool __stdcall unit_action_melee_attack_update(long unit_index, long request_type)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));
	bool result = false;

	if (actions->melee_name != NONE)
	{
		bool finished = false;

		if (actions->melee_elapsed_ticks == actions->melee_damage_ticks)
		{
			unit_strike_melee(unit_index, actions->melee_name, actions->suppress_melee_hit_damage,
				(real)(byte)actions->melee_damage_scale * k_melee_scale_per_step);
		}

		// Try the strike as the lunge ends, with a longer lead in the air.
		if (actions->melee_name == _animation_lunge || actions->melee_name == _animation_airborne_lunge)
		{
			real seconds = actions->melee_name == _animation_airborne_lunge ? k_airborne_strike_lead_seconds : k_ground_strike_lead_seconds;
			long ticks = real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
			s_biped_record *unit = (s_biped_record *)UNIT_RECORD_AT(unit_index);

			if (unit->physics_mode != _biped_physics_lunge || unit->lunge_ticks_left < 0 ||
				unit->lunge_ticks_left <= ticks)
			{
				finished = true;
			}
		}
		if (++actions->melee_elapsed_ticks < actions->melee_duration_ticks && !finished)
			return true;
		result = unit_action_start_melee_strike(unit_index, _melee_follow_up, NONE,
			actions->suppress_melee_hit_damage);
	}
	if (!result)
	{
		actions->active[0] &= ~k_unit_request_melee_attack_flag;
		actions->melee_name = NONE;
	}
	return result;
}

// Clears the melee animation name so the next attack starts fresh.
// @retail 0xea1c0
void __stdcall unit_action_melee_attack_interrupted(long unit_index, long request_type)
{
	UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index))->melee_name = NONE;
}

/* Seats an unattached rider at the seat's marker and tells the game. It also tells the AI if the rider has an
   actor or a controlling player. Unless entry is skipped, it chooses an entry animation if available.
   Only a nonvehicle rider tries to play it. Playback can fail.
   Returns true once this is done, without checking that the attachment took. Returns false if the
   rider may not enter or already has a parent. With force set, the rider skips the seat check and requests the ejection
   of another occupant if the search finds that one first. If the occupant refuses, the function also returns false,
   but the rider stays attached.
   finish_seating_now is optional. It receives true if seating reaches the blend step without an entry animation.
   The vehicle entry caller finishes seating at once only if the function also returns true. */
// @retail 0xea1f0
bool unit_action_attach_to_seat(long unit_index, long vehicle_index, short seat_index, bool skips_entry_animation, long request_type,
	bool *finish_seating_now, bool force)
{
	bool finish_now = false;
	bool result = false;

	if (force || vehicle_seat_can_take_unit(unit_index, vehicle_index, seat_index, NULL, NULL))
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		// The pose check uses a reference to the header's unit pointer to match the original's code.
		s_unit_record *const &unit_ref = UNIT_ACTION_HEADER_GET(unit_index)->unit;

		if (unit->parent_index == NONE)
		{
			// Resetting a positioned pose clears all active requests before interruption.
			if (UNIT_ACTIONS_GET(unit_ref)->pose_mode != _unit_pose_none)
				unit_action_reset(unit_index);

			s_unit_action_header *header =
				&((s_unit_action_header *)g_object_headers->data)[unit_index & k_object_pool_index_mask];

			if ((1 << UNIT_ACTION_HEADER_GET(unit_index)->type) & k_object_biped_flag)
			{
				long physics_mode = ((s_biped_record *)header->unit)->physics_mode;

				if (physics_mode == _biped_physics_animation || physics_mode == _biped_physics_vertical_animation)
					biped_restore_default_physics(unit_index);
			}
			unit_action_interrupt(unit_index, _unit_request_vehicle_exit);
			unit_action_interrupt(unit_index, _unit_request_vehicle_entry);
			unit_action_interrupt(unit_index, _unit_request_vehicle_ejection);
			// A boarder who takes over the target seat is still finishing its boarding request.
			if (request_type != _unit_request_vehicle_board)
				unit_action_interrupt(unit_index, _unit_request_vehicle_board);

			// The entry clip is chosen before the parent changes. The two zeros decline the optional
			// world positions of the seat marker and of the animation's start.
			long entry_animation = NONE;

			if (!skips_entry_animation)
				entry_animation = unit_choose_seat_entry_animation(unit_index, seat_index, vehicle_index, 0, 0);

			bool is_vehicle = TEST_FIELD_BIT(((1u << UNIT_ACTION_HEADER_GET(unit_index)->type) >> _object_kind_vehicle) & 1);
			s_unit_record *vehicle = UNIT_RECORD_AT(vehicle_index);
			s_unit_seat_definition *seat =
				VEHICLE_SEAT_AT(g_tag_instances[vehicle->definition_index & k_tag_index_mask].bytes, seat_index);

			if (unit->controlling_player != NONE)
				object_definition_request_with_bitmaps(unit->definition_index);
			unit_free_hands_for_seat(unit_index);

			// Measure the rider's root relative to the seat marker or the vehicle's first node.
			s_unit_record *current = UNIT_RECORD_AT(unit_index);
			transform4x3f const *rider_root =
				(transform4x3f const *)((byte *)current + current->node_matrices_offset);
			s_object_marker marker;
			transform4x3f relative;

			object_find_markers(vehicle_index, seat->marker_name, &marker, 1, false);
			{
				transform4x3f inverse;

				matrix4x3_invert(&marker.matrix, &inverse);
				matrix4x3_concatenate(&inverse, rider_root, &relative);
			}
			object_attach_by_markers(vehicle_index, seat->marker_name, unit_index, _string_id_none);
			unit->parent_seat_index = seat_index;
			current = UNIT_RECORD_AT(unit_index);
			if (current->replication_entity_index != NONE)
				simulation_entity_mark_changed(current->replication_entity_index, k_unit_vehicle_flag);
			vehicle_update_driver_and_gunner(vehicle_index);

			if (!is_vehicle)
			{
				/* Request the offhand drop again and stow an unusable primary weapon.
				   Drop it if it cannot be stowed unless multiplayer rules let the carrier use vehicles. */
				unit_request_by_type(unit_index, _unit_request_offhand_drop_weapon);

				long weapon_index = unit_action_hand_weapon_get(UNIT_RECORD_AT(unit_index), _unit_hand_primary);

				if (weapon_index == NONE)
				{
					unit_action_reset_weapon_animations(unit_index, true);
				}
				else if (!unit_can_ready_weapon(unit_index, NONE, weapon_index))
				{
					if (weapon_cannot_be_put_away(weapon_index) &&
						!(g_current_game->game_mode == _game_mode_multiplayer && game_engine_carrier_can_use_vehicles()))
					{
						s_unit_request drop;

						drop.type = _unit_request_drop_weapon;
						drop.drop_weapon.leave_hand_empty = true;
						unit_action_drop_weapon(unit_index, &drop);
					}
					else
					{
						unit_action_stow_weapon(unit_index, true);
					}
					unit_action_reset_weapon_animations(unit_index, true);
				}
				long seat_name = seat->label;

				unit_animation_base_change(unit_index, seat_name, _string_id_current, _string_id_current,
					entry_animation == NONE ? _animation_idle : entry_animation, 0.0f, false, k_animation_set_tries_default_set_flag);
			}

			// The blend into the seat starts at the original root pose. Without an entry animation there is no blend,
			// and the rider's measured acceleration starts at zero.
			s_animation_node_orientation *root_pose = (s_animation_node_orientation *)((byte *)unit + unit->previous_orientations_offset);
			quaternionf orientation;

			quaternion_from_matrix3x3(&relative.rotation, &orientation);
			root_pose->translation = relative.position;
			root_pose->quaternion = orientation;
			if (entry_animation == NONE)
			{
				object_cancel_pose_blend(unit_index);
				vector3f *smoothed_acceleration = &unit->smoothed_ride_acceleration;
				vector3f *local_acceleration = &unit->local_ride_acceleration;

				smoothed_acceleration->i = 0.0f;
				local_acceleration->i = 0.0f;
				smoothed_acceleration->j = 0.0f;
				local_acceleration->j = 0.0f;
				smoothed_acceleration->k = 0.0f;
				local_acceleration->k = 0.0f;
				finish_now = true;
			}

			// The rider's nodes update before the game and AI receive the seat change.
			object_refresh_nodes_and_bounds(unit_index);
			game_engine_on_vehicle_boarded(unit_index, vehicle_index);
			unit_zoom_cancel(unit_index, false);
			unit_reset_ride_acceleration(unit_index);
			unit->seat_impulse_ticks = 0;
			if (unit->actor_index != NONE)
				ai_actor_vehicle_entered(unit->parent_index, unit->actor_index);
			if (unit->controlling_player != NONE)
				ai_player_vehicle_entered(unit->controlling_player, unit->parent_index);
			if (unit->controlling_player != NONE && (TEST_FIELD_BIT((seat->flag_bits >> _seat_steer_bit) & 1)))
			{
				s_player_datum *player = PLAYER_DATUM_AT(unit->controlling_player);

				if (player->user_index != NONE)
					player_control_point_view(player->user_index, &vehicle->facing_goal);
			}
			result = true;
			if (force)
			{
				// Another occupant is ejected only if the search finds it before the new rider.
				long occupant_index = unit_seat_find_seated_child(vehicle_index, seat_index);

				if (occupant_index != unit_index && occupant_index != NONE)
				{
					s_unit_request exit;

					exit.type = _unit_request_vehicle_ejection;
					exit.vehicle_ejection.request_death = false;
					exit.vehicle_ejection.eject_immediately = true;
					result = unit_request_dispatch(occupant_index, &exit);
				}
			}
		}
	}

	if (finish_seating_now)
		*finish_seating_now = finish_now;
	return result;
}

// Sets the rider's visibility and requests closing if the seat supports it.
// When hiding by region, the region's damage state overrides the seat's hide flag.
// @retail 0xea6b0
void __stdcall unit_action_finalize_seat_occupancy(long unit_index, long request_type)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);

	if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
	{
		s_unit_seat_definition *seat = unit_action_seat_get(unit);

		object_hide_or_show(unit_index, (bool)(seat->flags_low & k_seat_hide_rider));
		if ((TEST_FIELD_BIT((seat->flag_bits >> _seat_hide_by_region_bit) & 1)) && seat->affected_part_index != NONE)
		{
			unsigned char *permutations;
			long region_count;
			long region_choices;
			bool hidden = false;

			object_get_region_arrays(unit->parent_index, &region_count, &permutations, NULL, &region_choices);
			if (seat->affected_part_index < region_count)
				hidden = ((s_damage_region_choice *)region_choices)[seat->affected_part_index].damage_state <
					k_seat_visible_damage_state;
			object_hide_or_show(unit_index, hidden);
		}
		vehicle_seat_request_closing(unit->parent_index, unit->parent_seat_index, false, false);
	}
}

/* Keeps entry active and always returns true. Even an overlay ending can finish entry.
   For the first 0.2 seconds a biped can push down on a vehicle attached to another object. */
// @retail 0xea7c0
bool __stdcall unit_action_vehicle_entry_update(long unit_index, long request_type)
{
	s_unit_action_header *header = UNIT_ACTION_HEADER_GET(unit_index);
	s_unit_record *unit = header->unit;

	if (((1 << header->type) & k_object_biped_flag) &&
		k_seat_impulse_seconds > (real)unit->seat_impulse_ticks * g_game_time_globals->seconds_per_tick)
	{
		biped_apply_vehicle_seat_impulse(unit_index, _seat_impulse_enter);
		unit->seat_impulse_ticks++;
	}
	return true;
}

/* Requests a vehicle seat and returns true if the seat setup succeeds. Ejection can fail after attachment.
   With no entry clip, seating finishes at once. Otherwise the rider asks the vehicle to hold
   its closing animation and keeps entry active even if playback fails. */
// @retail 0xea830
bool __stdcall unit_action_vehicle_entry(long unit_index, s_unit_request *request)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	bool result = false;
	bool finish_now = false;

	if (unit_action_attach_to_seat(unit_index, request->vehicle_entry.object_index, request->vehicle_entry.seat_index,
		request->vehicle_entry.skips_entry_animation, request->type, &finish_now, request->vehicle_entry.forces_seat_entry))
	{
		if (finish_now)
		{
			unit_action_finalize_seat_occupancy(unit_index, request->type);
		}
		else
		{
			actions->active[0] |= k_unit_request_vehicle_entry_flag;
			vehicle_seat_request_closing(unit->parent_index, unit->parent_seat_index, false, true);
		}
		result = true;
	}
	return result;
}

bool __stdcall unit_action_align_to_root(long unit_index, long mode_name, long action_name);

// Takes the rider out of its seat: detaches and shows it, restores its stance and, if its primary hand is empty, tries
// to draw a weapon. A hurried exit requests idle instead of the airborne pose but still marks a biped airborne.
// A vehicle acting as a rider keeps its animation and weapons.
// @retail 0xea8e0
void __stdcall unit_action_leave_vehicle_seat(long unit_index, bool hurried)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	bool is_vehicle = ((1u << unit->object_type) >> _object_kind_vehicle) & 1;
	long vehicle_index = unit->parent_index;

	if (vehicle_index == NONE || unit->parent_seat_index == NONE)
		return;

	long seat_index = unit->parent_seat_index;
	long mode_name = NONE;
	long action_name = NONE;

	if (!is_vehicle)
	{
		mode_name = unit_animation_mode_from_stance(unit_index, false, true);
		action_name = hurried ? _animation_idle : _animation_airborne;
	}

	// Remember the last vehicle before clearing the parent and making the rider visible.
	vehicle_seat_request_opening(vehicle_index, seat_index, false, false);
	unit->last_vehicle_index = vehicle_index;
	unit->last_vehicle_interaction_time = g_game_time_globals->game_time;
	unit->parent_seat_index = NONE;
	object_detach_from_parent(unit_index);
	object_set_physics_at_rest(unit_index, false);

	object_hide_or_show(unit_index, false);
	s_unit_record *current = UNIT_RECORD_AT(unit_index);

	if (current->replication_entity_index != NONE)
		simulation_entity_mark_changed(current->replication_entity_index, k_unit_vehicle_flag);

	// A weapon that cannot be stowed takes priority over the most recently used one.
	if (!is_vehicle)
	{
		if (unit_inventory_weapon_index(unit_index, UNIT_RECORD_AT(unit_index)->primary_weapon_slot) == NONE)
		{
			unit->desired_slots[_unit_hand_primary] =
				(char)unit_find_next_weapon_slot(unit_index, mode_name, NONE, _select_most_recent_weapon);
			unit_action_draw_weapon(unit_index, mode_name, false, false, true);
		}
		unit_action_align_to_root(unit_index, mode_name, action_name);
	}

	// Reassign controls before notifying the AI of the exit.
	vehicle_update_driver_and_gunner(vehicle_index);
	if (!is_vehicle && unit->object_type == _object_kind_biped)
		biped_place_after_vehicle_exit(unit_index, vehicle_index);
	object_refresh_nodes_and_bounds(unit_index);
	if (unit->actor_index != NONE)
		ai_actor_vehicle_exited(unit->actor_index, vehicle_index, seat_index);
	if (unit->controlling_player != NONE)
		ai_player_vehicle_exited(unit->controlling_player, vehicle_index, seat_index);
	damage_on_vehicle_exit(unit_index, vehicle_index);
	unit_reset_ride_acceleration(unit_index);
}

// Starts a dismount and returns true if the rider detaches or starts an exit animation or its idle fallback.
// The rider must be in a seat. A vehicle acting as a rider detaches immediately.
// Success requests opening if the seat supports it.
// @retail 0xeaad0
bool unit_action_start_dismount(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	long vehicle_index = unit->parent_index;
	bool result = false;

	if (vehicle_index != NONE && unit->parent_seat_index != NONE)
	{
		long seat_index = unit->parent_seat_index;

		unit_free_hands_for_seat(unit_index);
		if (unit->object_type == _object_kind_vehicle)
		{
			unit_action_leave_vehicle_seat(unit_index, false);
		}
		else
		{
			if (!unit_animation_base_change(unit_index, _string_id_current, _string_id_current, _string_id_current,
				_animation_exit, 0.0f, false, k_animation_set_tries_default_set_flag))
				goto done;
			object_hide_or_show(unit_index, false);
			simulation_event_send_vehicle_exit(unit_index);
		}
		result = true;
		vehicle_seat_request_opening(vehicle_index, seat_index, false, false);
	}
done:
	return result;
}

// Requests a dismount and returns true if the exit request becomes active.
// A rider already leaving, boarding or being ejected cannot start an exit.
// A vehicle acting as a rider detaches immediately but still gets an active exit request.
// @retail 0xeab80
bool __stdcall unit_action_vehicle_exit(long unit_index, s_unit_request *request)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	bool result = false;

	if (!unit_action_active(unit_index, _unit_request_vehicle_exit) && !unit_action_active(unit_index, _unit_request_vehicle_board) &&
		!unit_action_active(unit_index, _unit_request_vehicle_ejection))
	{
		unit_action_interrupt(unit_index, _unit_request_vehicle_exit);
		unit_action_interrupt(unit_index, _unit_request_vehicle_entry);
		unit_action_interrupt(unit_index, _unit_request_vehicle_board);
		unit_action_interrupt(unit_index, _unit_request_vehicle_ejection);
		unit->seat_impulse_ticks = 0;
		if (unit_action_start_dismount(unit_index))
		{
			actions->active[0] |= k_unit_request_vehicle_exit_flag;
			if (request->dismount.hurried)
				actions->flags |= k_exit_hurried;
			else
				actions->flags &= ~k_exit_hurried;
			if (unit->actor_index != NONE)
				ai_actor_vehicle_exit_started(unit->actor_index);
			result = true;
		}
	}
	return result;
}

/* Unseats the rider and adds the current base animation's world root velocity,
   even if the rider has already left. request_death marks the unit to die and wakes it. */
// @retail 0xeac90
void __stdcall unit_action_exit_with_velocity(long unit_index, bool hurried, bool request_death)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_object_definition *definition = (s_object_definition *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes;
	s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
	s_render_model_tag_view *render_model =
		(s_render_model_tag_view *)g_tag_instances[model->render_model_index & k_tag_index_mask].bytes;
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	vector3f velocity;
	transform4x3f matrix_storage;

	c_animation_in_graph animation_id = state->channels[_animation_channel_base].animation_id;

	state->animation_velocity_get(animation_id, state->channels[_animation_channel_base].frame_position * k_animation_frame_seconds,
		state->channels[_animation_channel_base].rate, (long)render_model, &velocity);

	// Scale and rotate the velocity into world space before detachment.
	transform4x3f *matrix = object_compute_world_transform(unit_index, &matrix_storage);
	vector3f world_velocity;

	real scale = matrix->scale;
	real velocity_x = velocity.i;
	real velocity_y = velocity.j;
	real velocity_z = velocity.k;

	if (scale != 1.0f)
	{
		velocity_x *= scale;
		velocity_y *= scale;
		velocity_z *= scale;
	}
	world_velocity.i = matrix->up.i * velocity_z + matrix->left.i * velocity_y + matrix->forward.i * velocity_x;
	world_velocity.j = matrix->up.j * velocity_z + matrix->left.j * velocity_y + matrix->forward.j * velocity_x;
	world_velocity.k = matrix->up.k * velocity_z + matrix->left.k * velocity_y + matrix->forward.k * velocity_x;

	// Detachment gives the rider the parent's velocity before we add the animation's motion.
	unit_action_leave_vehicle_seat(unit_index, hurried);
	unit->linear_velocity.i += world_velocity.i;
	unit->linear_velocity.j += world_velocity.j;
	unit->linear_velocity.k += world_velocity.k;
	if (request_death && unit_index != NONE)
	{
		word_flags_set(&UNIT_RECORD_AT(unit_index)->vitality_flags_word, _vitality_request_death_bit, true);
		object_wake_with_parents(unit_index);
	}
}

// Finishes a vehicle exit with the stored hurry setting and the motion from the animation.
// @retail 0xeae60
void __stdcall unit_action_complete_dismount(long unit_index, long request_type)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));

	unit_action_exit_with_velocity(unit_index, (bool)(actions->flags & k_exit_hurried), false);
}

// Takes the unit out of its seat without an exit animation and always returns true, even if the unit has already left.
// @retail 0xeaea0
bool __stdcall unit_action_vehicle_exit_immediate(long unit_index, s_unit_request *request)
{
	unit_action_leave_vehicle_seat(unit_index, false);
	return true;
}

/* Keeps the exit active and always returns true. Retries the dismount if the base clip
   loses the exit name or disappears. An idle fallback keeps the name.
   For the first 0.2 seconds a biped can push down on a vehicle attached to another object. */
// @retail 0xeaeb0
bool __stdcall unit_action_vehicle_exit_update(long unit_index, long request_type)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	long action_name;
	long mode_name;

	unit_animation_get_current_names(unit_index, &mode_name, &action_name);
	if (action_name != _animation_exit)
		unit_action_start_dismount(unit_index);
	if (((1 << UNIT_ACTION_HEADER_GET(unit_index)->type) & k_object_biped_flag) &&
		k_seat_impulse_seconds > (real)unit->seat_impulse_ticks * g_game_time_globals->seconds_per_tick)
	{
		biped_apply_vehicle_seat_impulse(unit_index, _seat_impulse_exit);
		unit->seat_impulse_ticks++;
	}
	return true;
}

/* Returns true if the unit may board from one seat to dislodge another seat's occupant.
   Units without actors always may. A nonhostile target occupant blocks an actor, as does
   a player or active boarder in any boarding seat for that target, including the actor's own. */
// @retail 0xeaf50
bool unit_action_can_board_seat(long unit_index, long vehicle_index, short target_seat_index)
{
	bool result = true;

	if (UNIT_RECORD_AT(unit_index)->actor_index != NONE)
	{
		s_unit_record *vehicle = UNIT_RECORD_AT(vehicle_index);
		byte *parent_unit_tag = g_tag_instances[vehicle->definition_index & k_tag_index_mask].bytes;
		s_unit_record *unit_object = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);
		short team = NONE;
		s_unit_child_iterator iterator;
		s_unit_record *occupant;

		if (unit_object)
			team = unit_object->team;
		iterator.object_index = vehicle_index;
		iterator.unit_index = NONE;
		iterator.seat_index = NONE;
		iterator.next_index = vehicle->first_child_index;
		for (occupant = (s_unit_record *)attached_unit_iterator_next(&iterator); occupant;
			occupant = (s_unit_record *)attached_unit_iterator_next(&iterator))
		{
			// The actor can only displace a hostile rider.
			if (iterator.seat_index == target_seat_index)
			{
				s_unit_record *target_rider = (s_unit_record *)object_try_get(iterator.unit_index, k_object_unit_mask);
				short other_team = NONE;

				if (target_rider)
					other_team = target_rider->team;

				if (!game_is_team_hostile(team, other_team))
				{
					result = false;
					break;
				}
			}
			else if (iterator.seat_index != NONE)
			{
				// A player can block boarding even before starting to board.
				s_unit_seat_definition *seat = VEHICLE_SEAT_AT(parent_unit_tag, iterator.seat_index);

				if (TEST_FIELD_BIT((seat->flag_bits >> _seat_boarding_bit) & 1) && seat->boarding_target_seat == target_seat_index &&
					(occupant->controlling_player != NONE || unit_action_active(iterator.unit_index, _unit_request_vehicle_board)))
				{
					result = false;
					break;
				}
			}
		}
	}
	return result;
}

// Starts boarding from one seat and returns true if the boarding request becomes active.
// The rider tries to dislodge the occupant of another seat during the animation.
// Before taking a steering seat, the rider requests opening if supported and turns
// a local player's view toward the vehicle's intended heading.
// @retail 0xeb090
bool __stdcall unit_action_vehicle_board(long unit_index, s_unit_request *request)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	long vehicle_index = unit->parent_index;
	bool result = false;

	if (vehicle_index != NONE)
	{
		s_unit_action_header *vehicle_header = UNIT_ACTION_HEADER_GET(vehicle_index);
		s_unit_record *vehicle = vehicle_header->unit;

		if ((1 << vehicle->object_type) & k_object_unit_mask)
		{
			byte *parent_unit_tag = g_tag_instances[vehicle->definition_index & k_tag_index_mask].bytes;
			s_unit_seat_definition *seat = VEHICLE_SEAT_AT(parent_unit_tag, unit->parent_seat_index);

			if (!TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(actions, _unit_request_vehicle_board)) &&
				TEST_FIELD_BIT((seat->flag_bits >> _seat_boarding_bit) & 1))
			{
				short target_seat_index = seat->boarding_target_seat;

				if (target_seat_index != NONE)
				{
					if (unit_action_can_board_seat(unit_index, vehicle_index, target_seat_index))
					{
						// Boarding interrupts the other seat actions even if the animation fails.
						unit_action_interrupt(unit_index, _unit_request_vehicle_exit);
						unit_action_interrupt(unit_index, _unit_request_vehicle_entry);
						unit_action_interrupt(unit_index, _unit_request_vehicle_board);
						unit_action_interrupt(unit_index, _unit_request_vehicle_ejection);
						if (unit_animation_play_name(unit_index, _animation_board, 0.0f, NULL, _action_channel_default))
						{
							actions->active[0] |= k_unit_request_vehicle_board_flag;
							unit->seat_impulse_ticks = 0;
							simulation_event_send_vehicle_board(unit_index);

							// Prepare the driving view before the transfer finishes.
							if ((TEST_FIELD_BIT((seat->flag_bits >> _seat_take_target_bit) & 1)) &&
								(TEST_FIELD_BIT((VEHICLE_SEAT_AT(parent_unit_tag, seat->boarding_target_seat)->flag_bits >> _seat_steer_bit) & 1)))
							{
								vehicle_seat_request_opening(vehicle_index, seat->boarding_target_seat, false, false);
								if (unit->controlling_player != NONE)
								{
									s_player_datum *player = event_player_get(unit->controlling_player);

									if (player->user_index != NONE)
										player_control_point_view(player->user_index, &vehicle->facing_goal);
								}
							}
							result = true;
							vehicle_update_driver_and_gunner(vehicle_index);
						}
					}
				}
			}
		}
	}
	return result;
}

// Ends boarding by leaving the vehicle or requesting ejection of the target seat's occupant and trying
// to take that seat. A failed transfer leaves the rider outside. Without a target, the rider stays put.
// @retail 0xeb270
void __stdcall unit_action_complete_boarding_transfer(long unit_index, long request_type)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);

	if (unit->parent_index == NONE || unit->parent_seat_index == NONE)
		return;

	long vehicle_index = unit->parent_index;
	s_unit_seat_definition *seat = unit_action_seat_get(unit);

	if (seat->boarding_target_seat == NONE)
		return;
	if (TEST_FIELD_BIT((seat->flag_bits >> _seat_take_target_bit) & 1))
	{
		unit_eject_boarded_occupant(unit_index, false, true);
		unit_action_leave_vehicle_seat(unit_index, true);
		unit_action_attach_to_seat(unit_index, vehicle_index, seat->boarding_target_seat, true, request_type, NULL, false);
		unit_action_finalize_seat_occupancy(unit_index, request_type);
	}
	else
	{
		unit_action_leave_vehicle_seat(unit_index, true);
	}
}

/* Keeps boarding active until the animation ends and always returns true. Each tick from the base
   clip's primary event onward, or immediately without a clip or event, the rider requests ejection
   of the target occupant. For 0.2 seconds a biped can push down on a vehicle attached to another object. */
// @retail 0xeb340
bool __stdcall unit_action_vehicle_board_update(long unit_index, long request_type)
{
	s_unit_action_header *header = UNIT_ACTION_HEADER_GET(unit_index);
	s_unit_record *unit = header->unit;

	if (((1 << header->type) & k_object_biped_flag) &&
		k_seat_impulse_seconds > (real)unit->seat_impulse_ticks * g_game_time_globals->seconds_per_tick)
	{
		biped_apply_vehicle_seat_impulse(unit_index, _seat_impulse_enter);
		unit->seat_impulse_ticks++;
	}
	if (unit_animation_get_event_phase(unit_index, true) != _before_animation_event)
		unit_eject_boarded_occupant(unit_index, false, false);
	return true;
}

// Requests ejection and returns true if the rider leaves at once or the ejection animation
// or its idle fallback starts. Immediate ejection keeps the stored death request.
// Animated ejection records a new one.
// @retail 0xeb3c0
bool __stdcall unit_action_vehicle_ejection(long unit_index, s_unit_request *request)
{
	bool result = false;
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	long vehicle_index = unit->parent_index;
	if (vehicle_index == NONE || unit->parent_seat_index == NONE)
		goto done;
	if (request->vehicle_ejection.eject_immediately)
		unit_action_interrupt(unit_index, _unit_request_vehicle_ejection);
	if (!UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index)), _unit_request_vehicle_ejection))
	{
		unit_action_interrupt(unit_index, _unit_request_vehicle_exit);
		unit_action_interrupt(unit_index, _unit_request_vehicle_entry);
		unit_action_interrupt(unit_index, _unit_request_vehicle_board);
		unit_action_interrupt(unit_index, _unit_request_melee_attack);
		unit_action_interrupt(unit_index, _unit_request_melee);
		unit_action_interrupt(unit_index, _unit_request_throw_grenade);
		if (request->vehicle_ejection.eject_immediately)
		{
			unit_action_finish(unit_index, _unit_request_vehicle_ejection);
			result = true;
		}
		else if (unit_animation_base_change(unit_index, _string_id_current, _string_id_current, _string_id_current,
			_animation_eject, 0.0f, false, k_animation_set_tries_default_set_flag))
		{
			if (request->vehicle_ejection.request_death)
				actions->flags |= k_ejection_request_death;
			else
				actions->flags &= ~k_ejection_request_death;
			bit_vector_set(actions->active, _unit_request_vehicle_ejection, true);
			result = true;
		}
		if (result)
			vehicle_update_driver_and_gunner(vehicle_index);
	}
done:
	return result;
}

// Ejects the rider with the stored death request and marks a biped's next landing as hard.
// The two-second ban on vehicle entry applies to players except on distributed clients.
// @retail 0xeb520
void __stdcall unit_action_finish_forced_dismount(long unit_index, long request_type)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	bool request_death = ((dword)UNIT_ACTIONS_GET(unit)->flags >> _ejection_request_death_bit) & 1;

	if (unit->controlling_player != NONE)
		player_block_vehicle_entry(unit->controlling_player);
	unit_action_exit_with_velocity(unit_index, false, request_death);
	if ((1 << UNIT_ACTION_HEADER_GET(unit_index)->type) & k_object_biped_flag)
	{
		word *flags = &((s_biped_record *)UNIT_RECORD_AT(unit_index))->biped_flags;

		*flags |= (long)k_biped_force_hard_landing;
	}
}

// Returns true while an action overlay or the requested base animation has the ejection name.
// The name still counts if the base animation plays idle instead. Once the name disappears,
// ejects the rider and returns false.
// @retail 0xeb5a0
bool __stdcall unit_action_vehicle_ejection_update(long unit_index, long request_type)
{
	bool result = unit_animation_is_playing_name(unit_index, _animation_eject);

	if (!result)
		unit_action_finish_forced_dismount(unit_index, request_type);
	return result;
}

// Starts to turn a vehicle over and returns true if it was overturned. vehicle_update_flip_recovery turns it on later
// ticks. The pitch selects the axis. At shallow angles the flipper's side, if known, sets the direction.
// The vehicle takes its damage credit from the flipper's damage owner, or from nobody without a flipper.
// @retail 0xeb5d0
bool __stdcall unit_action_vehicle_flip(long unit_index, s_unit_request *request)
{
	bool result = false;
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);

	if (unit->object_type == _object_kind_vehicle)
	{
		if (vehicle_is_overturned(unit_index))
		{
			s_damage_owner owner;
			long flipper_index = request->vehicle_flip.flipper_index;

			if (flipper_index != NONE)
			{
				s_unit_record *flipper = UNIT_RECORD_AT(flipper_index);

				flipper->last_vehicle_index = unit_index;
				flipper->last_vehicle_interaction_time = g_game_time_globals->game_time;
			}
			// A steep pitch selects the side axis. Otherwise use the flipper's side if known.
			if ((real)fabs(unit->forward.k) > k_flip_side_axis_pitch_threshold)
			{
				((s_vehicle_record *)unit)->flip_mode = (byte)((0.0f > unit->forward.k) + (long)_flip_side_negative);
			}
			else if (flipper_index != NONE)
			{
				transform4x3f unit_matrix_storage;
				transform4x3f flipper_matrix_storage;
				vector3f offset;
				vector3f side;

				vector3d_from_points3d(&object_compute_world_transform(flipper_index, &flipper_matrix_storage)->position,
					&object_compute_world_transform(unit_index, &unit_matrix_storage)->position, &offset);
				side.k = g_real_math_up3d->i * offset.j - g_real_math_up3d->j * offset.i;
				side.j = g_real_math_up3d->k * offset.i - g_real_math_up3d->i * offset.k;
				side.i = g_real_math_up3d->j * offset.k - g_real_math_up3d->k * offset.j;
				((s_vehicle_record *)unit)->flip_mode = (byte)((dot3f(&side, &unit->forward) > 0.0f) + (long)_flip_forward_negative);
			}
			else
			{
				((s_vehicle_record *)unit)->flip_mode = _flip_forward_negative;
			}
			word *flags = &((s_vehicle_record *)unit)->driving_flags;
			*flags |= k_vehicle_flipping;
			((s_vehicle_record *)unit)->flip_ticks = 0;

			object_get_damage_owner(request->vehicle_flip.flipper_index, &owner);

			// Copy the damage credit to the vehicle's inherited owner_object_index, credited_player_index
			// and owner_team fields. A byte pointer keeps the three stores separate to match the original's code.
			byte *vehicle = (byte *)UNIT_RECORD_AT(unit_index);

			*(long *)(vehicle + offsetof(s_object_common_datum, owner_object_index)) = owner.object_index;
			*(long *)(vehicle + offsetof(s_object_common_datum, credited_player_index)) = owner.player_index;
			*(short *)(vehicle + offsetof(s_object_common_datum, owner_team)) = owner.team;
			result = true;
		}
	}
	return result;
}

// Returns the biped's current physics mode, an e_biped_physics_mode.
// @retail 0xe5670
long biped_get_physics_mode(long unit_index)
{
	return ((s_biped_record *)UNIT_RECORD_AT(unit_index))->physics_mode;
}

void __stdcall biped_begin_vertical_movement(long unit_index, point3f const *point);
bool __stdcall unit_action_start_positioned_pose(long unit_index, long mode_name, long pose_mode, long action_name, point3f const *point,
	vector3f const *facing);

// A climb request, the member vertical of s_unit_request. This view reads immediate as a bool relative to the
// start of the request to match the original's code. The shared record stores a byte.
// The unused tail starts at byte 0x19, just after immediate.
struct s_unit_request_climb
{
	long type;
	point3f point;
	point2f facing;
	bool immediate;
	byte unused_request_tail[sizeof(s_unit_request) - (offsetof(s_unit_request, vertical.immediate) + sizeof(byte))];
};
CHECK_SIZE(s_unit_request_climb, sizeof(s_unit_request));
CHECK_OFFSET(s_unit_request_climb, point, offsetof(s_unit_request, vertical.point));
CHECK_OFFSET(s_unit_request_climb, facing, offsetof(s_unit_request, vertical.facing));
CHECK_OFFSET(s_unit_request_climb, immediate, offsetof(s_unit_request, vertical.immediate));

/* Requests a climb at the given point for an unattached unit and returns true if climbing
   physics or the entry pose starts. Immediate entry clears actions without interruption handlers.
   Otherwise the entry animation can fall back to idle in climbing mode. */
// @retail 0xeb7e0
bool __stdcall unit_action_enter_vertical_movement(long unit_index, s_unit_request *request)
{
	bool result = false;
	s_unit_request_climb *climb = (s_unit_request_climb *)request;
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);

	if (unit->parent_index == NONE)
	{
		if (climb->immediate)
		{
			vector3f facing;

			vector3f_assign(&facing, climb->facing.x, climb->facing.y, 0.0f);
			object_detach_by_type(unit_index);
			if (vector3f_normalize_get_length(&facing) > 0.0f)
				object_set_position_and_axes(unit_index, NULL, &facing, g_real_math_up3d, NULL, false);
			biped_begin_vertical_movement(unit_index, &climb->point);

			s_unit_actions *current = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));

			memset(current->active, 0, sizeof(current->active));
			current->pose_mode = _unit_pose_none;
			result = true;
		}
		else if (!(bit_vector_test(actions->active, climb->type)))
		{
			vector3f facing;

			vector3f_assign(&facing, climb->facing.x, climb->facing.y, 0.0f);
			if (unit_action_start_positioned_pose(unit_index, _animation_mode_vertical, _unit_pose_climb, _animation_enter_vertical, &climb->point, &facing))
			{
				bit_vector_set(actions->active, climb->type, true);
				result = true;
			}
		}
	}
	return result;
}

/* Ends the entry pose and starts climbing physics if climbing idle is available.
   Aligns its first frame with the last entry pose to keep the body in place. */
// @retail 0xeb960
void __stdcall unit_action_vertical_entry_finished(long unit_index, long request_type)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	transform4x3f previous_root = *(transform4x3f *)((byte *)unit + unit->node_matrices_offset);
	transform4x3f matrix;
	transform4x3f inverse_start;
	transform4x3f climb_start;
	transform4x3f object_matrix;
	transform4x3f object_inverse;
	quaternionf orientation;

	unit_action_restore_after_pose(unit_index, _animation_mode_vertical, _animation_idle);
	if (!unit_animation_get_start_matrix(unit_index, _animation_mode_vertical, _animation_idle, k_pose_start_lookup_flags, &matrix, false))
		return;
	matrix4x3_invert(&matrix, &inverse_start);
	matrix4x3_concatenate(&previous_root, &inverse_start, &climb_start);
	biped_begin_vertical_movement(unit_index, &climb_start.position);

	s_unit_record *current = UNIT_RECORD_AT(unit_index);
	s_animation_node_orientation *root_pose = (s_animation_node_orientation *)((byte *)current + current->previous_orientations_offset);

	object_compute_world_transform(unit_index, &object_matrix);
	matrix4x3_invert(&object_matrix, &object_inverse);
	matrix4x3_concatenate(&object_inverse, &previous_root, &matrix);
	quaternion_from_matrix3x3(&matrix.rotation, &orientation);
	root_pose->translation = matrix.position;
	root_pose->quaternion = orientation;
}

// Requests an exit from a climb and returns true if the exit animation or its idle fallback
// starts and the request becomes active. The pose uses the requested point and facing.
// The end of _animation_exit_vertical finishes the request and selects the airborne animation.
// @retail 0xebaa0
bool __stdcall unit_action_exit_vertical_movement(long unit_index, s_unit_request *request)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));
	bool result = false;

	if (!(actions->active[request->type >> (long)k_unit_request_word_shift] & (1 << (request->type & k_unit_request_bit_mask))) &&
		unit_action_start_positioned_pose(unit_index, _animation_mode_vertical, _unit_pose_climb, _animation_exit_vertical,
			&request->exit_vertical.point, &request->exit_vertical.facing))
	{
		actions->active[request->type >> (long)k_unit_request_word_shift] |= 1 << (request->type & k_unit_request_bit_mask);
		result = true;
	}
	return result;
}

/* Writes the unit's world direction to facing. For an attached unit, the parent node rotates
   the unit's local direction into world coordinates. */
PRIVATE __forceinline void unit_action_world_facing_get(s_unit_record *unit, vector3f *facing)
{
	if (unit->parent_index == NONE)
	{
		*facing = unit->forward;
	}
	else
	{
		s_unit_record *parent = UNIT_RECORD_AT(unit->parent_index);
		transform4x3f const *matrix = (transform4x3f const *)((byte *)parent +
			parent->node_matrices_offset + unit->attached_node_index * sizeof(transform4x3f));

		matrix_transform_vector(matrix, &unit->forward, facing);
	}
}

// This view of s_unit_request covers both taking cover and peeking out. mode is _cover_from_pose or the side of the
// cover. type is a member here to match the order of the original's loads.
struct s_unit_request_cover_pose
{
	long type;
	point3f point;
	vector3f facing;
	short mode;
	byte unused_request_tail[2];
};
CHECK_SIZE(s_unit_request_cover_pose, sizeof(s_unit_request));
CHECK_OFFSET(s_unit_request_cover_pose, point, offsetof(s_unit_request, cover_pose.point));
CHECK_OFFSET(s_unit_request_cover_pose, facing, offsetof(s_unit_request, cover_pose.facing));
CHECK_OFFSET(s_unit_request_cover_pose, mode, offsetof(s_unit_request, cover_pose.cover_mode));

// Requests cover and returns true if the entry animation or idle in the cover mode starts.
// When peeking or using _cover_from_pose, the unit needs a peek animation and tries
// the matching cover idle in place. Otherwise it uses the requested point and facing.
// The test for NONE after the switch is written this way to match the original's code.
// @retail 0xebb40
bool __stdcall unit_action_take_cover(long unit_index, s_unit_request *request)
{
	bool result = false;
	{
		s_unit_request_cover_pose *cover_request = (s_unit_request_cover_pose *)request;
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		short variant = cover_request->mode;
		point3f point;
		vector3f facing;
		long mode_name;
		long entry_animation;

		if (variant != _cover_from_pose && UNIT_ACTIONS_GET(unit)->pose_mode != _unit_pose_peek)
		{
			// A new cover pose uses the requested position and facing.
			point = cover_request->point;
			facing = cover_request->facing;
			entry_animation = _animation_enter;
			switch (variant)
			{
			case _cover_pose_right:
				mode_name = _animation_cover_1;
				break;
			case _cover_pose_left:
				mode_name = _animation_cover_2;
				break;
			case _cover_pose_center:
				mode_name = _animation_cover_3;
				break;
			default:
				goto done;
			}
		}
		else
		{
			// The current peek selects the matching idle cover pose.
			object_get_world_position(unit_index, &point);
			unit_action_world_facing_get(unit, &facing);
			entry_animation = _animation_idle;

			long current_action_name;
			long current_mode;

			if (!unit_animation_get_current_names(unit_index, &current_mode, &current_action_name))
				goto done;
			switch (current_mode)
			{
			case _animation_peek_3:
				mode_name = _animation_cover_3;
				break;
			case _animation_peek_1:
				mode_name = _animation_cover_1;
				break;
			case _animation_peek_2:
				mode_name = _animation_cover_2;
				break;
			default:
				mode_name = NONE;
				break;
			}
			if (mode_name == NONE)
				goto done;
		}
		result = unit_action_start_positioned_pose(unit_index, mode_name, _unit_pose_cover, entry_animation, &point, &facing);
	}
done:
	return result;
}

// Requests a peek from cover and returns true if the entry animation or idle in the peek mode starts.
// In cover or with _cover_from_pose, the unit needs a cover animation and tries
// the matching idle peek in place. Otherwise it uses the requested point and facing.
// The test for NONE after the switch is written this way to match the original's code.
// @retail 0xebd30
bool __stdcall unit_action_peek_from_cover(long unit_index, s_unit_request *request)
{
	bool result = false;
	{
		s_unit_request_cover_pose *cover_request = (s_unit_request_cover_pose *)request;
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		short variant = cover_request->mode;
		point3f point;
		vector3f facing;
		long mode_name;
		long entry_animation;

		if (variant != _cover_from_pose && UNIT_ACTIONS_GET(unit)->pose_mode != _unit_pose_cover)
		{
			// A new peek uses the requested position and facing.
			point = cover_request->point;
			facing = cover_request->facing;
			entry_animation = _animation_enter;
			switch (variant)
			{
			case _cover_pose_right:
				mode_name = _animation_peek_1;
				break;
			case _cover_pose_left:
				mode_name = _animation_peek_2;
				break;
			case _cover_pose_center:
				mode_name = _animation_peek_3;
				break;
			default:
				goto done;
			}
		}
		else
		{
			// The current cover pose selects the matching idle peek.
			object_get_world_position(unit_index, &point);
			unit_action_world_facing_get(unit, &facing);
			entry_animation = _animation_idle;

			long current_action_name;
			long current_mode;

			if (!unit_animation_get_current_names(unit_index, &current_mode, &current_action_name))
				goto done;
			switch (current_mode)
			{
			case _animation_cover_3:
				mode_name = _animation_peek_3;
				break;
			case _animation_cover_1:
				mode_name = _animation_peek_1;
				break;
			case _animation_cover_2:
				mode_name = _animation_peek_2;
				break;
			default:
				mode_name = NONE;
				break;
			}
			if (mode_name == NONE)
				goto done;
		}
		result = unit_action_start_positioned_pose(unit_index, mode_name, _unit_pose_peek, entry_animation, &point, &facing);
	}
done:
	return result;
}

// Requests a named pose at the current position and returns true if the entry animation
// or idle in that mode starts. Success detaches the unit from its parent.
// @retail 0xebf20
bool __stdcall unit_action_play_named_pose(long unit_index, s_unit_request *request)
{
	point3f point;
	vector3f facing;

	object_get_world_position(unit_index, &point);
	unit_action_world_facing_get(UNIT_RECORD_AT(unit_index), &facing);

	long mode_name = request->named_pose.animation_mode_name;
	long pose_mode = request->named_pose.mode;

	return unit_action_start_positioned_pose(unit_index, mode_name, pose_mode, _animation_enter, &point, &facing);
}

/* Leaves a pose and returns true only if the exit animation starts.
   Without that animation, the unit leaves the pose at once and the function returns false.
   A unit already out of its pose also returns false. */
// @retail 0xec050
bool __stdcall unit_action_exit_pose(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index))->pose_mode != _unit_pose_none)
	{
		if (unit_animation_base_change(unit_index, _string_id_current, _string_id_current, _string_id_current,
			_animation_exit, k_short_blend_seconds, false, k_animation_lookup_no_flags))
			result = true;
		else
			unit_action_restore_after_pose(unit_index, _animation_mode_default, _animation_idle);
	}
	return result;
}

/* Ends the pose and restores physics even if playback fails. A biped tries the requested
   mode and action and corrects its root to keep the body in place. Other units align
   to their root and try idle in the default mode. */
// @retail 0xec0d0
void __stdcall unit_action_restore_after_pose(long unit_index, long mode_name, long action_name)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);

	if (unit->object_type == _object_kind_biped)
	{
		s_unit_record *current = UNIT_RECORD_AT(unit_index);
		transform4x3f previous_root = *(transform4x3f *)((byte *)current + current->node_matrices_offset);
		transform4x3f matrix;

		// Removing the new clip's initial rotation gives the heading left by the old pose.
		if (unit_animation_get_start_matrix(unit_index, mode_name, action_name, k_pose_start_lookup_flags, &matrix, false))
		{
			transform4x3f inverse;
			vector3f facing;

			matrix4x3_invert(&matrix, &inverse);
			matrix4x3_concatenate(&previous_root, &inverse, &matrix);
			facing = matrix.forward;
			facing.k = 0.0f;
			if (vector3f_normalize_get_length(&facing) > 0.0f)
				object_set_position_and_axes(unit_index, NULL, &facing, g_real_math_up3d, NULL, false);
		}
		biped_restore_default_physics(unit_index);
		unit_animation_base_change(unit_index, mode_name, _string_id_current, _string_id_current,
			action_name, 0.0f, false, k_animation_set_tries_default_set_flag);

		{
			s_animation_node_orientation *root_pose = (s_animation_node_orientation *)((byte *)unit + unit->previous_orientations_offset);
			transform4x3f object_matrix;
			transform4x3f object_inverse;
			quaternionf orientation;

			object_compute_world_transform(unit_index, &object_matrix);
			matrix4x3_invert(&object_matrix, &object_inverse);

			// The root stays fixed in the world as the object's frame changes.
			matrix4x3_concatenate(&object_inverse, &previous_root, &matrix);
			quaternion_from_matrix3x3(&matrix.rotation, &orientation);
			root_pose->translation = matrix.position;
			root_pose->quaternion = orientation;
			object_refresh_nodes_and_bounds(unit_index);
		}
		actions->pose_mode = _unit_pose_none;
	}
	else
	{
		if (!TEST_FIELD_BIT((unit->rigid_body_flags >> _unit_physics_active_bit) & 1))
			object_physics_add_to_world(unit_index);
		unit_action_align_to_root(unit_index, _animation_mode_default, _animation_idle);
		actions->pose_mode = _unit_pose_none;
	}
}

// Ends the pose and requests idle in the default mode.
// @retail 0xec2b0
void __stdcall unit_action_pose_exit_finished(long unit_index, long request_type)
{
	unit_action_restore_after_pose(unit_index, _animation_mode_default, _animation_idle);
}

// Requests flight after a pose and returns true if the exit animation starts.
// If the unit is still in its pose when that animation ends, the active request selects flight. Without an exit
// animation, the unit leaves the pose at once and flight stays unrequested.
// @retail 0xec2d0
bool __stdcall unit_action_resume_flight(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (unit_action_exit_pose(unit_index, request))
	{
		dword *active = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index))->active;

		active[1] |= k_unit_request_resume_flight_flag;
		result = true;
	}
	return result;
}

// Ends the pose and switches a biped to flight physics even if idle in flying mode fails.
// Other units try idle in the default mode.
// @retail 0xec330
void __stdcall unit_action_resume_flight_finished(long unit_index, long request_type)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);

	unit_action_restore_after_pose(unit_index, _animation_mode_flying, _animation_idle);
	if (unit->object_type == _object_kind_biped)
	{
		// Keep both tests so the console compiler emits the same branch.
		if (unit->object_type == _object_kind_biped)
			biped_set_flying_physics(unit_index);
	}
}

// Schedules a blow against an obstacle and returns true if the direction is ahead, left or right.
// The blow is due at the first primary event or after 0.8 seconds without one.
// If the clip cannot play, the unit tries to face its aim and the blow is due on the second update.
// The update checks whether the request specifies a target.
// @retail 0xec380
bool __stdcall unit_action_smash_obstacle(long unit_index, s_unit_request *request)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));
	long mode = request->smash_obstacle.mode;
	long animation_name = NONE;

	if (mode >= _smash_ahead)
	{
		if (mode > _smash_left)
		{
			if (mode == _smash_right)
				animation_name = _animation_smash_right;
		}
		else
			animation_name = _animation_smash_ahead_or_left;
	}
	if (animation_name == NONE)
		return false;

	c_animation_channel *channel = NULL;

	unit_action_interrupt(unit_index, _unit_request_weapon_switch);
	unit_action_interrupt(unit_index, _unit_request_offhand_weapon_switch);
	unit_action_interrupt(unit_index, _unit_request_reload_0);
	unit_action_interrupt(unit_index, _unit_request_offhand_reload_0);

	// A clip without a primary event still gets a timed strike.
	if (unit_animation_play_name(unit_index, animation_name, k_action_blend_seconds, &channel, _action_channel_default))
	{
		real event_time = channel->get_event_time();

		actions->smash_direction = request->smash_obstacle.mode_byte;
		actions->smash_target_index = request->smash_obstacle.target_index;
		if (event_time >= 0.0f)
			actions->smash_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * event_time);
		else
			actions->smash_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * k_smash_fallback_seconds);
		bit_vector_set(actions->active, _unit_request_smash_obstacle, true);
		return true;
	}
	unit_action_face_aim(unit_index);
	actions->smash_direction = request->smash_obstacle.mode_byte;
	actions->smash_target_index = request->smash_obstacle.target_index;
	actions->smash_ticks = k_smash_without_animation_ticks;
	bit_vector_set(actions->active, _unit_request_smash_obstacle, true);
	return true;
}

// This view of s_damage_event in damage_event.h has a plain material index to match the original's code.
// The #define gives it the name s_damage_event, under which damage.h declares the functions that take it.
#define s_smash_damage_event_view s_damage_event
struct s_smash_damage_event_view
{
	long definition_index;
	dword flags;
	s_damage_owner owner;
	long owner_object_index;
	long ignored_object_index;
	s_location location;
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real scale;
	real feedback_scale;
	real damage_multiplier;
	real distance;
	real distance_scale;
	bool in_shield_bypass_radius;
	byte unused_after_shield_bypass[3];
	vector3f cone_direction;
	real remaining_vitality;
	short material_index;
	short shot_identifier;
	void const *material_response;
	byte damage_kind;
	byte unused_after_damage_kind[3];
};
#undef s_smash_damage_event_view
CHECK_SIZE(s_damage_event, 0x88);
CHECK_OFFSET(s_damage_event, location, 0x1c);
CHECK_OFFSET(s_damage_event, damage_kind, 0x84);

// Counts down to the blow and returns true while a target is specified and the blow is pending.
// On the strike tick, tries to damage the obstacle if it is still ahead, then ends the action even on a miss.
// A biped can play an impact effect even without a damage tag. Its surface normal opposes the blow.
// Its impact direction points straight down.
// @retail 0xec4f0
bool __stdcall unit_action_smash_obstacle_update(long unit_index, long request_type)
{
	bool result = true;
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_definition *unit_tag = (s_unit_definition *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes;
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	long target_index = actions->smash_target_index;

	// Wait for the blow and check that the target still exists.
	actions->smash_ticks--;
	if (target_index == NONE)
	{
		result = false;
	}
	else if (actions->smash_ticks <= 0)
	{
		s_object_common_datum *target = (s_object_common_datum *)object_try_get(target_index, NONE);

		if (target)
		{
			s_object_definition *target_definition =
				(s_object_definition *)g_tag_instances[target->definition_index & k_tag_index_mask].bytes;
			s_object_common_datum *target_root = OBJECT_DATUM_AT(object_get_root(target_index));
			vector3f direction = unit->forward;
			point3f target_position;
			point3f unit_position;

			// Strike only with a usable horizontal heading and a target strictly ahead.
			direction.k = 0.0f;
			if (vector3f_normalize_get_length(&direction) != 0.0f)
			{
				vector3f perpendicular;

				perpendicular.i = 0.0f - direction.j;
				perpendicular.j = direction.i;
				perpendicular.k = 0.0f;

				object_get_world_position(target_index, &target_position);
				object_get_world_position(unit_index, &unit_position);
				if ((target_position.x - unit_position.x) * direction.i + ((target_position.z - unit_position.z) * direction.k +
					(target_position.y - unit_position.y) * direction.j) > 0.0f)
				{
					// The blow points mostly ahead or to one side before the upward part is added.
					switch (actions->smash_direction)
					{
					case _smash_ahead:
						vector3f_scale(&direction, k_smash_horizontal_weight, &direction);
						break;
					case _smash_left:
					{
						vector3f ahead;

						vector3f_scale(&perpendicular, k_smash_horizontal_weight, &perpendicular);
						vector3f_scale(&direction, k_smash_side_forward_weight, &ahead);
						vector3f_add(&ahead, &perpendicular, &direction);
						break;
					}
					case _smash_right:
					{
						vector3f ahead;

						vector3f_scale(&perpendicular, -k_smash_horizontal_weight, &perpendicular);
						vector3f_scale(&direction, k_smash_side_forward_weight, &ahead);
						vector3f_add(&ahead, &perpendicular, &direction);
						break;
					}
					}
					direction.k = k_smash_up_weight;

					vector3f blow_direction = direction;

					if (vector3f_normalize_get_length(&blow_direction) != 0.0f)
					{
						// Apply the configured damage along the blow.
						if (unit_tag->unit.boarding_melee.obstacle_smash_damage.tag_index != NONE)
						{
							s_damage_event damage;

							damage.material_index = NONE;
							// Clears the event and sets defaults. The unit's index only fills the place of the damage
							// definition, which is set below.
							damage_event_initialize(&damage, unit_index);
							damage.damage_kind = _damage_melee_ordinary;
							damage.scale = 1.0f;
							object_get_damage_owner(unit_index, &damage.owner);
							damage.definition_index = unit_tag->unit.boarding_melee.obstacle_smash_damage.tag_index;
							damage.owner_object_index = unit_index;
							damage.position = unit_position;
							damage.origin = unit_position;
							damage.direction = direction;
							vector3f_normalize_get_length(&damage.direction);
							damage.node_direction = damage.direction;
							damage_apply_to_object(&damage, actions->smash_target_index, NONE, NONE, NONE, NULL);
						}

						// The impact effect depends on a material. The target root's main body supplies the body index
						// for it, but the striking biped supplies the physics model.
						if (((1 << unit_tag->object.object_type_low) & k_object_biped_flag) && target_root->physlib_component_index != NONE)
						{
							// The impact uses a fresh tag lookup after the possible call to damage_apply_to_object.
							s_object_definition *biped_definition =
								&((s_unit_definition *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes)->object;
							s_model_tag_view *biped_model =
								(s_model_tag_view *)g_tag_instances[biped_definition->model_tag_index & k_tag_index_mask].bytes;

							if (biped_model->physics_model_index != NONE)
							{
								s_physlib_component *component = physlib_component_get(target_root->physlib_component_index);
								c_surface_material_index material_index(g_physlib_default_material_index);
								long rigid_body_index = physlib_component_main_body_index(component);

								if (rigid_body_index != NONE)
								{
									if (component->rigid_bodies[rigid_body_index].model_body_count > 0)
									{
										long model_body_index = component->rigid_bodies[rigid_body_index].model_body_indices[0];

										if (model_body_index != NONE)
										{
											// The surface normal opposes the blow. The impact itself points straight down. The smaller
											// impact_sound_size picks the material's extra sound and effect.
											vector3f surface_normal;
											byte material_variant;

											vector3f_scale(&blow_direction, -1.0f, &surface_normal);
											physics_model_get_body_material(biped_model->physics_model_index, model_body_index, &material_index.m_index);
											material_variant = target_definition->impact_sound_size;
											if (material_variant > biped_definition->impact_sound_size)
												material_variant = biped_definition->impact_sound_size;
											material_effects_play(biped_definition->footstep_effects.tag_index, unit_index, _smash_material_effect, material_variant, material_index,
												&unit_position, &surface_normal, (long)g_real_math_down3d, &unit->location, 1.0f);
										}
									}
								}
							}
						}
					}
				}
			}
		}
		result = false;
	}
	return result;
}

// Requests a vault at the given point and facing and returns true if the entry animation
// or idle in vault mode starts.
// Vault, climb and land take point and facing from request->positioned_pose.
// They keep byte arithmetic so the compiler computes the facing address first.
// @retail 0xec940
bool __stdcall unit_action_vault_obstacle(long unit_index, s_unit_request *request)
{
	return unit_action_start_positioned_pose(unit_index, _animation_vault, _unit_pose_vault, _animation_enter,
		(point3f const *)((byte *)request + offsetof(s_unit_request, positioned_pose.point)),
		(vector3f const *)((byte *)request + offsetof(s_unit_request, positioned_pose.facing)));
}

// Requests a climb onto an obstacle at the given point and facing and returns true if the
// entry animation or idle in climb mode starts.
// @retail 0xec970
bool __stdcall unit_action_climb_onto_obstacle(long unit_index, s_unit_request *request)
{
	return unit_action_start_positioned_pose(unit_index, _animation_climb, _unit_pose_climb, _animation_enter,
		(point3f const *)((byte *)request + offsetof(s_unit_request, positioned_pose.point)),
		(vector3f const *)((byte *)request + offsetof(s_unit_request, positioned_pose.facing)));
}

// Starts flight immediately or requests a takeoff pose and returns true if the requested animation
// or its fallback starts. Animated takeoff waits for the clip to end before starting flying physics.
// If the takeoff clip fails, the unit tries idle in flying mode. That fallback can succeed without
// starting flying physics.
// @retail 0xec9a0
bool __stdcall unit_action_takeoff(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (request->takeoff.immediate)
	{
		if (unit_animation_base_change(unit_index, _animation_mode_flying, _string_id_current, _string_id_current,
			_animation_idle, k_long_blend_seconds, false, k_animation_lookup_no_flags))
		{
			biped_set_flying_physics(unit_index);
			result = true;
		}
	}
	else
	{
		point3f point;
		vector3f facing;

		object_get_world_position(unit_index, &point);
		unit_action_world_facing_get(UNIT_RECORD_AT(unit_index), &facing);
		result = unit_action_start_positioned_pose(unit_index, _animation_mode_flying, _unit_pose_takeoff, _animation_takeoff, &point, &facing);
	}
	return result;
}

// Lets the animation move the biped from the given point, ending any landing in progress.
// @retail 0xe5690
void __stdcall biped_begin_animated_pose(long unit_index, point3f const *point)
{
	s_biped_record *unit = (s_biped_record *)UNIT_RECORD_AT(unit_index);

	unit->landing_kind = NONE;
	unit->landing_ticks = 0;
	unit->landing_duration_ticks = 0;

	character_physics_set_mode(&unit->physics_mode, _biped_physics_animation);
	object_set_position_and_axes(unit_index, point, NULL, NULL, NULL, false);
}

// Lets the climb animation move the biped from the given point.
// @retail 0xe56f0
void __stdcall biped_begin_vertical_movement(long unit_index, point3f const *point)
{
	s_biped_record *unit = (s_biped_record *)UNIT_RECORD_AT(unit_index);

	unit->landing_kind = NONE;
	unit->landing_ticks = 0;
	unit->landing_duration_ticks = 0;

	character_physics_set_mode(&unit->physics_mode, _biped_physics_vertical_animation);
	object_set_position_and_axes(unit_index, point, NULL, NULL, NULL, false);
}

// Ends any landing in progress and switches the biped to flight.
// @retail 0xe5750
void biped_set_flying_physics(long unit_index)
{
	s_biped_record *unit = (s_biped_record *)UNIT_RECORD_AT(unit_index);

	character_physics_set_mode(&unit->physics_mode, _biped_physics_flying);
	unit->landing_kind = NONE;
	unit->landing_ticks = 0;
	unit->landing_duration_ticks = 0;
}

// Ends takeoff and starts flight physics even if idle fails. The caller must supply a biped.
// @retail 0xecb20
void __stdcall unit_action_enable_hover_after_takeoff(long unit_index, long request_type)
{
	unit_action_restore_after_pose(unit_index, _animation_mode_flying, _animation_idle);

	s_biped_record *unit = (s_biped_record *)UNIT_RECORD_AT(unit_index);

	character_physics_set_mode(&unit->physics_mode, _biped_physics_flying);
	unit->landing_kind = NONE;
	unit->landing_ticks = 0;
	unit->landing_duration_ticks = 0;
}

// Requests a landing at the given point and facing and returns true if the final animation request succeeds.
// If the landing clip fails, the unit tries flying idle. A biped then tries default idle even if flying
// idle starts. Success on that last attempt clears its actions and restores walking physics.
// @retail 0xecb80
bool __stdcall unit_action_land(long unit_index, s_unit_request *request)
{
	bool result = unit_action_start_positioned_pose(unit_index, _animation_mode_flying, _unit_pose_land, _animation_land,
		(point3f const *)((byte *)request + offsetof(s_unit_request, positioned_pose.point)),
		(vector3f const *)((byte *)request + offsetof(s_unit_request, positioned_pose.facing)));

	if (UNIT_ACTION_HEADER_GET(unit_index)->type == _object_kind_biped)
	{
		long action_name;
		long mode_name;

		unit_animation_get_current_names(unit_index, &mode_name, &action_name);
		if (!result || action_name != _animation_land)
		{
			if (unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current,
				_animation_idle, k_failed_landing_blend_seconds, false, k_animation_lookup_no_flags))
			{
				s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));

				memset(actions->active, 0, sizeof(actions->active));
				actions->pose_mode = _unit_pose_none;
				character_physics_set_mode(&((s_biped_record *)UNIT_RECORD_AT(unit_index))->physics_mode, _biped_physics_walking);
				result = true;
			}
			else
			{
				result = false;
			}
		}
	}
	return result;
}

// Ends the landing pose and requests idle in the default mode.
// A biped switches to walking physics even if idle fails.
// @retail 0xecc70
void __stdcall unit_action_restore_walking_after_flight(long unit_index, long request_type)
{
	unit_action_restore_after_pose(unit_index, _animation_mode_default, _animation_idle);

	s_unit_action_header *header = UNIT_ACTION_HEADER_GET(unit_index);

	if (header->type == _object_kind_biped)
		character_physics_set_mode(&((s_biped_record *)header->unit)->physics_mode, _biped_physics_walking);
}

// Requests a perch pose at the given point and facing and returns true if the entry animation
// or idle in the selected perch mode starts.
// A biped already moving under animation control skips the entry animation.
// @retail 0xeccc0
bool __stdcall unit_action_set_perch_pose(long unit_index, s_unit_request *request)
{
	bool result = false;
	long mode_name;

	switch (request->perch_pose.animation_variant)
	{
	case _unit_variant_0:
		mode_name = _animation_perch_0;
		break;
	case _unit_variant_1:
		mode_name = _animation_perch_1;
		break;
	case _unit_variant_2:
		mode_name = _animation_perch_2;
		break;
	case _unit_variant_3:
		mode_name = _animation_perch_3;
		break;
	default:
		goto done;
	}

	long physics_mode = ((s_biped_record *)UNIT_RECORD_AT(unit_index))->physics_mode;
	long action_name = physics_mode == _biped_physics_vertical_animation || physics_mode == _biped_physics_animation ? _animation_idle : _animation_enter;

	result = unit_action_start_positioned_pose(unit_index, mode_name, _unit_pose_perch, action_name, &request->perch_pose.point,
		&request->perch_pose.facing);
done:
	return result;
}

// Prepares a leap and returns true if the exit animation starts and the unit saves the target.
// Without an exit animation, the unit leaves the pose but the function returns false.
// @retail 0xecd50
bool __stdcall unit_action_leap_from_pose(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (unit_action_exit_pose(unit_index, request))
	{
		s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));

		actions->active[1] |= k_unit_request_leap_from_pose_flag;
		actions->leap_target = request->leap.target_vector;
		result = true;
	}
	return result;
}

/* Tries to launch the unit at the saved target on a low arc, at 0.01 above the lowest speed that reaches it.
   Only the minimum speed from the first call is used. The second call supplies the launch velocity.
   The first call aims straight if gravity is nonpositive
   or if both the horizontal distance and the target's height above the unit are at most 0.0001. That leaves
   minimum_speed unset, and the second call still uses whatever it holds. */
// @retail 0xecdc0
void __stdcall unit_action_leap_on_exit(long unit_index, long request_type)
{
	unit_action_restore_after_pose(unit_index, _animation_mode_default, _animation_idle);

	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));
	point3f unit_position;
	real minimum_speed;
	real solved_speed;
	vector3f launch_direction;

	object_get_world_position(unit_index, &unit_position);
	projectile_solve_ballistic_arc(1.0f, 1.0f, &unit_position, &actions->leap_target.xyz, &minimum_speed, NULL, NULL,
		false, &launch_direction, &solved_speed, NULL, NULL, NULL, NULL);
	minimum_speed += k_leap_speed_margin;
	if (projectile_solve_ballistic_arc(minimum_speed, 1.0f, &unit_position, &actions->leap_target.xyz,
		NULL, NULL, NULL, false, &launch_direction, &solved_speed, NULL, NULL, NULL, NULL))
	{
		// Scaling the direction in place gives the velocity used by both the game and physics.
		vector3f_scale(&launch_direction, solved_speed, &launch_direction);
		object_store_velocities(unit_index, &launch_direction, NULL, false);
		physlib_object_set_velocity(unit_index, &launch_direction, NULL, true);
		if (length_sq3f(&launch_direction) > k_leap_wake_speed_squared)
		{
			object_set_physics_at_rest(unit_index, false);
			object_wake_with_parents(unit_index);
			object_request_late_update(unit_index);
		}
	}
}

// Requests the jump preparation animation and returns true if the unit accepts it.
// A heading in the request turns an unattached unit on success.
// Airborne bipeds skip preparation.
// @retail 0xecf30
bool __stdcall unit_action_prepare_jump(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (!unit_animation_blocks_new_action(unit_index) &&
		(UNIT_RECORD_AT(unit_index)->object_type != _object_kind_biped || !biped_is_airborne(unit_index)) &&
		unit_animation_base_change(unit_index, _string_id_current, _string_id_current, _string_id_current,
			_animation_prepare_jump, k_short_blend_seconds, false, k_animation_lookup_no_flags))
	{
		if (request->prepare_jump.has_facing)
			unit_action_set_horizontal_facing(unit_index, &request->prepare_jump.facing);
		result = true;
	}
	return result;
}

// Tries to make a biped jump when the preparation animation ends.
// An airborne biped or one in a hard landing skips the jump.
// @retail 0xecfc0
void __stdcall unit_action_jump_preparation_finished(long unit_index, long request_type)
{
	if (UNIT_RECORD_AT(unit_index)->object_type == _object_kind_biped)
		biped_apply_takeoff_velocity(unit_index);
}

// Convert a point from local to world coordinates or from world to local coordinates.
// These declarations let the console compiler inline the transforms before their definitions.
PRIVATE __forceinline point3f *unit_action_transform_point(transform4x3f const *matrix, point3f const *point, point3f *out);
PRIVATE __forceinline point3f *unit_action_untransform_point(transform4x3f const *matrix, point3f const *point, point3f *out);

// Makes a frame from a position and its forward and up axes. It is built in place so the console compiler can
// inline the axis calculations.
PRIVATE __forceinline void unit_action_frame_build(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up)
{
	out->scale = 1.f;
	out->forward = *forward;
	cross3f(up, forward, &out->left);
	out->up = *up;
	out->position = *position;
}

// Converts local coordinates to a world point in out and returns out. The caller has already applied the matrix scale.
PRIVATE __forceinline point3f *unit_action_point_to_world(transform4x3f const *matrix, real local_x, real local_y, real local_z, point3f *out)
{
	out->x = matrix->up.i * local_z + matrix->left.i * local_y + matrix->forward.i * local_x + matrix->position.x;
	out->y = matrix->up.j * local_z + matrix->left.j * local_y + matrix->forward.j * local_x + matrix->position.y;
	out->z = matrix->up.k * local_z + matrix->left.k * local_y + matrix->forward.k * local_x + matrix->position.z;
	return out;
}

// Holds a unit in its revival pose after a swarm creature takes it over and the caller revives it.
// Returns true if it finds the variant's marker and starts its animation for the requested ticks
// or two seconds if nonpositive. Bipeds switch to walking physics even if the hold fails.
// @retail 0xecff0
bool __stdcall unit_action_revival_hold(long unit_index, s_unit_request *request)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	transform4x3f object_matrix;
	s_object_marker marker;
	bool result = false;

	object_compute_world_transform(unit_index, &object_matrix);
	if (unit->object_type == _object_kind_biped)
		character_physics_set_mode(&((s_biped_record *)UNIT_RECORD_AT(unit_index))->physics_mode, _biped_physics_walking);

	// Each hold animation needs its corresponding marker.
	switch (request->revival.animation_variant)
	{
	case _unit_variant_0:
		result = object_find_markers(unit_index, _marker_revival_hold_0, &marker, 1, false) > 0 &&
			unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current,
				_animation_revival_hold_0, k_short_blend_seconds, false, k_animation_lookup_no_flags);
		break;
	case _unit_variant_1:
		result = object_find_markers(unit_index, _marker_revival_hold_1, &marker, 1, false) > 0 &&
			unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current,
				_animation_revival_hold_1, k_short_blend_seconds, false, k_animation_lookup_no_flags);
		break;
	}
	if (result)
	{
		vector3f forward;
		vector3f up;

		// Turn an unattached unit away from the marker's up axis if possible.
		if (unit->parent_index == NONE)
		{
			vector3f left;

			vector3f_scale(&marker.matrix.up, -1.0f, &forward);
			up = object_matrix.up;
			cross3f(&up, &forward, &left);
			if (0.0f >= vector3f_normalize_get_length(&left))
			{
				up = *g_real_math_up3d;
				left = *g_real_math_left3d;
			}
			cross3f(&left, &up, &forward);
			object_set_position_and_axes(unit_index, NULL, &forward, &up, NULL, false);
		}

		s_animation_node_orientation *root_pose = (s_animation_node_orientation *)((byte *)unit + unit->previous_orientations_offset);
		transform4x3f frame;
		point3f world;
		point3f local;
		quaternionf object_orientation;
		quaternionf inverse_rotation;
		quaternionf orientation;

		// The root stays fixed in the world during the turn. An attached unit does not turn and leaves forward and up
		// unset. This frame still reads them, so its root ends up in an arbitrary pose.
		unit_action_frame_build(&frame, &object_matrix.position, &forward, &up);
		real scale = object_matrix.scale;
		real x = root_pose->translation.x;
		real z = root_pose->translation.z;
		real y = root_pose->translation.y;

		if (scale != 1.0f)
		{
			x *= scale;
			y *= scale;
			z *= scale;
		}
		unit_action_point_to_world(&object_matrix, x, y, z, &world);
		unit_action_untransform_point(&frame, &world, &local);
		quaternion_from_matrix3x3(&object_matrix.rotation, &object_orientation);
		quaternion_from_matrix3x3(&frame.rotation, &inverse_rotation);
		inverse_rotation.w *= -1.0f;
		quaternion_product(&object_orientation, &root_pose->quaternion, &orientation);
		quaternion_product(&inverse_rotation, &orientation, &orientation);
		root_pose->translation = local;
		root_pose->quaternion = orientation;

		// Nonpositive durations default to two seconds.
		actions->revival_hold_ticks = request->revival.hold_ticks;
		if (actions->revival_hold_ticks <= 0)
			actions->revival_hold_ticks = g_game_time_globals->ticks_per_second << k_revival_duration_shift;
		actions->active[1] |= k_unit_request_revival_hold_flag;
	}
	return result;
}

// Counts down the revival hold and returns true while the hold continues.
// When the timer expires, tries to play the release and returns false.
// Leaving both hold animations early skips the release.
// @retail 0xed560
bool __stdcall unit_action_revival_hold_update(long unit_index, long request_type)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));
	bool result = false;
	long action_name;
	long mode_name;

	unit_animation_get_current_names(unit_index, &mode_name, &action_name);
	if ((action_name == _animation_revival_hold_0 || action_name == _animation_revival_hold_1) && actions->revival_hold_ticks > 0)
	{
		if (--actions->revival_hold_ticks > 0)
			result = true;
		else
			unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current,
				_animation_revival_release, k_short_blend_seconds, false, k_animation_lookup_no_flags);
	}
	return result;
}

/* Requests the animation that lets a squad member out of a vehicle and returns true if the unit accepts it.
   The spawn is then due at the first primary event, or after three seconds without one. A delay that rounds to
   zero ticks never triggers the spawn. */
// @retail 0xed600
bool unit_action_play_spawn_animation(long unit_index, s_unit_actions *actions)
{
	bool result = false;
	c_animation_channel *channel = NULL;

	if (unit_animation_play_name(unit_index, _animation_squad_spawn, 0.0f, &channel, _action_channel_default))
	{
		real event_time = channel->get_event_time();

		if (event_time >= 0.0f)
			actions->squad_spawn_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * event_time);
		else
			actions->squad_spawn_ticks = g_game_time_globals->ticks_per_second * k_squad_spawn_fallback_seconds;
		result = true;
	}
	return result;
}

// Requests that a vehicle let out a squad member and returns true if the first animation request succeeds.
// A closing vehicle requests opening first and leaves the spawn animation to the update.
// Otherwise it requests the spawn animation at once.
// @retail 0xed680
bool __stdcall unit_action_begin_squad_spawn(long unit_index, s_unit_request *request)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));
	long action_name;
	long mode_name;
	bool result;

	actions->squad_index = request->squad_spawn.squad_index;
	actions->squad_starting_location_index = request->squad_spawn.starting_location_index;
	actions->squad_spawn_ticks = NONE;
	unit_animation_get_current_names(unit_index, &mode_name, &action_name);
	if (action_name == _animation_close)
		result = unit_action_play_animation_tree(unit_index, _animation_open);
	else
		result = unit_action_play_spawn_animation(unit_index, actions);
	if (result)
		actions->active[1] |= k_unit_request_squad_spawn_flag;
	return result;
}

// Advances the vehicle's spawn request and returns true while it waits. Failed playback ends the request.
// A zero-tick delay allows a retry once the base action is no longer squad spawn.
// A positive countdown reaching zero ends the request and tries to spawn unless the body is depleted.
// @retail 0xed710
bool __stdcall unit_action_squad_spawn_update(long unit_index, long request_type)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	long action_name;
	long mode_name;
	bool result = true;

	unit_animation_get_current_names(unit_index, &mode_name, &action_name);

	// A frozen, paused or finished opening no longer delays the spawn.
	if (action_name != _animation_open ||
		(state->flags & k_animation_state_is_frozen_flag) ||
		!TEST_FIELD_BIT(state->channels[_animation_channel_base].is_playing) ||
		(state->channels[_animation_channel_base].status_flags & k_channel_is_paused_flag) ||
		(state->channels[_animation_channel_base].status_flags & k_channel_has_ended_flag))
	{
		if (action_name != _animation_squad_spawn && actions->squad_spawn_ticks <= 0)
		{
			result = unit_action_play_spawn_animation(unit_index, actions);
		}
		else if (actions->squad_spawn_ticks > 0 && --actions->squad_spawn_ticks <= 0)
		{
			// Spawn one member without requesting garbage collection.
			if (!TEST_FIELD_BIT((unit->vitality_flags_word >> _body_depleted_bit) & 1))
				squad_spawn(1, actions->squad_index, actions->squad_starting_location_index, true, false);
			actions->squad_index = NONE;
			actions->squad_starting_location_index = NONE;
			result = false;
		}
	}
	return result;
}

/* Tries the flinch animation in flinch mode, then default mode, and always returns true.
   Schedules the weapon loss check at the first primary event or a third of the way through
   the clip without one. A zero-tick delay or failed playback puts the check on the next update. */
// @retail 0xed800
bool __stdcall unit_action_start_flinch(long unit_index, s_unit_request *request)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);

	actions->flinch_ticks = 0;
	if (unit_animation_base_change(unit_index, _animation_flinch, _string_id_current, _string_id_current,
		_animation_flinch, k_long_blend_seconds, false, k_animation_lookup_no_flags) ||
		unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current,
			_animation_flinch, k_long_blend_seconds, false, k_animation_lookup_no_flags))
	{
		s_animation_state *state = UNIT_ANIMATION_STATE(unit);
		real event_time = state->channels[_animation_channel_base].get_event_time();

		if (event_time >= 0.0f)
		{
			actions->flinch_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * event_time);
		}
		else
		{
			real fallback_time = state->channels[_animation_channel_base].get_duration() * k_flinch_fallback_fraction;
			actions->flinch_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * fallback_time);
		}
	}
	actions->active[1] |= k_unit_request_flinch_flag;
	return true;
}

// Counts down to the weapon check and returns true while it is pending. The unit keeps a melee weapon.
// In place of any other primary weapon, an actor's unit tries to create the one named in its melee settings.
// If none is created, the unit drops its weapon. If the unit cannot take the new weapon, nothing else is tried.
// @retail 0xed910
bool __stdcall unit_action_resolve_weapon_loss(long unit_index, long request_type)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	s_record_pool *objects = g_object_headers;
	bool result = true;

	if (--actions->flinch_ticks <= 0)
	{
		long weapon_index = unit_action_hand_weapon_get(UNIT_RECORD_AT(unit_index), _unit_hand_primary);

		if (weapon_index != NONE &&
			// The byte that holds is_melee_weapon is read alone to match the original's code.
			!(((s_weapon_definition const *)g_tag_instances[((s_object_header_datum *)objects->data)
				[weapon_index & k_object_pool_index_mask].object->definition_index & k_tag_index_mask].bytes)
				->flag_bytes[k_weapon_flags_high_byte] & k_melee_weapon_high_byte_mask))
		{
			long actor_index = unit->actor_index;

			if (actor_index != NONE)
			{
				s_character_melee_settings *melee = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index);

				if (melee && melee->flinch_weapon_index != NONE)
				{
					s_object_placement_data placement;

					object_placement_set_defaults(&placement, melee->flinch_weapon_index, unit_index, NULL);

					long new_weapon_index = object_new_from_placement(&placement);

					if (new_weapon_index != NONE)
					{
						unit_give_weapon(unit_index, new_weapon_index, _give_weapon_replace_primary);
						return false;
					}
				}
			}

			// Drop the original if no replacement was created.
			s_unit_request drop;

			drop.type = _unit_request_drop_weapon;
			drop.drop_weapon.leave_hand_empty = true;
			unit_action_drop_weapon(unit_index, &drop);
		}
		result = false;
	}
	return result;
}

/* Plays the melee flurry that actors use to taunt and returns true if the animation starts.
   Its primary event can damage nearby objects. Distributed clients leave the damage to the host. */
// @retail 0xeda30
bool __stdcall unit_action_melee_flurry(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current,
		_animation_melee_flurry, k_long_blend_seconds, false, k_animation_lookup_no_flags))
		result = true;
	return result;
}

void actor_behavior_record_deployed_weapon(long actor_index, long deployed_weapon_index);

// Tries to deploy the primary weapon by dropping it and creating its deployed object.
// The object stands upright at the probe hit. Without a hit, it uses the unit's
// height and axes at the marker's horizontal position or the weapon's if no marker exists.
// @retail 0xeda70
void __stdcall unit_action_place_deployed_weapon(long unit_index)
{
	s_record_pool *objects = g_object_headers;
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	long weapon_index = unit_action_hand_weapon_get(unit, _unit_hand_primary);

	if (weapon_index != NONE)
	{
		s_weapon_definition const *weapon_tag_record = (s_weapon_definition const *)
			g_tag_instances[((s_object_header_datum *)objects->data)
				[weapon_index & k_object_pool_index_mask].object->definition_index & k_tag_index_mask].bytes;

		if (weapon_tag_record->deployed_definition_index != NONE)
		{
			s_object_marker marker;
			point3f position;
			point3f unit_position;
			vector3f forward;
			vector3f up;

			// Probe down from above the deployment marker.
			if (object_find_markers(weapon_index, _marker_weapon_deployment, &marker, 1, false) > 0)
			{
				point3f start;
				vector3f probe;
				s_collision_test_result collision;

				collision.material_type = NONE;
				position = marker.matrix.position;
				forward = marker.matrix.forward;
				up = marker.matrix.up;
				start.x = g_real_math_up3d->i * k_deployment_probe_height + position.x;
				start.y = g_real_math_up3d->j * k_deployment_probe_height + position.y;
				start.z = g_real_math_up3d->k * k_deployment_probe_height + position.z;
				probe.i = g_real_math_up3d->i * -1.0f;
				probe.j = g_real_math_up3d->j * -1.0f;
				probe.k = g_real_math_up3d->k * -1.0f;
				if (collision_trace_line(k_collision_pathfinding_mask, &start, &probe, NONE, NONE, &collision))
				{
					position = collision.point;
					up = *g_real_math_up3d;
					forward.k = 0.0f;
					if (vector3f_normalize_get_length(&forward) == 0.0f)
						forward = *g_real_math_forward3d;
				}
				else
				{
					object_get_world_position(unit_index, &unit_position);
					object_get_facing_in_world(unit_index, &forward, &up);
					position = marker.matrix.position;
					position.z = unit_position.z;
				}
			}
			else
			{
				object_get_world_position(weapon_index, &position);
				object_get_world_position(unit_index, &unit_position);
				object_get_facing_in_world(unit_index, &forward, &up);
				position.z = unit_position.z;
			}

			// Free the hand before creating the deployed object.
			s_unit_request drop;

			drop.type = _unit_request_drop_weapon;
			drop.drop_weapon.leave_hand_empty = true;
			if (unit_action_drop_weapon(unit_index, &drop))
			{
				s_unit_record *current = UNIT_RECORD_AT(unit_index);
				s_object_placement_data placement;

				object_placement_set_defaults(&placement, weapon_tag_record->deployed_definition_index, NONE, NULL);
				placement.position = position;
				placement.forward = forward;
				placement.up = up;

				long deployed_index = object_new_from_placement(&placement);

				// An actor marks the carried weapon for deletion even if opening fails.
				if (deployed_index != NONE && current->actor_index != NONE)
				{
					s_unit_request open;

					open.type = _unit_request_open;
					open.playback_options.finish_immediately = false;
					PORT_SET(open.playback_options.should_hold_animation, false); // a stray 1 can pause the opening animation
					unit_action_begin_opening(deployed_index, &open);
					actor_behavior_record_deployed_weapon(current->actor_index, deployed_index);
					object_request_deletion(weapon_index);
				}
			}
		}
	}
	// Mark the attempt complete even if creation failed. The finish handler must not try again.
	actions->weapon_deployment_attempted = true;
}

// Starts the animation that deploys the primary weapon and returns true if it starts.
// On success, an unattached unit turns toward the requested horizontal direction if it can normalize it.
// @retail 0xede60
bool __stdcall unit_action_plant_weapon(long unit_index, s_unit_request *request)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index));
	bool result = false;

	if (unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current,
		_animation_plant_weapon, k_long_blend_seconds, false, k_animation_lookup_no_flags))
	{
		actions->active[1] |= k_unit_request_plant_weapon_flag;
		actions->weapon_deployment_attempted = false;
		if (request->weapon_deployment.has_facing)
		{
			point2f facing = request->weapon_deployment.facing.xy;

			if (normalize2d(&facing) > 0.0f)
				unit_action_set_horizontal_facing(unit_index, &facing);
		}
		result = true;
	}
	return result;
}

/* Returns true while waiting for the deployment action's primary event.
   Reaching the event triggers one deployment attempt. A change of base action
   also ends the wait, even if the clip has no event. */
// @retail 0xedf10
bool __stdcall unit_action_plant_weapon_update(long unit_index, long request_type)
{
	bool done = false;
	long action_name;
	long mode_name;

	unit_animation_get_current_names(unit_index, &mode_name, &action_name);
	if (action_name != _animation_plant_weapon)
	{
		done = true;
	}
	else
	{
		switch (unit_animation_get_event_phase(unit_index, true))
		{
		case _animation_event_reached:
			unit_action_place_deployed_weapon(unit_index);
			done = true;
			break;
		}
	}
	return !done;
}

// Tries to set the weapon up at the end of the animation if its event has not already tried.
// @retail 0xedf60
void __stdcall unit_action_plant_weapon_finished(long unit_index, long request_type)
{
	if (!UNIT_ACTIONS_GET(UNIT_RECORD_AT(unit_index))->weapon_deployment_attempted)
		unit_action_place_deployed_weapon(unit_index);
}

/* Stands a unit upright and turns it to a horizontal direction, unless it is attached to another object. */
// @retail 0xedfa0
void unit_action_set_horizontal_facing(long unit_index, point2f const *facing)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);

	if (unit->parent_index == NONE)
	{
		vector3f_assign(&unit->forward, facing->x, facing->y, 0.0f);
		unit->up = *g_real_math_up3d;
	}
}

/* Stands an unattached unit upright and turns it toward the horizontal part of its aim.
   A horizontal length below 0.0001 leaves the unit unchanged. */
// @retail 0xedff0
void unit_action_face_aim(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	point2f facing = unit->aim_direction.xy;

	if (planar_normalize(&facing) > 0.0f)
		unit_action_set_horizontal_facing(unit_index, &facing);
}

/* Converts a local point to world coordinates in out and returns out.
   This inline form of transform4x3f_apply_point maps a point to the frame origin at zero scale. */
PRIVATE __forceinline point3f *unit_action_transform_point(transform4x3f const *matrix, point3f const *point, point3f *out)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;

	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	out->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	out->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	out->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
	return out;
}

/* Converts a world point to local coordinates in out and returns out.
   This inline form of matrix4x3_unapply_point writes the zero point at zero scale. */
PRIVATE __forceinline point3f *unit_action_untransform_point(transform4x3f const *matrix, point3f const *point, point3f *out)
{
	if (matrix->scale != 0.0f)
	{
		real x = point->x - matrix->position.x;
		real y = point->y - matrix->position.y;
		real z = point->z - matrix->position.z;

		if (matrix->scale != 1.0f)
		{
			real inverse = 1.0f / matrix->scale;

			x = inverse * x;
			y = inverse * y;
			z = inverse * z;
		}
		out->x = matrix->forward.k * z + matrix->forward.j * y + matrix->forward.i * x;
		out->y = matrix->left.k * z + matrix->left.j * y + matrix->left.i * x;
		out->z = matrix->up.k * z + matrix->up.j * y + matrix->up.i * x;
	}
	else
	{
		out->x = 0.0f;
		out->y = 0.0f;
		out->z = 0.0f;
	}
	return out;
}

// Places the unit at the requested point and facing and returns true if the animation or idle in
// the same mode starts. Success detaches the unit and records the pose. Animation drives bipeds.
// Other units leave the physics world if active and move directly to the requested point.
// @retail 0xee090
bool __stdcall unit_action_start_positioned_pose(long unit_index, long mode_name, long pose_mode, long action_name, point3f const *point,
	vector3f const *facing)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	bool result = unit_animation_base_change(unit_index, mode_name, _string_id_current, _string_id_current,
		action_name, k_short_blend_seconds, false, k_animation_lookup_no_flags);

	if (!result)
	{
		result = unit_animation_base_change(unit_index, mode_name, _string_id_current, _string_id_current,
			_animation_idle, k_short_blend_seconds, false, k_animation_lookup_no_flags);
	}
	if (result)
	{
		object_detach_by_type(unit_index);

		// Only bipeds switch to animation physics and adjust the previous root pose.
		if (unit->object_type != _object_kind_biped)
		{
			if (TEST_FIELD_BIT((unit->rigid_body_flags >> _unit_physics_active_bit) & 1))
			{
				object_physics_remove_from_world(unit_index);
				object_change_velocities_and_wake(unit_index, g_real_math_zero_vector3d, g_real_math_zero_vector3d);
			}
			object_set_position_and_axes(unit_index, point, facing, g_real_math_up3d, NULL, false);
		}
		else
		{
			vector3f flat;
			transform4x3f object_matrix;
			transform4x3f target;
			point3f local;
			quaternionf object_orientation;
			quaternionf target_orientation;
			quaternionf orientation;

			// Keep the old axes if the horizontal facing is too short to normalize.
			flat = *facing;
			flat.k = 0.0f;
			object_compute_world_transform(unit_index, &object_matrix);
			biped_begin_animated_pose(unit_index, point);
			if (vector3f_normalize_get_length(&flat) > 0.0f)
				object_set_position_and_axes(unit_index, NULL, &flat, g_real_math_up3d, NULL, false);

			s_animation_node_orientation *root_pose = (s_animation_node_orientation *)((byte *)unit + unit->previous_orientations_offset);
			point3f world;

			// Express the old world pose relative to the target so the body starts in place. This uses the full facing.
			// It matches the biped's own frame only if the facing is horizontal.
			matrix4x3_from_position_and_axes(&target, point, facing, g_real_math_up3d);
			unit_action_transform_point(&object_matrix, &root_pose->translation, &world);
			unit_action_untransform_point(&target, &world, &local);
			quaternion_from_matrix3x3(&object_matrix.rotation, &object_orientation);
			quaternion_from_matrix3x3(&target.rotation, &target_orientation);
			target_orientation.w *= -1.0f;
			quaternion_product(&object_orientation, &root_pose->quaternion, &orientation);
			quaternion_product(&target_orientation, &orientation, &orientation);
			root_pose->translation = local;
			root_pose->quaternion = orientation;
		}
		actions->pose_mode = (short)pose_mode;
	}
	return result;
}

enum { k_unit_vertical_axis = 2 };

/* Stands the unit upright at the root's position minus the default root height and always returns true.
   Removing the model's root rotation gives the heading. Unless either name is NONE, the unit
   tries the requested animation before restoring the default root pose. */
// @retail 0xee460
bool __stdcall unit_action_align_to_root(long unit_index, long mode_name, long action_name)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_object_definition *definition = (s_object_definition *)
		g_tag_instances[UNIT_RECORD_AT(unit_index)->definition_index & k_tag_index_mask].bytes;
	s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
	s_render_model_tag_view *render_model =
		(s_render_model_tag_view *)g_tag_instances[model->render_model_index & k_tag_index_mask].bytes;
	s_render_model_node *root = render_model->nodes;
	transform4x3f inverse_root = root->inverse;
	point3f root_position = root->default_translation;
	quaternionf root_orientation = root->default_rotation;
	s_unit_record *current = UNIT_RECORD_AT(unit_index);
	transform4x3f const *world_root = (transform4x3f const *)((byte *)current + current->node_matrices_offset);
	point3f position = world_root->position;
	transform4x3f matrix;
	vector3f forward;

	position.z = position.z - root_position.z;
	matrix4x3_concatenate(world_root, &inverse_root, &matrix);
	forward = matrix.forward;
	// The vertical component (forward.k) uses the array member to match the original code.
	forward.n[k_unit_vertical_axis] = 0.0f;
	if (normalize3d(&forward) == 0.0f)
		forward = *g_real_math_forward3d;
	object_set_position_and_axes(unit_index, &position, &forward, g_real_math_up3d, NULL, false);
	if (mode_name != NONE && action_name != NONE)
		unit_animation_base_change(unit_index, mode_name, _string_id_current, _string_id_current,
			action_name, 0.0f, false, k_animation_set_tries_default_set_flag);

	s_animation_node_orientation *root_pose = (s_animation_node_orientation *)((byte *)unit + unit->previous_orientations_offset);

	root_pose->translation = root_position;
	root_pose->quaternion = root_orientation;
	object_refresh_nodes_and_bounds(unit_index);
	return true;
}

// Requests the first-person weapon animation for the given hand.
// A local player's unit also receives overheat and recovery requests.
// Firing sets that hand's animation blend timer to 0.3 seconds even if the shot fails.
// @retail 0xee680
void first_person_weapon_apply_state(long user_index, long state, long hand, long weapon_index)
{
	if (local_player_exists(user_index))
	{
		long player_index = g_local_player_assignments->players_by_user[user_index];

		long unit_index = PLAYER_DATUM_AT(player_index)->unit_index;

		if (unit_index != NONE)
		{
			switch (state)
			{
			case _first_person_overheat:
			{
				long request_type;
				if (hand != _unit_hand_primary)
					request_type = _unit_request_offhand_overheat;
				else
					request_type = _unit_request_overheat;
				unit_request_by_type(unit_index, request_type);
				break;
			}
			case _first_person_recover:
			{
				long request_type;
				if (hand != _unit_hand_primary)
					request_type = _unit_request_offhand_recover;
				else
					request_type = _unit_request_recover;
				unit_request_by_type(unit_index, request_type);
				break;
			}
			case _first_person_fire_0:
			case _first_person_fire_1:
			case _first_person_failed_shot_0:
			case _first_person_failed_shot_1:
			{
				s_unit_record *unit = UNIT_RECORD_AT(unit_index);

				if (hand == _unit_hand_primary)
					unit->primary_fire_blend_ticks = unit_action_round_ticks((real)g_game_time_globals->ticks_per_second * k_fire_blend_seconds);
				else
					unit->secondary_fire_blend_ticks = unit_action_round_ticks((real)g_game_time_globals->ticks_per_second * k_fire_blend_seconds);
				break;
			}
			}
		}
	}
	first_person_weapon_play_state(user_index, weapon_index, hand, state);
}

// Requests the weapon animation in the local first-person view for the hand selected by the state.
// Immediate local removal rebuilds both slots without playback. Without a local user,
// only a player-controlled holder can start the animation on the weapon itself.
// @retail 0xee7f0
void unit_set_first_person_state(long unit_index, long state)
{
	long user_index;

	if (unit_get_player_index(unit_index) == NONE)
		user_index = NONE;
	else
		user_index = player_get_user_index(unit_get_player_index(unit_index));

	long hand;

	switch (state)
	{
	case _first_person_offhand_put_away:
	case _first_person_offhand_draw:
	case _first_person_offhand_remove:
		hand = _unit_hand_offhand;
		break;
	default:
		hand = _unit_hand_primary;
		break;
	}

	first_person_weapon_play_state(user_index, unit_action_hand_weapon_get(UNIT_RECORD_AT(unit_index), hand),
		hand, state);
}

// Starts to draw a weapon: resets its triggers and magazines, requests its draw animation and sets its timers.
// state_ticks follows the first-person animation. draw_delay_ticks delays the battery-ready signal while held.
// An immediate draw clears the first and leaves the second alone. Unless silent, also plays the draw effect,
// even if the animation fails.
// @retail 0xfff40
void __stdcall weapon_begin_draw(long weapon_index, bool silent, bool immediate)
{
	s_weapon_firing_view *weapon = (s_weapon_firing_view *)OBJECT_DATUM_AT(weapon_index);
	s_weapon_definition const *definition =
		(s_weapon_definition const *)g_tag_instances[weapon->definition_index & k_tag_index_mask].bytes;
	weapon_clear_triggers_and_magazines(weapon_index);
	weapon_change_state_and_animation(weapon_index, _weapon_state_draw, true);
	if (!silent)
		weapon_play_effect(weapon_index, definition->draw_effect, NONE, 0.0f, 0.0f);

	// The tag delay and the first-person animation have independent timers.
	if (immediate)
		weapon->state_ticks = 0;
	else
	{
		weapon->status_flags &= ~(long)k_weapon_draw_delay_elapsed;
		weapon->draw_delay_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * definition->draw_delay);
		weapon->state_ticks = first_person_weapon_animation_ticks(weapon_index, _animation_draw,
			_weapon_timing_interrupt_or_end);
	}
}
