// @flags /O2 /arch:SSE /Gr
/* The players of the game and the globals they share: who plays, on which machine and controller, and with which unit.
   players_update_spawns_and_actions spawns players and applies input. See players_late_update for timers,
   the world boundary, pickups and section triggers. After a switch, follow players_relocate_after_bsp_load
   in player_creation.cpp.
   To find a subject, search for one of these functions:
     setup for each map            players_allocate_state, players_reset_on_map_load
     settings and appearance       player_configuration_verify, player_set_configuration, player_get_representation,
                                   player_apply_object_appearance
     emblem values for tags        player_appearance_get_function_value
     machines, users, controllers  players_set_machines, players_set_local_machine, players_update_connections,
                                   player_set_local_user, player_update_controller_binding
     finding a player              first_user_with_a_player, player_index_from_absolute_index, unit_get_player_index
     a player's slot in the pool   player_initialize_from_record, player_release_slot, players_swap_slots
     unit and spawning             player_set_unit, player_spawn_unit, player_choose_spawn_location,
                                   player_predict_spawn_resources
     return beside a teammate      players_start_countdown, players_update_respawn_countdown
     input of one tick             player_action_input_has_valid_values, player_action_update_latches,
                                   player_perform_action_requests
     what holds back a checkpoint  players_find_shield_depleted_unit, players_find_ungrounded_unit
     screen flashes of pickups     player_request_shield_overcharge_flash
     tests over all players        players_any_is_fully_camouflaged, players_any_flashlight_is_at_full_brightness

   A local user has a view on this machine. A player's unit is the biped (a walking character) or vehicle they control.
   An object's root is the top of its chain of parents, such as the vehicle for its driver, or the object itself.
   A BSP is one section of the level, and a cluster is a region within it. Only one BSP is loaded at a time.
   In a distributed game the host decides what happens. A distributed client asks it and receives the results.
   g_local_player_assignments covers the start of s_players_globals. The full record also maps
   controllers to players and holds the list of machines. */

#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "object_placement_data.h"
#include "player_action.h"
#include "base_definitions.h"
#include "player_update_fields.h"
#include "player_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "game_state_memory.h"
#include "data_array.h"
#include "data_iterator.h"
#include "game_engine_interface.h"
#include "simulation_view_records.h"
#include <string.h>

#include "ai.h"
#include "record_pool.h"
#include "simulation_world_and_updates.h"
#include "simulation_entity_create.h"
#include "biped_airborne.h"
#include "camera_effects.h"
#include "player_control_view.h"
#include "first_person_user_unit.h"
#include "first_person_users.h"
#include "marker_accessors.h"
#include "object_transforms.h"
#include "object_attachment.h"
#include "object_memory_and_update.h"
#include "object_deletion.h"
#include "object_creation.h"
#include "simulation_objects.h"
#include "player_interaction.h"
#include "unit_object_type.h"
#include "radar_blips.h"
#include "player_lifecycle.h"
#include "game_option_records.h"
#include "game_engine_player_colors.h"
#include "resource_requests.h"
#include "new_hud_state_and_layouts.h"
#include "game_results_record_and_updates.h"
#include "object_base_type.h"
#include "multiplayer_score_tracking.h"
#include "player_spawn_influences.h"
#include "structure_location.h"
#include "render_visibility_lists.h"
#include "unit_seat_entry_animation.h"
#include "simulation_event_senders.h"
#include "player_betrayal_prompt.h"
#include "player_marker_activity.h"
#include "unit_carried_item_removal.h"
#include "unit_animation_access.h"
#include "weapons.h"
#include "cutscene_state.h"
#include "player_relocation.h"
#include "campaign_players.h"
#include "damage.h"
#include "damage_report.h"
#include "player_timed_effects.h"
#include "trigger_volumes.h"
#include "main_requests.h"
#include "player_hints.h"
#include "game_loop.h"
#include "loading.h"
#include "player_betrayal_limits.h"
#include "local_players.h"
#include "player_team_colors.h"
#include "player_control_gamepad_input.h"
#include "player_hud_markers.h"

#include <wchar.h>
#include "object_queries.h"
#include "unit_requests.h"
#include "object_tag_definitions.h"
#include <math.h>
#include "vector_magnitudes.h"
#include "unit_weapon_views.h"
#include "units.h"
#include "game_engine_shared_rules.h"
#include "game_state_module_callbacks.h"
#include "game_engine_events.h"
#include "effects.h"
#include "main_globals.h"
#include "value_limits.h"
#include "angles.h"
#include "teleporters.h"
#include "whole_byte.h"
#include "port_differences.h"
#include "vehicle_tag_definition.h"
#include "weapon_definition.h"
#include "frame_storage.h"
#include "curve_tables.h"

enum
{
	k_player_machine_count = sizeof(((s_players_globals *)0)->machine_addresses) / sizeof(s_machine_address),
	k_player_pool_alignment_bits = 0,  /* no extra alignment */
	k_campaign_team = 1,
	k_rated_playlist_count = 16,
	k_maximum_handicap = 3,
	k_maximum_access_level = 7,
	k_emblem_flag_0 = 1,
	k_emblem_flag_1 = 2,
	k_emblem_flag_2 = 4,
	k_all_appearance_colors = 0xf
};

#define k_emblem_foreground_scale 0.015625f  /* 1/64 */
#define k_emblem_background_scale 0.03125f  /* 1/32 */

// Bits and masks of s_player_datum::flags_word. Masks ending in _high apply to its high byte, flags_high.
enum
{
	_player_connected_bit = 0,
	k_blocking_teleporter = 1 << _teleporter_player_blocking_teleporter_bit,
	_player_use_consumed_bit = 4,
	_player_switch_consumed_bit = 5,
	_player_vehicle_ban_bit = 11,
	k_player_use_consumed = 1 << _player_use_consumed_bit,
	k_player_switch_consumed = 1 << _player_switch_consumed_bit,
	k_boot_requested = 0x200,
	k_clear_boot_requested = 0xffff & ~k_boot_requested,
	k_can_request_boot = 0x400,
	k_can_request_boot_high = k_can_request_boot >> 8,
	k_vehicle_ban_high = (1 << _player_vehicle_ban_bit) >> 8,
	k_teleport_effect_high = k_player_teleport_effect >> 8
};

enum
{
	k_pickup_flash_priority = 2,
	_initial_profile = 0,  /* a level's starting profile for the first spawn */
	_respawn_profile = 1,
	k_use_saved_loadout = 0x20,  /* in s_loaded_scenario::flags */
	k_spawn_prediction_interval_ms = 250
};

#define k_coop_respawn_seconds 3.0f
#define k_pickup_flash_seconds 2.0f
#define k_shield_flash_channel 0.8f
#define k_camouflage_flash_channel 0.35f
#define k_healing_flash_gray 0.917647f
#define k_spawn_score_floor -1000.0f

/* Set while the current map restarts. Active players rejoin in their old slots. */
bool g_main_map_restart_in_progress;

// Marks every local user or controller slot as unassigned.
static inline void player_index_array_reset(long *indices)
{
	memset(indices, NONE, k_local_player_limit * sizeof(long));
}

// Clears the local bindings and counts. The player records can survive a change of bindings.
static inline void players_reset_local_bindings(s_players_globals *globals)
{
	globals->user_count = 0;
	globals->bound_gamepad_count = 0;
	player_index_array_reset(globals->players_by_user);
	player_index_array_reset(globals->controller_player_indices);
}

// Allocates the player pool and globals and clears the local user and controller mappings.
// @retail 0x14b4b0
void players_allocate_state(void)
{
	g_player_records = data_new_inlined("players", k_variant_player_limit, (long)sizeof(s_player_datum),
		k_player_pool_alignment_bits, g_game_state_allocator);
	s_players_globals *globals = (s_players_globals *)game_state_reserve_block("players globals", "players_global", sizeof(s_players_globals));
	g_local_player_assignments = (s_local_player_assignments *)globals;
	players_reset_local_bindings(globals);
}

// Clears the pointers to the player pool and player globals.
// @retail 0x14b560
void players_clear_storage_references(void)
{
	if (g_player_records)
	{
		g_player_records = 0;
	}
	if (g_local_player_assignments)
	{
		g_local_player_assignments = 0;
	}
}

// Resets the player pool, globals and AI player links on a new map. Skips restarts.
// @retail 0x14b580
void players_reset_on_map_load(void)
{
	if (!g_main_map_restart_in_progress)
	{
		s_players_globals *globals = (s_players_globals *)g_local_player_assignments;
		s_record_pool *players = g_player_records;

		memset(globals, 0, sizeof(s_players_globals));
		players_reset_local_bindings(globals);
		globals->bsp_switch_trigger_index = NONE;
		globals->reserved_unit_index = NONE;
		globals->respawn_block_reason = _respawn_clear;
		players->valid = true;
		record_pool_release_all(players);
		// The call through a pointer, here and on unload, matches the original's code.
		void (*reset_players)(void) = ai_players_reset;
		reset_players();
		((s_players_globals *)g_local_player_assignments)->local_machine_index = NONE;
	}
}

// Invalidates the player pool and clears counts, local bindings and AI player links. Skips restarts.
// @retail 0x14b600
void players_deactivate_on_map_unload(void)
{
	if (!g_main_map_restart_in_progress)
	{
		g_player_records->valid = false;
		void (*reset_players)(void) = ai_players_reset;
		reset_players();

		s_players_globals *globals = (s_players_globals *)g_local_player_assignments;

		globals->player_count = 0;
		players_reset_local_bindings(globals);
	}
}

// Each representation (player model) supplies the unit tag and the variant used at spawn.
struct s_player_representation
{
	byte unknown00[0xb4];
	long spawn_tag_index;
	long model_variant;
};
CHECK_SIZE(s_player_representation, 0xbc);

/* Tests and changes a flag by the number of its bit. */
#define FLAG(bit) (1 << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

// The emblem functions need a direct appearance member. Casting the byte array changes
// when the compiler calculates the address of the player.
struct s_player_appearance_slot
{
	long longs_before_appearance[offsetof(s_player_datum, appearance) / sizeof(long)];
	s_player_appearance appearance;
	byte bytes_after_appearance[sizeof(s_player_datum) - offsetof(s_player_datum, appearance) - sizeof(s_player_appearance)];
};
CHECK_SIZE(s_player_appearance_slot, sizeof(s_player_datum));
CHECK_OFFSET(s_player_appearance_slot, appearance, offsetof(s_player_datum, appearance));

// Returns the player slot with its appearance available as an s_player_appearance.
// Record creation and the respawn loop also need the cast after indexing for the same load order.
static inline s_player_appearance_slot *player_appearance_slot_get(long player_index)
{
	return (s_player_appearance_slot *)g_player_records->data + (player_index & k_player_slot_mask);
}

// Returns the player record without checking that the index still identifies a player.
// Index the typed pool here. PLAYER_DATUM_AT uses byte arithmetic and changes the callers' loads.
static inline s_player_datum *player_get(long player_index)
{
	return (s_player_datum *)g_player_records->data + (player_index & k_player_slot_mask);
}

PRIVATE bool player_appearance_get_function_value(long name, s_player_appearance const *appearance, real *value);

// Returns true if a game engine is active and the variant enables teams.
static inline bool game_has_teams()
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = g_current_game->variant_flags.teams_enabled;

	return result;
}

// Clamps the player's settings in place. Campaign starts with team 1 and the first model
// specified by a starting location, or model 0 if none is specified.
// In team games, a team the player cannot select becomes NONE.
// @retail 0x14bc80
void player_configuration_verify(s_player_settings_block *configuration)
{
	s_loaded_scenario *scenario = g_scenario;
	s_tag_header_globals *globals = g_globals_tag;

	// The first start with a model overrides the campaign default.
	if (g_current_game->game_mode == _game_mode_campaign_level)
	{
		long representation_index = 0;

		for (long i = 0; i < scenario->starting_location_count; i++)
		{
			s_scenario_starting_location *starting_location = &scenario->starting_locations[i];

			if (starting_location->representation_index != NONE)
			{
				representation_index = starting_location->representation_index;
				break;
			}
		}
		/* Written this way to match the original's code, which stores the team first. */
		*(char volatile *)&configuration->team_index = k_campaign_team;
		*(char volatile *)&configuration->representation_index = (char)representation_index;
	}

	// Leave unset choices at NONE and clamp the rest to their valid ranges.
	if (configuration->representation_index != NONE)
	{
		configuration->representation_index = PIN(configuration->representation_index, 0, globals->player_representation_count - 1);
	}
	if (configuration->displayed_level != NONE)
	{
		configuration->displayed_level = PIN(configuration->displayed_level, 0, k_maximum_matchmaking_level);
	}
	if (configuration->highest_level != NONE)
	{
		configuration->highest_level = PIN(configuration->highest_level, 0, k_maximum_matchmaking_level);
	}

	// Discard the whole rating if its playlist is invalid.
	if (configuration->rated_playlist_index != NONE && configuration->rated_playlist_index >= 0 && configuration->rated_playlist_index < k_rated_playlist_count)
	{
		configuration->rating_points = PIN(configuration->rating_points, 0, k_maximum_rating_points);
		configuration->adjusted_skill_level = PIN(configuration->adjusted_skill_level, 0, k_maximum_matchmaking_level);
		configuration->hopper_skill_level = PIN(configuration->hopper_skill_level, 0, k_maximum_matchmaking_level);
	}
	else
	{
		configuration->rated_playlist_index = NONE;
		configuration->rating_points = NONE;
		configuration->hopper_skill_level = NONE;
		configuration->adjusted_skill_level = NONE;
	}

	// Invalid access levels fall back to zero. The match decides which teams are available.
	configuration->handicap = PIN(configuration->handicap, 0, k_maximum_handicap);
	if (PIN(configuration->playlist_access_level, 0, k_maximum_access_level) != configuration->playlist_access_level)
	{
		configuration->playlist_access_level = 0;
	}

	if (game_has_teams() && configuration->team_index != NONE && !(g_multiplayer_match_state->selectable_teams & (1 << configuration->team_index)))
	{
		configuration->team_index = NONE;
	}
}

// Writes the appearance value for a tag function's string ID. A player_index of NONE gives 0 and returns false.
// Otherwise the lookup skips the identifier check and returns true, even for an unknown name, which gives 0.
// @retail 0x14cca0
bool player_get_function_value(long player_index, long name, real *value)
{
	real result = 0.0f;
	bool has_player = false;

	if (player_index != NONE)
	{
		s_player_appearance_slot *player = player_appearance_slot_get(player_index);

		has_player = player_appearance_get_function_value(name, &player->appearance, &result);
	}

	*value = result;
	return has_player;
}

// Writes the requested appearance value and always returns true.
// The foreground index is divided by 64 and the background index by 32.
// Flag bit 0 gives 0 when set and 1 when clear. Bits 1 and 2 give 1 when set and -1 when clear.
// _hud_function_appearance_one gives 1. Unknown names give 0.
// @retail 0x14ccf0
PRIVATE bool player_appearance_get_function_value(long name, s_player_appearance const *appearance, real *value)
{
	real result = 0.0f;

	switch (name)
	{
	case _hud_function_appearance_one:
		result = 1.0f;
		break;
	case _hud_function_emblem_foreground:
		result = (real)appearance->emblem_foreground * k_emblem_foreground_scale;
		break;
	case _hud_function_emblem_background:
		result = (real)appearance->emblem_background * k_emblem_background_scale;
		break;
	case _hud_function_appearance_bit_0_clear:
		if (!(appearance->emblem_flags & k_emblem_flag_0))
		{
			result = 1.0f;
		}
		break;
	case _hud_function_appearance_bit_1_sign:
		result = (appearance->emblem_flags & k_emblem_flag_1) ? 1.0f : -1.0f;
		break;
	case _hud_function_appearance_bit_2_sign:
		result = (appearance->emblem_flags & k_emblem_flag_2) ? 1.0f : -1.0f;
		break;
	}

	*value = result;
	return true;
}

// Converts seconds to whole ticks using the floating-point unit's rounding mode.
static inline long game_seconds_to_ticks_round(real seconds)
{
	real ticks = g_game_time_globals->ticks_per_second * seconds;
	long result;

	__asm
	{
		fld ticks
		fistp result
	}
	return result;
}

// Starts the three-second cooperative respawn countdown unless a request is already pending.
// A new request restores the usual respawn checks.
// @retail 0x14cd80
void players_start_countdown(void)
{
	s_players_globals *globals = (s_players_globals *)g_local_player_assignments;

	if (!globals->is_respawn_pending)
	{
		globals->is_respawn_pending = true;
		globals->bypass_respawn_checks = false;
		globals->respawn_delay_ticks = game_seconds_to_ticks_round(k_coop_respawn_seconds);
	}
}

/* Limits of an action and the flags in s_player_action::flags. Bits 0 to 3 belong to the use button,
   bits 4 to 7 to the weapon switch button. */
enum
{
	k_interaction_kind_count = _interaction_flip_vehicle + 1,
	k_zoom_level_count = 4,
	k_unused_confirm_bits = 0xfe,
	_interaction_switch_pressed_bit = 6,
	_interaction_switch_released_bit = 7,
	k_use_pressed = 1 << _interaction_use_pressed_bit,
	k_use_held = 1 << _interaction_use_held_bit,
	k_use_pressed_or_held = k_use_pressed | k_use_held,
	k_switch_held = 1 << _interaction_switch_held_bit,
	k_switch_released = 1 << _interaction_switch_released_bit,
	k_use_flags = 0xf,
	k_switch_flags = 0xf0
};

/* Buttons of s_player_action::buttons. Holding one of k_latched_buttons counts as a single press. */
enum
{
	k_grenade_button = 1 << _input_throw_grenade_bit,
	k_fire_button = 1 << _input_fire_bit,
	k_equipment_button = 1 << _input_equipment_bit,
	k_melee_button = 1 << _input_melee_bit,
	k_lean_left_button = 1 << _input_lean_left_bit,
	k_lean_right_button = 1 << _input_lean_right_bit,
	k_drop_unstowable_weapon_buttons = (1 << _input_primary_fire_held_bit) | k_grenade_button,
	k_latched_buttons = (1 << _input_light_bit) | k_equipment_button | k_melee_button | k_fire_button |
		(1 << _input_main_switch_bit) | (1 << _input_offhand_switch_bit) | k_grenade_button | k_unit_reload_button
};

#define k_melee_lunge_distance 0.9f
#define k_lunge_cooldown_seconds 1.1f
#define k_tracking_memory_seconds 5.0f
#define k_seat_exit_delay_seconds 1.0f

// Clears the interaction kind, seat or weapon flags, and object index together.
static inline void player_action_target_reference_clear(s_player_action_target_reference *reference)
{
	memset(reference, 0, sizeof(s_player_action_target_reference));
}

// Clears the melee target along with the interaction. Initialization sets both indices to NONE afterward.
static inline void player_action_target_clear(s_player_action_target *target)
{
	memset(target, 0, sizeof(s_player_action_target));
	player_action_target_reference_clear(&target->reference);
}

// Removes both aim scores and the requirement for a target.
static inline void player_targeting_weights_clear(s_player_targeting_weights *weights)
{
	weights->flags = 0;
	weights->primary_score = 0.0f;
	weights->secondary_score = 0.0f;
}

// Clears an action: no input, no target, no change of weapons or grenades, and no zoom.
// @retail 0x14d040
void player_action_initialize(s_player_action *action)
{
	memset(action, 0, sizeof(s_player_action));
	action->weapon_set_identifier = NONE;
	action->weapon_index = NONE;
	action->secondary_weapon_index = NONE;
	action->next_grenade_index = NONE;
	action->desired_zoom_level = NONE;
	player_targeting_weights_clear(&action->targeting_weights);
	action->target_object_index = NONE;
	action->target_marker_index = NONE;
	action->aimed_player_index = NONE;
	s_player_action_target *target = &action->target;
	player_action_target_clear(target);
	target->reference.index = NONE;
	target->melee_target_index = NONE;
}

// Returns true if the action passes the checks on input ranges, slot numbers and target references.
// Both weapon pressures must be finite, but only the main pressure must be between 0 and 1.
// A nonzero targeting score or weight flag bit 0 needs a target.
// @retail 0x14d0a0
bool player_action_input_has_valid_values(s_player_action const *action)
{
	if (!action)
	{
		return false;
	}

	// Reject nonfinite input. Of the two weapon pressures, only the main one gets a range check.
	if (!real_value_is_finite(action->facing_pitch) || !real_value_is_finite(action->facing_yaw) ||
		!real_value_is_finite(action->main_weapon_pressure) || !real_value_is_finite(action->offhand_weapon_pressure))
	{
		return false;
	}

	if (!(action->main_weapon_pressure >= 0.0f && action->main_weapon_pressure <= 1.0f))
	{
		return false;
	}

	if (!real_value_is_finite(action->throttle_i) || !real_value_is_finite(action->throttle_j))
	{
		return false;
	}

	if (!(action->throttle_i >= -1.0f && action->throttle_i <= 1.0f &&
		action->throttle_j >= -1.0f && action->throttle_j <= 1.0f))
	{
		return false;
	}

	// The two hands cannot request the same weapon slot.
	if (action->weapon_index != NONE && (action->weapon_index < 0 || action->weapon_index >= k_unit_weapon_slot_count))
	{
		return false;
	}
	if (action->secondary_weapon_index != NONE && (action->secondary_weapon_index < 0 || action->secondary_weapon_index >= k_unit_weapon_slot_count))
	{
		return false;
	}
	if (action->weapon_index != NONE && action->weapon_index == action->secondary_weapon_index)
	{
		return false;
	}
	if (action->next_grenade_index != NONE && (action->next_grenade_index < 0 || action->next_grenade_index >= k_unit_grenade_type_count))
	{
		return false;
	}
	if (action->desired_zoom_level != NONE && (action->desired_zoom_level < 0 || action->desired_zoom_level >= k_zoom_level_count))
	{
		return false;
	}
	if (action->confirm_flags & k_unused_confirm_bits)
	{
		return false;
	}

	// A nonzero score or the target flag requires an aim object. Both scores must be in range.
	bool scores_in_range = action->targeting_weights.primary_score >= 0.0f && action->targeting_weights.primary_score <= 1.0f &&
		action->targeting_weights.secondary_score >= 0.0f && action->targeting_weights.secondary_score <= 1.0f;

	bool needs_target = action->targeting_weights.primary_score != 0.0f ||
		action->targeting_weights.secondary_score != 0.0f || (action->targeting_weights.flags & k_aim_requires_target);

	if (needs_target)
	{
		if (!scores_in_range || action->target_object_index == NONE)
		{
			return false;
		}
	}
	else if (!scores_in_range)
	{
		return false;
	}

	// The interaction target is independent of the aim target.
	s_player_action_target const *target = &action->target;
	if (!target)
		return false;
	// The low half of type is reference.kind. Reading it directly narrows the original 32-bit load.
	short kind = (short)target->reference.type;
	if (kind < 0 || kind >= k_interaction_kind_count)
		return false;
	if (kind != _interaction_none && target->reference.index == NONE)
		return false;
	return true;
}

// Requests a connection flag update in a match. Only the distributed host marks
// a locally owned simulation slot, and only a changed flag goes into the update.
// Here and below, casting a player index to short leaves the slot.
static inline void player_connection_changed(long player_index)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		long player_entity_index = g_multiplayer_match_state->player_entity_indices[(short)player_index];

		if (player_entity_index != NONE)
		{
			simulation_entity_mark_changed(player_entity_index, k_player_update_connected_flag);
		}
	}
}

// Updates each remaining player's connection flag from the readiness of the player's machine.
// Distributed clients leave this to the host. Each change requests a simulation update.
// Only a new connection calls on_player_ready.
// @retail 0x14d2a0
void players_update_connections(void)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_record_pool_iterator iterator;
		s_player_datum *player;

		iterator.data = g_player_records;
		iterator.index = NONE;
		while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != NULL)
		{
			if (player->connection.has_left)
			{
				continue;
			}

			bool connected = simulation_machine_is_ready(&player->machine_address);

			if (TEST_FLAG(player->flags_word, (long)_player_connected_bit) != connected)
			{
				SET_FLAG(player->flags_word, (long)_player_connected_bit, connected);
				if (connected)
				{
					c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
					if (engine)
					{
						engine->on_player_ready(iterator.datum_index);
					}
				}
				player_connection_changed(iterator.datum_index);
			}
		}
	}
}

// Returns the first local user slot with a player, or NONE.
// @retail 0x14dde0
long first_user_with_a_player(void)
{
	s_local_player_assignments *globals = g_local_player_assignments;
	long result = NONE;

	for (long i = 0; i < k_local_player_limit; i++)
	{
		if (globals->players_by_user[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* Returns the next local user slot with a player, or NONE after the last.
   Kept out of line to match the original's code. The inline copy is local_player_next_inline in globals.h. */
__declspec(noinline) long next_user_with_a_player(long user_index);

// Returns the next local user slot with a player, starting at the first for NONE, or NONE after the last.
// @retail 0x14de10
long next_user_with_a_player(long user_index)
{
	long result = NONE;

	if (user_index == NONE)
	{
		user_index = 0;
	}
	else
	{
		user_index++;
	}

	for (long i = user_index; i < k_local_player_limit; i++)
	{
		if (g_local_player_assignments->players_by_user[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

// Returns the full player index without checking the slot's bounds or occupancy. NONE stays NONE.
// The high half is the salt that identifies the current occupant of the slot.
// @retail 0x14de50
long player_index_from_absolute_index(long slot_index)
{
	return data_datum_index(g_player_records, slot_index);
}

// Returns the player that controls a unit, or NONE if there is none or the object is not a unit.
// @retail 0x14de90
long unit_get_player_index(long unit_index)
{
	s_unit_record *unit = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);

	long player_index = NONE;

	if (unit)
	{
		player_index = unit->controlling_player;
	}
	return player_index;
}

// The vitality flag of a depleted shield. s_object_common_datum names only the bit before it, body_depleted.
struct s_unit_flags_view
{
	byte before_flags[offsetof(s_object_common_datum, vitality_flags_word)];
	word : 3;
	word shield_depleted : 1;
};

// Returns the object's record without testing the salt of its index.
static inline s_object_common_datum *object_get_unchecked(long object_index)
{
	return OBJECT_DATUM_AT(object_index);
}

// Returns true if a player unit has a depleted shield and writes the index of the first such unit.
// A depleted shield holds back a checkpoint. A false result leaves unit_index untouched.
// @retail 0x14deb0
bool __stdcall players_find_shield_depleted_unit(long *unit_index)
{
	s_record_pool_iterator iterator;
	s_player_datum *player;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->unit_index != NONE &&
			TEST_FIELD_BIT(((s_unit_flags_view *)object_get_unchecked(player->unit_index))->shield_depleted))
		{
			*unit_index = player->unit_index;
			return true;
		}
	}
	return false;
}

// The checkpoint test reads a unit through one pointer, whether it is a biped or a vehicle, so this view has
// the fields of both at the offsets of the full records. The outside flag is common to every kind of object.
struct s_unit_vehicle_view
{
	byte before_flags[offsetof(s_object_common_datum, object_flags)];
	struct
	{
		dword : 18;
		dword is_outside_bsp : 1;
	} flags;
	byte before_parent[offsetof(s_object_common_datum, parent_index) - offsetof(s_object_common_datum, object_flags) -
		sizeof(dword)];
	long parent_index;
	byte before_type[offsetof(s_object_common_datum, object_type) - offsetof(s_object_common_datum, parent_index) -
		sizeof(long)];
	byte object_type;
	byte before_biped_flags[offsetof(s_biped_record, biped_flags_low) - offsetof(s_object_common_datum, object_type) -
		sizeof(byte)];
	byte biped_flags;
	byte before_airborne_ticks[offsetof(s_vehicle_record, airborne_ticks) - offsetof(s_biped_record, biped_flags_low) -
		sizeof(byte)];
	byte airborne_ticks;
};
CHECK_OFFSET(s_unit_vehicle_view, biped_flags, offsetof(s_biped_record, biped_flags_low));
CHECK_OFFSET(s_unit_vehicle_view, airborne_ticks, offsetof(s_vehicle_record, airborne_ticks));

// A flag of the vehicle tag that s_vehicle_tag_definition leaves unnamed: a fall in this vehicle can hurt its riders.
struct s_vehicle_definition_view
{
	byte before_flags[offsetof(s_vehicle_tag_definition, flags)];
	struct
	{
		dword : 6;
		dword can_damage_falling_riders : 1;
	} flags;
};

/* Returns the player's unit record for the checkpoint test.
   Written this way to match the original's code, which reads the unit index twice. */
static inline s_unit_vehicle_view *player_unit_object(s_player_datum *player)
{
	return (s_unit_vehicle_view *)object_get_unchecked(player->unit_index);
}

// Returns true and writes the first player unit that is airborne or whose root is outside the loaded BSP.
// Inside the BSP, a rider blocks a checkpoint only in an airborne vehicle that allows rider fall damage.
// In that case unit_index receives the rider's parent index. A false result leaves unit_index untouched.
// @retail 0x14df40
bool __stdcall players_find_ungrounded_unit(long *unit_index)
{
	s_data_datum_iterator iterator;

	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (data_datum_iterator_next_inlined(&iterator))
	{
		s_player_datum *player = (s_player_datum *)iterator.datum;

		if (player->unit_index == NONE)
		{
			continue;
		}

		s_unit_vehicle_view *unit_object = player_unit_object(player);
		long current = player->unit_index;
		long root_index = NONE;
		while (current != NONE)
		{
			root_index = current;
			current = object_get_unchecked(root_index)->parent_index;
		}

		if (TEST_FIELD_BIT(((s_unit_vehicle_view *)object_get_unchecked(root_index))->flags.is_outside_bsp))
		{
			*unit_index = player->unit_index;
			return true;
		}

		if (unit_object->parent_index == NONE)
		{
			if (unit_object->object_type == _object_kind_biped)
			{
				// The airborne flag blocks a checkpoint even during the delay before biped_is_airborne returns true.
				if (biped_is_airborne(player->unit_index) || (unit_object->biped_flags & k_biped_airborne_flag))
				{
					*unit_index = player->unit_index;
					return true;
				}
			}
			else if (unit_object->object_type == _object_kind_vehicle && unit_object->airborne_ticks > 0)
			{
				*unit_index = player->unit_index;
				return true;
			}
		}
		else
		{
			// The pragmas keep the parent and vehicle lookups out of line here.
#pragma inline_depth(0)
			s_vehicle_record *vehicle = (s_vehicle_record *)object_try_get(
				object_get_controlling_parent(unit_object->parent_index), k_object_vehicle_flag);
#pragma inline_depth()

			if (vehicle &&
				TEST_FIELD_BIT(((s_vehicle_definition_view *)g_tag_instances[vehicle->definition_index & k_tag_index_mask].bytes)->flags.can_damage_falling_riders) &&
				vehicle->airborne_ticks > 0)
			{
				*unit_index = unit_object->parent_index;
				return true;
			}
		}
	}
	return false;
}

// Sends the flash to the local camera, if the player has one.
static inline void player_request_screen_flash(short user_index, s_screen_flash_request *request)
{
	long index = user_index;

	if (index != NONE)
	{
		camera_effects_request_flash(request, &g_camera_effects_globals->slots[index], 1.0f);
	}
}

// Requests a two-second screen flash for a local player who picks up a shield overcharge.
// The settings here and in the camouflage flash are static variables, as in the original.
// Those without a value are zero, which selects _transition_curve_linear for the curve.
// @retail 0x14ea20
void player_request_shield_overcharge_flash(long player_index)
{
	if (player_index != NONE)
	{
		s_player_datum *player = player_get(player_index);

		if (player->user_index != NONE)
		{
			static short type = _screen_flash_invert;
			static real duration = k_pickup_flash_seconds;
			static short curve;
			static real amount = 1.0f;
			static real alpha;
			static real red = k_shield_flash_channel;
			static real green;
			static real blue = k_shield_flash_channel;
			s_screen_flash_request request = { 0 };

			request.duration = duration;
			request.curve = curve;
			request.amount = amount;
			request.color.alpha = alpha;
			request.color.rgb.i = red;
			request.color.rgb.j = green;
			request.type = type;
			request.priority = k_pickup_flash_priority;
			request.color.rgb.k = blue;
			player_request_screen_flash(player->user_index, &request);
		}
	}
}

// Requests a two-second screen flash for a local player who picks up camouflage.
// @retail 0x14eb10
void player_request_camouflage_flash(long player_index)
{
	if (player_index != NONE)
	{
		s_player_datum *player = player_get(player_index);

		if (player->user_index != NONE)
		{
			static short type = _screen_flash_subtract;
			static real duration = k_pickup_flash_seconds;
			static short curve;
			static real amount = 1.0f;
			static real alpha;
			static real red = k_camouflage_flash_channel;
			static real green = k_camouflage_flash_channel;
			static real blue;
			s_screen_flash_request request = { 0 };

			request.duration = duration;
			request.curve = curve;
			request.amount = amount;
			request.color.alpha = alpha;
			request.color.rgb.i = red;
			request.color.rgb.j = green;
			request.type = type;
			request.priority = k_pickup_flash_priority;
			request.color.rgb.k = blue;
			player_request_screen_flash(player->user_index, &request);
		}
	}
}

// Requests a two-second screen flash at half strength for a local player whose health a pickup restores.
// @retail 0x14ec00
void player_request_healing_flash(long player_index)
{
	if (player_index != NONE)
	{
		s_player_datum *player = player_get(player_index);

		if (player->user_index != NONE)
		{
			s_screen_flash_request request = { 0 };

			request.duration = k_pickup_flash_seconds;
			request.curve = _transition_curve_square_root;
			request.amount = 0.5f;
			request.color.alpha = 1.0f;
			request.type = _screen_flash_tint;
			request.priority = k_pickup_flash_priority;
			request.color.rgb.i = k_healing_flash_gray;
			request.color.rgb.j = k_healing_flash_gray;
			request.color.rgb.k = k_healing_flash_gray;
			player_request_screen_flash(player->user_index, &request);
		}
	}
}

// Returns whether any player unit has reached full camouflage.
// @retail 0x14ece0
bool players_any_is_fully_camouflaged(void)
{
	s_record_pool_iterator iterator;
	s_player_datum *player;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->unit_index != NONE && UNIT_RECORD_AT(player->unit_index)->camouflage_strength == 1.0f)
		{
			return true;
		}
	}
	return false;
}

// Returns whether the flashlight on any player unit has reached full brightness.
// @retail 0x14ed80
bool players_any_flashlight_is_at_full_brightness(void)
{
	s_record_pool_iterator iterator;
	s_player_datum *player;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->unit_index != NONE && UNIT_RECORD_AT(player->unit_index)->flashlight_brightness == 1.0f)
		{
			return true;
		}
	}
	return false;
}

/* Gets the unit tag and model variant for the player's chosen appearance. Clamps the model index and in a match
   replaces the two campaign models with their multiplayer versions. An invalid final index gives NONE for both
   outputs. Either output may be omitted. */
// @retail 0x14f040
void player_get_representation(long player_index, long *unit_tag_index, long *model_variant)
{
	long index;
	s_player_datum *player = player_get(player_index);
	long tag_index = NONE;
	long variant = NONE;

	if (player->settings.representation_index < 0)
	{
		index = 0;
	}
	else
	{
		index = player->settings.representation_index;
		if (index > g_globals_tag->player_representation_count - 1)
		{
			index = g_globals_tag->player_representation_count - 1;
		}
	}

	if (g_current_game->game_mode == _game_mode_multiplayer)
	{
		if (index == _campaign_representation_standard_hud)
		{
			index = _multiplayer_representation_standard_hud;
		}
		else if (index == _campaign_representation_alternate_hud)
		{
			index = _multiplayer_representation_alternate_hud;
		}
	}

	if (index >= 0 && index < g_globals_tag->player_representation_count)
	{
		s_player_representation *representation = &g_globals_tag->player_representations[index];

		tag_index = representation->spawn_tag_index;
		variant = representation->model_variant;
	}

	if (unit_tag_index)
	{
		*unit_tag_index = tag_index;
	}
	if (model_variant)
	{
		*model_variant = variant;
	}
}

/* Assigns a free local user slot after releasing the old one, or releases the current slot for NONE.
   The slot's controls and first-person view follow the player's unit. */
// @retail 0x14f190
void __stdcall player_set_local_user(long player_index, long user_index)
{
	s_player_datum *player = player_get(player_index);

	if (player->user_index != user_index)
	{
		if (user_index == NONE)
		{
			player_control_set_unit(player->user_index, NONE);
			first_person_user_set_unit(NONE, player->user_index, NONE);
			g_local_player_assignments->players_by_user[player->user_index] = NONE;
			g_local_player_assignments->user_count--;
			player->user_index = NONE;
		}
		else
		{
			player_set_local_user(player_index, NONE);
			player->user_index = (short)user_index;
			g_local_player_assignments->players_by_user[user_index] = player_index;
			g_local_player_assignments->user_count++;
			player_control_set_unit(player->user_index, player->unit_index);

			long representation_index = player->settings.representation_index;

			// A match has its own versions of the two campaign models.
			if (g_current_game->game_mode == _game_mode_multiplayer)
			{
				if (representation_index == _campaign_representation_standard_hud)
				{
					representation_index = _multiplayer_representation_standard_hud;
				}
				else if (representation_index == _campaign_representation_alternate_hud)
				{
					representation_index = _multiplayer_representation_alternate_hud;
				}
			}
			first_person_user_set_unit(player->unit_index, player->user_index, representation_index);
		}
	}
}

// Assigns a free local controller or releases it for NONE and updates the controller map and count.
// @retail 0x14f270
void __stdcall player_update_controller_binding(long player_index, long controller_index)
{
	s_player_datum *player = player_get(player_index);

	if (player->controller_index != controller_index)
	{
		if (controller_index == NONE)
		{
			((s_players_globals *)g_local_player_assignments)->controller_player_indices[player->controller_index] = NONE;
			g_local_player_assignments->bound_gamepad_count--;
			player->controller_index = NONE;
		}
		else
		{
			player_update_controller_binding(player_index, NONE);
			player->controller_index = controller_index;
			((s_players_globals *)g_local_player_assignments)->controller_player_indices[controller_index] = player_index;
			g_local_player_assignments->bound_gamepad_count++;
		}
	}
}

long player_choose_spawn_location(long player_index, long tag_index, bool deterministic, bool preserve_counter);

// Returns the full player globals for this map, including the unit held for respawn.
// The local assignments occupy the start of this record.
static inline s_players_globals *players_get_globals()
{
	return (s_players_globals *)g_local_player_assignments;
}

/* Restores a living campaign unit or spawns the player at a starting location with a reserved or new unit.
   Multiplayer supplies equipment. Elsewhere a new unit can use a saved loadout or starting profile.
   Success sets the spawn protection timer to one second. Distributed clients can return true without creating a unit.
   The PC version also places a third or fourth campaign player beside a teammate (campaign_players.h). */
// @retail 0x14f2e0
bool __stdcall player_spawn_unit(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	PORT_ONLY(bool starts_beside_teammate = campaign_first_unit_was_kept(player_index);)
	bool result = false;
	long unit_index;

	// In the campaign a unit kept from before comes back first. The game marks a dead one for deletion.
	// A living one becomes active and visible again. Its attached lights are linked anew only if its root is in a
	// cluster.
	if (g_current_game->game_mode == _game_mode_campaign_level)
	{
		unit_index = player->kept_unit_index;
		player->kept_unit_index = NONE;
		if (unit_index != NONE)
		{
			if (TEST_FIELD_BIT(object_get_unchecked(unit_index)->body_depleted))
			{
				object_request_deletion(unit_index);
			}
			else
			{
				object_make_active(unit_index);
				s_object_common_datum *unit = object_get_unchecked(unit_index);
				if ((byte)unit->object_flags & k_object_hidden_flag)
				{
					unit->object_flags &= ~(long)k_object_hidden_flag;
					if (object_root_is_in_clusters(unit_index))
					{
						object_relink_attached_lights(unit_index, 0, k_add_attached_lights, 0, false);
					}
					object_refresh_cluster_record(unit_index);
				}
				player_set_unit(player_index, unit_index);
				result = true;
			}
		}
	}

	// Distributed clients rely on the host for the unit. Other machines need a unit tag and a start.
	if (!result)
	{
		if (g_current_game->simulation_mode == _simulation_distributed_client)
		{
			result = true;
		}
		else
		{
			long tag_index = NONE;
			long model_variant = NONE;

			player_get_representation(player_index, &tag_index, &model_variant);
			short location_index = (short)player_choose_spawn_location(player_index, tag_index, true, false);
			// Campaign levels are made for two players. If no starting location is available,
			// the port can use the first location and move a new player beside a teammate.
			PORT_ONLY(starts_beside_teammate |= campaign_share_starting_place(player_index, &location_index);)
			if (location_index != NONE && tag_index != NONE)
			{
				s_players_globals *globals = players_get_globals();
				bool reused = false;

				// Reuse the reserved unit even if the move requests deletion. It keeps its gear outside multiplayer.
				if (globals->reserved_unit_index != NONE && object_try_get(globals->reserved_unit_index, k_object_unit_mask))
				{
					s_loaded_scenario *scenario = g_scenario;
					// A starting location begins with the position and yaw of a s_marker_position_angle.
					s_marker_position_angle const *location = (s_marker_position_angle const *)&scenario->starting_locations[location_index];
					point3f position;
					real facing;
					vector3f forward;

					marker_record_get_position_and_angle(location, &position, &facing);
					forward.i = (real)cos(facing);
					forward.j = (real)sin(facing);
					forward.k = 0.0f;
					object_set_position_and_axes(players_get_globals()->reserved_unit_index, &position, &forward, g_real_math_up3d, NULL, false);
					globals = players_get_globals();
					object_hide_or_show(globals->reserved_unit_index, false);
					object_make_active(globals->reserved_unit_index);
					unit_index = players_get_globals()->reserved_unit_index;
					players_get_globals()->reserved_unit_index = NONE;
					reused = true;
				}
				else
				{
					s_loaded_scenario *scenario = g_scenario;
					s_marker_position_angle const *location = (s_marker_position_angle const *)&scenario->starting_locations[location_index];

					// A new unit takes its model and emblem from the player, and player colors when enabled.
					s_object_placement_data creation;
					real facing;
					color3f colors[k_appearance_color_count];

					object_placement_set_defaults(&creation, tag_index, NONE, NULL);
					creation.model_variant_override = model_variant;
					marker_record_get_position_and_angle(location, &creation.position, &facing);
					creation.forward.i = (real)cos(facing);
					creation.forward.j = (real)sin(facing);
					creation.forward.k = 0.0f;
					creation.up = *g_real_math_up3d;
					creation.player_index = player_index;
					creation.team = player->team;
					creation.emblem_settings = player->emblem.bits;
					if (game_engine_get_player_colors(&((s_player_appearance_slot const *)player)->appearance,
						player->team, colors))
					{
						creation.tint_mask |= (long)k_all_appearance_colors;
						memcpy(creation.tint_colors, colors, sizeof(colors));
					}
					unit_index = object_new_from_placement(&creation);
				}

				// Assign the unit and notify the simulation before choosing equipment.
				if (unit_index != NONE)
				{
					player_set_unit(player_index, unit_index);
					simulation_object_create_entities(unit_index);
					simulation_object_mark_changed(unit_index, k_unit_control_flag);
					if (g_current_game->game_mode == _game_mode_multiplayer)
					{
						game_engine_give_starting_equipment(unit_index);
					}
					else if (!reused)
					{
						s_loaded_scenario *scenario = g_scenario;
						bool respawning = !TEST_FIELD_BIT(player->is_initial_spawn);
						long profile_index = respawning ? _respawn_profile : _initial_profile;
						bool loaded = false;

						// A level with one starting profile also uses it for respawns.
						// Only the first spawn can inherit a saved loadout.
						if (profile_index > scenario->starting_profile_count - 1)
						{
							profile_index = scenario->starting_profile_count - 1;
						}
						if (!respawning && (scenario->flags & k_use_saved_loadout))
						{
							s_player_loadout *loadout = player_get_saved_loadout(player_index);
							if (loadout)
							{
								loaded = unit_apply_loadout(loadout, unit_index);
							}
						}
						if (!loaded && profile_index >= 0 && profile_index < scenario->starting_profile_count)
						{
							unit_apply_starting_profile(unit_index, (short)profile_index, true, respawning);
						}
					}
					result = true;
				}
			}
		}
	}

	// Without a place beside a teammate the unit is kept for a later try.
	PORT_ONLY(result = result && campaign_finish_spawn(player_index, starts_beside_teammate);)
	if (result)
	{
		// Set the spawn protection timer to one second. Clear the effect timers,
		// the boot request flags and the sprint counters from the last life.
		memset(&player->effect_timers, 0, sizeof(player->effect_timers));
		player->has_requested_boot = false;
		player->can_request_boot = false;
		player->sprint_ticks = 0;
		player->sprint_rest_ticks = 0;
		if (player->user_index != NONE)
		{
			motion_sensor_reset(player->user_index);
		}
		player->spawn_protection_ticks = g_game_time_globals->ticks_per_second;
		if (player->user_index != NONE)
		{
			camera_effects_clear_flash(player->user_index);
		}
		if (player->user_index != NONE)
		{
			camera_observer_reset(&g_camera_observer_cameras[player->user_index]);
		}
		players_update_dead_flags();
		player->is_initial_spawn = false;
	}

	return result;
}

/* Sets the address of this machine and its index in the machine list, or clears both for NULL.
   The last valid entry with the address gives the index, which stays NONE without a match.
   A change releases all users and controllers, then reassigns them to the players on this machine. */
// @retail 0x14c880
void players_set_local_machine(s_machine_address const *machine_address)
{
	bool has_local_address = machine_address != NULL;
	long machine_index = NONE;

	if (machine_address != NULL)
	{
		s_players_globals *globals = (s_players_globals *)g_local_player_assignments;

		/* The loop repeats the bound check to match the original's code. */
		{
			long i = 0;
			if (i < k_player_machine_count)
			{
				do
				{
					if (TEST_FLAG(globals->machine_valid_mask, i) &&
						memcmp(machine_address, &globals->machine_addresses[i], sizeof(s_machine_address)) == 0)
					{
						machine_index = i;
					}
					i++;
				} while (i < k_player_machine_count);
			}
		}
	}

	s_players_globals *globals = (s_players_globals *)g_local_player_assignments;

	if (has_local_address != globals->local_machine_valid ||
		has_local_address && memcmp(machine_address, &globals->local_machine_address, sizeof(s_machine_address)) != 0 ||
		machine_index != globals->local_machine_index)
	{
		s_record_pool_iterator iterator;
		s_player_datum *player;

		// Release the old bindings before any player can claim a local slot.
		iterator.data = g_player_records;
		iterator.index = NONE;
		while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != NULL)
		{
			player_set_local_user(iterator.datum_index, NONE);
			player_update_controller_binding(iterator.datum_index, NONE);
		}

		globals = (s_players_globals *)g_local_player_assignments;
		globals->local_machine_valid = has_local_address;
		globals->local_machine_index = machine_index;
		if (has_local_address)
		{
			globals->local_machine_address = *machine_address;
		}
		else
		{
			memset(&globals->local_machine_address, 0, sizeof(s_machine_address));
		}

		// Only players on the new local machine regain their user and controller.
		if (globals->local_machine_index != NONE)
		{
			iterator.data = g_player_records;
			iterator.index = NONE;
			while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != NULL)
			{
				if (player->machine_index == ((s_players_globals *)g_local_player_assignments)->local_machine_index)
				{
					player_set_local_user(iterator.datum_index, player->machine_user_index);
					player_update_controller_binding(iterator.datum_index, player->machine_controller_index);
				}
			}
		}
	}
}

// Reduces a held button in k_latched_buttons to a single press by comparing the action with the last tick.
// Sets the press and release flags for use and weapon switch. A consumed button loses its interaction flags
// through the next check that finds it up, so consuming a switch release can suppress the next press.
// @retail 0x14f6f0
void player_action_update_latches(long player_index, s_player_action *action)
{
	s_player_datum *player = player_get(player_index);
	dword buttons = action->buttons;
	bool use_was_down;
	bool use_down;
	bool switch_was_down;
	bool switch_down;

	action->buttons = buttons & ~player->latched_buttons;
	player->latched_buttons = buttons & k_latched_buttons;
	use_down = TEST_FLAG(action->flags, (long)_interaction_use_down_bit);
	switch_down = TEST_FLAG(action->flags, (long)_interaction_switch_down_bit);
	use_was_down = TEST_FLAG(player->latched_flags, (long)_interaction_use_down_bit);
	switch_was_down = TEST_FLAG(player->latched_flags, (long)_interaction_switch_down_bit);

	SET_FLAG(action->flags, (long)_interaction_use_pressed_bit, use_down && !use_was_down);
	SET_FLAG(action->flags, (long)_interaction_use_released_bit, !use_down && use_was_down);
	SET_FLAG(player->latched_flags, (long)_interaction_use_down_bit, use_down);
	SET_FLAG(action->flags, (long)_interaction_switch_pressed_bit, switch_down && !switch_was_down);
	SET_FLAG(action->flags, (long)_interaction_switch_released_bit, !switch_down && switch_was_down);
	SET_FLAG(player->latched_flags, (long)_interaction_switch_down_bit, switch_down);
	if (TEST_FLAG(player->flags_word, (long)_player_use_consumed_bit))
	{
		action->flags &= ~(long)k_use_flags;
		SET_FLAG(player->flags_word, (long)_player_use_consumed_bit, use_down);
	}
	if (TEST_FLAG(player->flags_word, (long)_player_switch_consumed_bit))
	{
		action->flags &= ~(long)k_switch_flags;
		SET_FLAG(player->flags_word, (long)_player_switch_consumed_bit, switch_down);
	}
}

void game_engine_on_local_player_spawned(long user_index);

/* Moves a player to another unit or detaches the player for NONE and updates local controls and the
   first-person view. In a match the new unit starts with the player's maximum shield.
   Each unit is looked up twice to match the original's code. */
// @retail 0x14cad0
void player_set_unit(long player_index, long unit_index)
{
	s_player_datum *player = player_get(player_index);
	s_unit_record *unit;
	if (player->unit_index != unit_index)
	{
		// Detach the previous unit before its controls can be reassigned.
		if (player->unit_index != NONE)
		{
			unit = (s_unit_record *)object_get_unchecked(player->unit_index);
			if (player->user_index != NONE)
			{
				player_control_set_unit(player->user_index, NONE);
				first_person_user_set_unit(NONE, player->user_index, NONE);
			}
			unit->controlling_player = NONE;
			unit->previous_player_index = player_index;
			s_object_common_datum *object = object_get_unchecked(player->unit_index);
			if (object->replication_entity_index != NONE)
			{
				simulation_entity_mark_changed(object->replication_entity_index, k_unit_control_flag);
			}
			unit_set_active(player->unit_index, false);
			player->unit_index = NONE;
		}
		if (player->user_index != NONE)
		{
			new_hud_clear_drawn_status(player->user_index);
		}
		player->latched_buttons = 0;
		player->latched_flags = 0;
		player->sprint_ticks = 0;
		player->sprint_rest_ticks = 0;

		// Link the new unit and update its simulation entity and local controls as applicable.
		if (unit_index != NONE)
		{
			unit = (s_unit_record *)object_get_unchecked(unit_index);
			unit->controlling_player = player_index;
			unit->previous_player_index = NONE;
			s_object_common_datum *object = object_get_unchecked(unit_index);
			if (object->replication_entity_index != NONE)
			{
				simulation_entity_mark_changed(object->replication_entity_index, k_unit_control_flag);
			}
			unit_set_active(unit_index, true);
			player->unit_index = unit_index;
			player->previous_unit_index = NONE;
			if (player->user_index != NONE)
			{
				player_control_set_unit(player->user_index, unit_index);
				long representation = player->settings.representation_index;
				// A match has its own versions of the two campaign models.
				if (g_current_game->game_mode == _game_mode_multiplayer)
				{
					if (representation == _campaign_representation_standard_hud)
					{
						representation = _multiplayer_representation_standard_hud;
					}
					else if (representation == _campaign_representation_alternate_hud)
					{
						representation = _multiplayer_representation_alternate_hud;
					}
				}
				first_person_user_set_unit(unit_index, player->user_index, representation);
				game_engine_on_local_player_spawned(player->user_index);
			}
			if (g_game_engine_table[g_multiplayer_match_state->engine_index])
			{
				unit->shield_vitality = game_engine_get_maximum_shield(player_index, k_player_shield_limit_selector);
			}
		}
		players_update_dead_flags();
	}
}

// Removes a player: detaches the unit, user and controller and frees the slot in the pool.
// Tells the campaign AI or the match, and then every object, that the player is gone.
// @retail 0x14c540
void player_release_slot(long player_index)
{
	if (g_current_game->game_mode == _game_mode_campaign_level)
	{
		for (long i = 0; i < MAXIMUM_AI_PLAYERS; i++)
		{
			if (g_ai_player_records[i].player_index == player_index)
			{
				g_ai_player_records[i].player_index = NONE;
			}
		}
	}
	player_set_unit(player_index, NONE);
	player_set_local_user(player_index, NONE);
	player_update_controller_binding(player_index, NONE);
	PORT_ONLY(campaign_release_kept_unit(player_index);)
	record_pool_release(g_player_records, player_index);
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		long player_entity_index = g_multiplayer_match_state->player_entity_indices[(short)player_index];
		if (player_entity_index != NONE)
		{
			simulation_entity_mark_changed(player_entity_index, k_all_player_updates);
		}
		game_results_rearrange_players();
	}
	objects_notify_player_removed(player_index);
}

bool object_change_color_store(long object_index, long tint_index, point3f const *color);

// Gives an object the player's emblem, player colors when enabled or its own tints otherwise,
// and the player's team if it is a biped or vehicle.
// The player stays in the appearance view, and the casts read the other fields from the same pointer.
// @retail 0x14bfc0
void player_apply_object_appearance(long player_index, long object_index)
{
	s_player_appearance_slot *player = player_appearance_slot_get(player_index);
	s_unit_record *object = (s_unit_record *)object_get_unchecked(object_index);
	if ((1 << object->object_type) & k_object_unit_mask)
		object->team = (short)((s_player_datum *)player)->team;
	object->emblem_settings = ((s_player_datum *)player)->emblem.value;
	color3f colors[k_appearance_color_count];
	if (game_engine_get_player_colors(&player->appearance, (short)((s_player_datum *)player)->team, colors))
	{
		// The tint setter takes red, green and blue in the three coordinates of a point.
		object_change_color_store(object_index, 0, (point3f *)&colors[0]);
		object_change_color_store(object_index, 1, (point3f *)&colors[1]);
		object_change_color_store(object_index, 2, (point3f *)&colors[2]);
		object_change_color_store(object_index, 3, (point3f *)&colors[3]);
	}
	else
		object_choose_tint_colors(object_index, 0, NULL);
}

void game_engine_on_player_index_changed(long previous_index, long player_index);

// Returns the player in a slot of the pool, or NULL for an empty slot or an index out of range.
static inline s_player_datum *player_get_absolute(long slot_index)
{
	s_player_datum *result = NULL;
	s_record_pool *pool = g_player_records;
	if (slot_index != NONE && slot_index >= 0 && slot_index < pool->high_water_index)
	{
		s_player_datum *player = (s_player_datum *)(pool->data + pool->size * slot_index);
		if (player->identifier != 0)
			result = player;
	}
	return result;
}

// Swaps two distinct, valid player slots. Either may be empty. Match statistics follow the swap
// except on distributed clients. The match engine and campaign AI receive the new player indices.
// @retail 0x14c320
void players_swap_slots(long first_slot_index, long second_slot_index)
{
	// The references keep the slot arguments on the stack throughout the swap.
	long const *first_reference = &first_slot_index;
	long const *second_reference = &second_slot_index;
	s_player_datum *first_player = player_get_absolute(*first_reference);
	s_player_datum *second_player = player_get_absolute(*second_reference);
	long first_old = NONE;
	long first_new = NONE;
	long second_old = NONE;
	long second_new = NONE;
	s_player_datum first_copy;
	s_player_datum second_copy;

	// Save both occupied records and free their slots before allocating either destination.
	if (first_player)
	{
		first_old = data_datum_index(g_player_records, *first_reference);
		first_copy = *first_player;
		record_pool_release(g_player_records, first_old);
	}
	if (second_player)
	{
		second_old = data_datum_index(g_player_records, *second_reference);
		second_copy = *second_player;
		record_pool_release(g_player_records, second_old);
	}

	// Copying the player overwrites the new identifier, so each slot gets it back from the new index.
	if (first_old != NONE)
	{
		first_new = record_pool_allocate_at_index(g_player_records, *second_reference);
		s_player_datum *player = player_get(first_new);
		*player = first_copy;
		player->identifier = (short)(first_new >> k_record_pool_salt_shift);
	}
	if (second_old != NONE)
	{
		second_new = record_pool_allocate_at_index(g_player_records, *first_reference);
		s_player_datum *player = player_get(second_new);
		*player = second_copy;
		player->identifier = (short)(second_new >> k_record_pool_salt_shift);
	}

	// Move each player's score table row (statborg) except on distributed clients, then update player references.
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		game_engine_swap_player_statistics(*first_reference,
			(s_statborg_columns *)&g_multiplayer_match_state->score_view, *second_reference);
	if (first_old != NONE)
	{
		game_engine_on_player_index_changed(first_old, first_new);
		if (g_current_game->game_mode == _game_mode_campaign_level)
		{
			for (long i = 0; i < MAXIMUM_AI_PLAYERS; i++)
				if (g_ai_player_records[i].player_index == first_old)
					g_ai_player_records[i].player_index = NONE;
		}
		ai_player_add(first_new);
	}
	if (second_old != NONE)
	{
		game_engine_on_player_index_changed(second_old, second_new);
		if (g_current_game->game_mode == _game_mode_campaign_level)
		{
			for (long i = 0; i < MAXIMUM_AI_PLAYERS; i++)
				if (g_ai_player_records[i].player_index == second_old)
					g_ai_player_records[i].player_index = NONE;
		}
		ai_player_add(second_new);
	}
}

// Replaces the machine list and updates each player's machine index by matching addresses.
// The caller supplies all 16 addresses. Each set bit in valid_mask selects a machine.
// Players whose machines disappear leave the game.
// @retail 0x14c630
void players_set_machines(dword valid_mask, s_machine_address const *addresses)
{
	// Both arguments stay on the stack while the machine indices change.
	dword const *valid_reference = &valid_mask;
	s_machine_address const *const *addresses_reference = &addresses;
	s_players_globals *globals = (s_players_globals *)g_local_player_assignments;
	dword old_valid = globals->machine_valid_mask;
	s_machine_address old_addresses[k_player_machine_count];
	long remapping[k_player_machine_count];

	// Match addresses before replacing the machine list. The slot numbers may have changed.
	memcpy(old_addresses, globals->machine_addresses, sizeof(old_addresses));
	memset(remapping, NONE, sizeof(remapping));
	for (long i = 0; i < k_player_machine_count; i++)
	{
		if (TEST_FLAG(old_valid, i))
		{
			for (long j = 0; j < k_player_machine_count; j++)
			{
				if (TEST_FLAG(*valid_reference, j) &&
					memcmp(&(*addresses_reference)[j], &old_addresses[i], sizeof(s_machine_address)) == 0)
				{
					remapping[i] = j;
					break;
				}
			}
		}
	}

	// A player whose machine disappeared leaves under the old mapping.
	s_record_pool_iterator iterator;
	s_player_datum *player;
	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->machine_index != NONE && remapping[player->machine_index] == NONE)
			player_leave_game(iterator.datum_index);
	}

	// Install the new table and move each remaining player to its new machine index.
	globals = (s_players_globals *)g_local_player_assignments;
	globals->machine_valid_mask = *valid_reference;
	memcpy(globals->machine_addresses, *addresses_reference, sizeof(globals->machine_addresses));
	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->machine_index != NONE)
		{
			long new_index = remapping[player->machine_index];
			if (new_index != NONE)
				player->machine_index = (short)new_index;
		}
	}

	// Reassign local users only when this machine first gets an index. A missing address leaves the old index intact.
	if (globals->local_machine_valid)
	{
		long machine_index = NONE;
		for (long i = 0; i < k_player_machine_count; i++)
		{
			if (TEST_FLAG(*valid_reference, i) &&
				memcmp(&(*addresses_reference)[i], &globals->local_machine_address, sizeof(s_machine_address)) == 0)
			{
				machine_index = i;
				break;
			}
		}
		if (machine_index != NONE)
		{
			if (globals->local_machine_index == NONE)
				players_set_local_machine(&globals->local_machine_address);
			else
				globals->local_machine_index = machine_index;
		}
	}
}

void game_engine_kill_player_changing_team(long player_index, short new_team);
void game_engine_on_player_team_changed(long player_index, short new_team);
void game_engine_on_player_handicap_changed(short old_value, short new_value, long player_index);

// Saves the submitted settings and applies a verified copy. Both team calls receive the verified
// team, but only the kill check sees the old team in the player record.
// The unused name comparison stays to match the original's code.
static __forceinline void player_configuration_apply(long player_index, s_player_settings_block const *configuration)
{
	s_player_datum *player = player_get(player_index);
	// Taking the address of settings directly changes the caller's stack layout.
	s_player_settings_block *current = (s_player_settings_block *)((byte *)player + (long)offsetof(s_player_datum, settings));
	s_player_settings_block previous = *current;
	player->submitted_settings = *configuration;
	s_player_settings_block verified = *configuration;
	player_configuration_verify(&verified);
	game_engine_kill_player_changing_team(player_index, verified.team_index);
	*current = verified;
	wcsncmp((wchar_t const *)&previous, (wchar_t const *)current, s_player_datum::k_name_capacity);
	if (previous.team_index != player->team)
		game_engine_on_player_team_changed(player_index, player->team);
	if (previous.handicap != player->handicap)
		game_engine_on_player_handicap_changed(previous.handicap, player->handicap, player_index);
	if (player->unit_index != NONE)
		player_apply_object_appearance(player_index, player->unit_index);
}

// Stores the settings of a player, both as given and corrected, and tells the game engine when the team or
// the handicap changes. Changing teams can kill the player's unit and clear the round score.
// A remaining unit takes on the new appearance.
// @retail 0x14be90
void __stdcall player_set_configuration(long player_index, s_player_settings_block const *configuration)
{
	player_configuration_apply(player_index, configuration);
}

// Returns the index of the starting location with the highest score above -1000 and room for the unit, or NONE.
// tag_index is the tag of the unit to spawn. NONE skips the room check. Only deterministic match scoring uses
// the spawn counter in its seed. Success advances the counter unless preserve_counter is set.
// @retail 0x14ef00
long player_choose_spawn_location(long player_index, long tag_index, bool deterministic, bool preserve_counter)
{
	s_player_datum *player = player_get(player_index);
	s_loaded_scenario *scenario = g_scenario;
	s_current_game *options = g_current_game;
	short result = NONE;
	real best_score = k_spawn_score_floor;
	dword seed = ((1 << (player_index & k_player_slot_mask)) ^ options->game_id_high ^ options->game_id_low) + player->spawn_count;
	s_spawn_influence_list influences;
	spawn_influences_collect(player_index, &influences);
	for (short index = 0; index < scenario->starting_location_count; ++index)
	{
		s_scenario_starting_location *starting_location = &scenario->starting_locations[index];
		real score = spawn_point_score(&starting_location->position, player_index, deterministic, &influences, &seed);
		if (score > best_score && spawn_point_has_room(tag_index, &starting_location->position))
		{
			result = index;
			best_score = score;
		}
	}
	if (!preserve_counter && result != NONE)
		++player->spawn_count;
	return result;
}

extern "C" dword __stdcall GetTickCount();

/* The system time in milliseconds after which the next prediction can run. All local players share it. */
dword g_player_spawn_prediction_next_time;

// Requests resources near a local player's likely spawn point ahead of time. Skips bitmaps
// and only checks the cache for sounds. All local players share a 250-millisecond delay.
// @retail 0x14f0f0
void player_predict_spawn_resources(long player_index)
{
	if (player_get(player_index)->user_index != NONE)
	{
		dword now = GetTickCount();
		if (now > g_player_spawn_prediction_next_time)
		{
			long tag_index = NONE;
			player_get_representation(player_index, &tag_index, 0);
			long starting_location_index = player_choose_spawn_location(player_index, tag_index, false, true);
			if (starting_location_index != NONE)
			{
				s_loaded_scenario *scenario = g_scenario;
				s_location location;
				location_find_for_position(&location, &scenario->starting_locations[starting_location_index].position);
				if (location.cluster_index != NONE)
					cluster_predict_adjacent_resources(location.cluster_index);
			}
			g_player_spawn_prediction_next_time = now + k_spawn_prediction_interval_ms;
		}
	}
}

// Fills in the record of a new or returning player: its identity, machine and settings, and its local user
// and controller if it plays on this machine. Creation marks the first spawn pending. Rejoining does not.
// @retail 0x14c090
void __stdcall player_initialize_from_record(long player_index, bool initial_spawn, s_session_player const *record)
{
	// Both lookups of the full record in this function go through the appearance view for the original's load order.
	s_player_datum *player = (s_player_datum *)player_appearance_slot_get(player_index);
	long machine_index = NONE;

	// Use the first valid address match, or NONE for departed players or no match.
	if (!record->has_left_game)
	{
		s_players_globals *globals = (s_players_globals *)g_local_player_assignments;
		for (long i = 0; i < k_player_machine_count; ++i)
		{
			if ((globals->machine_valid_mask & (1 << i)) &&
				memcmp(&record->machine, &globals->machine_addresses[i], sizeof(record->machine)) == 0)
			{
				machine_index = i;
				break;
			}
		}
	}
	s_record_pool_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	/* The empty loop matches the original's code. */
	while (data_iterator_next_inlined(&iterator))
	{
	}

	// Reset life state but keep the effect timers and respawn countdown.
	player->flags_word = 0;
	player->leave_time = NONE;
	if (initial_spawn)
		player->flags_word = k_player_initial_spawn_flag;
	else
		player->flags_word = 0;
	// The key's address is calculated in bytes to match the original's code.
	memcpy((byte *)player + (long)offsetof(s_player_datum, key), &record->id, sizeof(record->id));
	player->machine_index = (short)machine_index;
	memcpy(&player->machine_address, &record->machine, sizeof(record->machine));
	player->machine_user_index = record->machine_user_index;
	player->machine_controller_index = record->controller;
	player->outside_world_ticks = 0;
	player->sprint_rest_ticks = 0;
	player->sprint_ticks = 0;
	player->spawn_protection_ticks = 0;
	player->latched_ticks = 0;
	player->dead_ticks = 0;
	player->betrayal_prompt_start_time = 0;
	player->user_index = NONE;
	player->controller_index = NONE;
	player->unit_index = NONE;
	player->previous_unit_index = NONE;
	player->kept_unit_index = NONE;
	player->cluster_index = NONE;
	player->last_shot_target_index = NONE;
	player->latched_object_index = NONE;
	player->latched_marker_index = NONE;
	player->speed_scale = 1.0f;
	player->unused_after_join = NONE;
	player->name_target_index = NONE;
	player->betrayer_player_index = NONE;
	player->alive_ticks = NONE;

	// Empty shot slots retain their damage type and timestamp.
	s_player_shot *shot = player->shot_log;
	long count = s_player_datum::k_shot_log_capacity;
	do
	{
		shot->identifier = NONE;
		++shot;
	} while (--count);

	// The settings take effect before the player gets local controls. The fields from name through
	// hopper_rating form one s_player_settings_block. The simulation calls this same block
	// s_player_creation_record::settings in simulation_player_updates.cpp.
	player_set_configuration(player_index, (s_player_settings_block const *)record->name);
	if (player->machine_index != NONE &&
		player->machine_index == ((s_players_globals *)g_local_player_assignments)->local_machine_index)
	{
		player_set_local_user(player_index, record->machine_user_index);
		// This is player_update_controller_binding written out, as in the original's code.
		long controller = record->controller;
		s_player_datum *current = (s_player_datum *)player_appearance_slot_get(player_index);
		long old_controller = current->controller_index;
		if (old_controller != controller)
		{
			if (controller == NONE)
			{
				((s_players_globals *)g_local_player_assignments)->controller_player_indices[old_controller] = NONE;
				--g_local_player_assignments->bound_gamepad_count;
				current->controller_index = NONE;
			}
			else
			{
				long none_controller = NONE;
				player_update_controller_binding(player_index, none_controller);
				current->controller_index = controller;
				((s_players_globals *)g_local_player_assignments)->controller_player_indices[controller] = player_index;
				++g_local_player_assignments->bound_gamepad_count;
			}
		}
	}
	if (record->has_left_game)
	{
		player->flags_word |= (long)k_player_has_left_flag;
		player->leave_time = g_game_time_globals->game_time;
	}
}

/* The two flags of a weapon's tag that player_perform_action_requests reads, by their names in s_weapon_definition.
   A weapon that cannot be stowed stays in the hand until it is dropped. */
struct s_weapon_definition_flags_view
{
	byte before_flags[offsetof(s_weapon_definition, flags)];
	dword : 3;
	dword cannot_be_stowed : 1;
	dword : 8;
	dword blocks_grenade_input : 1;
	dword : 19;
};

#define HELD_WEAPON_DEFINITION(object) \
	((s_weapon_definition_flags_view *)g_tag_instances[(object)->definition_index & k_tag_index_mask].bytes)

/* A local user's weapon choice in g_player_control_globals. Entries start at offset 0x14 and take 0x94 bytes each.
   The full entry is s_player_control_action_state, where the gamepad reads the two switch flags as bytes.
   They are bools here to match the original's code. */
struct s_player_view_entry
{
	byte before_weapon_set[offsetof(s_player_control_action_state, weapon_set_identifier)];
	short weapon_set_identifier;
	byte before_switch_flags[offsetof(s_player_control_action_state, is_weapon_switch_held) -
		offsetof(s_player_control_action_state, weapon_set_identifier) - sizeof(short)];
	bool is_weapon_switch_held;
	bool is_switch_blocked;
	byte after_switch_flags[sizeof(s_player_control_action_state) -
		offsetof(s_player_control_action_state, is_switch_blocked) - sizeof(bool)];
};

struct s_player_view_globals
{
	byte before_entries[offsetof(s_player_control_globals_view, entries)];
	s_player_view_entry entries[k_local_player_limit];
};

CHECK_SIZE(s_player_view_entry, sizeof(s_player_control_action_state));
CHECK_OFFSET(s_player_view_entry, weapon_set_identifier, offsetof(s_player_control_action_state, weapon_set_identifier));
CHECK_OFFSET(s_player_view_entry, is_switch_blocked, offsetof(s_player_control_action_state, is_switch_blocked));

// Invalidates the local weapon selection and blocks a switch on release of a held button.
static __forceinline void player_clear_weapon_view(s_player_datum *player)
{
	short user_index = player->user_index;

	if (user_index != NONE)
	{
		s_player_view_entry *view = &((s_player_view_globals *)g_player_control_globals)->entries[user_index];

		if (view->is_weapon_switch_held)
			view->is_switch_blocked = true;
		view->weapon_set_identifier = NONE;
	}
}

// Rounds to a whole tick in the current floating-point rounding mode.
static __forceinline long player_round_ticks(real value)
{
	long result;
	__asm { fld value }
	__asm { fistp result }
	return result;
}

// Applies one tick of player input to the unit and updates the action in place, including interactions,
// weapon use, melee attacks and sprint timing. While either weapon tracks, a target with k_aim_requires_target
// clear refreshes the saved target and marker. Both expire after five seconds or as soon as tracking stops.
// The steps look the player up again before each change of its flags to match the original's code.
// @retail 0x14f820
void __stdcall player_perform_action_requests(long player_index, long unit_index, s_player_action *action)
{
	s_player_datum *player = player_get(player_index);
	s_unit_record *unit = (s_unit_record *)object_get_unchecked(unit_index);

	// The interaction routines read the reference as a candidate. The melee target follows it separately.
	// A tap can flip a vehicle. Holding use tries the target before taking a weapon.
	if ((action->flags & k_use_pressed) &&
		player_interaction_flip_vehicle(player_index, (s_target_candidate *)&action->target.reference))
	{
		s_player_datum *record = player_get(player_index);
		record->flags_word |= (long)k_player_use_consumed;
		action->flags &= ~(long)k_use_pressed;
	}
	if ((action->flags & k_use_held) &&
		player_interaction_use_target(player_index, (s_target_candidate *)&action->target.reference))
	{
		s_player_datum *record = player_get(player_index);
		record->flags_word |= (long)k_player_use_consumed;
		action->flags &= ~(long)k_use_held;
	}
	if ((action->flags & k_use_held) &&
		player_interaction_pick_up_weapon(player_index, true, (s_target_candidate *)&action->target.reference))
	{
		s_player_datum *record = player_get(player_index);
		record->flags_word |= (long)k_player_use_consumed;
		action->flags &= ~(long)k_use_held;
	}

	// Taking a second weapon or releasing it consumes the switch even if a distributed client sends no request.
	// On release, the pickup check rejects the weapon already in hand, so the game tries to drop it.
	if ((action->flags & k_switch_held) &&
		player_interaction_pick_up_weapon(player_index, false, (s_target_candidate *)&action->target.reference))
	{
		s_player_datum *record = player_get(player_index);
		record->flags_word |= (long)k_player_switch_consumed;
		player_clear_weapon_view(record);
		// This clears the held use request. The held switch request stays set, but nothing below reads it.
		action->flags &= ~(long)k_use_held;
	}
	if ((action->flags & k_switch_released) && (player_put_away_hand_weapon(player_index, false) || player_drop_hand_weapon(player_index, false)))
	{
		s_player_datum *record = player_get(player_index);
		record->flags_word |= (long)k_player_switch_consumed;
		player_clear_weapon_view(record);
		action->flags &= ~(long)k_switch_released;
	}

	// An unused tap can still reload a held weapon.
	if ((action->flags & k_use_pressed) &&
		(unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->primary_weapon_slot) != NONE ||
		 unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->secondary_weapon_slot) != NONE))
	{
		action->buttons |= (long)k_unit_reload_button;
		simulation_event_send_weapon_reload(unit_index);
		action->flags &= ~(long)k_use_pressed;
	}

	// After entry into a boarding seat, try to board unless this machine is a distributed client.
	// A grenade press requests a throw if boarding fails or the distributed client skips it.
	// The regular grenade check below still sees the button.
	if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
	{
		s_unit_record *parent = (s_unit_record *)object_get_unchecked(unit->parent_index);
		s_unit_definition *definition = (s_unit_definition *)g_tag_instances[parent->definition_index & k_tag_index_mask].bytes;
		s_unit_seat_definition const *seat = &((s_unit_seat_definition const *)definition->unit.seats.address)[unit->parent_seat_index];

		if (TEST_FIELD_BIT(seat->flags.is_boarding_seat) && !unit_animation_is_seat_entry(unit_index) &&
			(g_current_game->simulation_mode == _simulation_distributed_client || !unit_request_by_type(unit_index, _unit_request_vehicle_board)) &&
			(action->buttons & k_grenade_button))
		{
			unit_request_by_type(unit_index, _unit_request_throw_grenade);
		}

		// The first second of the entry animation blocks exit requests.
		// A distributed client counts the press as used even if no request goes to the host.
		if ((action->flags & k_use_pressed_or_held) &&
			(!unit_animation_is_seat_entry(unit_index) ||
			 !(unit_animation_get_elapsed_time(unit_index, NULL) < k_seat_exit_delay_seconds)))
		{
			bool consume_use = true;

			if (g_current_game->simulation_mode == _simulation_distributed_client)
				simulation_event_request_vehicle_exit(unit_index);
			else
				consume_use = unit_request_by_type(unit_index, _unit_request_vehicle_exit);
			if (consume_use)
			{
				s_player_datum *record = player_get(player_index);
				record->flags_word |= (long)k_player_use_consumed;
				action->flags &= ~(long)k_use_pressed_or_held;
			}
		}
	}

	// Ask the multiplayer marker to show the lean direction. Distributed clients ignore the request.
	if (g_current_game->game_mode == _game_mode_multiplayer)
	{
		if (action->buttons & k_lean_left_button)
			player_marker_set_activity(player_index, k_marker_activity_lean_left);
		if (action->buttons & k_lean_right_button)
			player_marker_set_activity(player_index, k_marker_activity_lean_right);
	}

	// A powerup is consumed on use.
	if ((action->buttons & k_equipment_button) && unit->equipment_index != NONE)
	{
		player_activate_powerup(player_index, unit->equipment_index);
		unit_remove_carried_item(unit_index);
	}

	// With a weapon selected, fire takes precedence over a melee press. A melee weapon can lunge
	// when the aim is strong enough and the target is far enough away.
	if ((action->buttons & k_melee_button) || (action->buttons & k_fire_button))
	{
		long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->primary_weapon_slot);
		bool lunge = false;
		bool start_cooldown = false;
		bool allowed = false;

		if ((action->buttons & k_fire_button) && weapon_index != NONE)
		{
			if (weapon_is_melee_weapon(weapon_index))
			{
				if (unit->aim_target.primary_aim_strength >= 1.0f && object_try_get_bounded(unit->aim_target.target_object_index, k_object_unit_mask))
				{
					point3f position;
					point3f target_position;

					object_get_world_position(unit->aim_target.target_object_index, &target_position);
					object_get_world_position(unit_index, &position);
					vector3f delta;
					vector3d_from_points3d(&target_position, &position, &delta);
					if (length_sq3f(&delta) > k_melee_lunge_distance * k_melee_lunge_distance)
					{
						lunge = true;
						start_cooldown = true;
					}
				}
				allowed = player->melee_ticks <= 0 && unit->primary_weapon_slot == unit->desired_primary_slot;
			}
			else if (weapon_has_alternate_melee_input(weapon_index))
				allowed = true;
		}
		else if (action->buttons & k_melee_button)
		{
			if (player->secondary_melee_ticks <= 0 && (!weapon_is_melee_weapon(weapon_index) || player->melee_ticks <= 0))
				allowed = true;
		}

		// Both attacks request the melee target if it is a unit, or NONE otherwise.
		// A lunging biped prefers a fully acquired aim target. An accepted lunge starts the cooldown.
		if (allowed)
		{
			s_unit_request request;
			long target_index = NONE;

			if (object_try_get_bounded(action->target.melee_target_index, k_object_unit_mask))
				target_index = action->target.melee_target_index;
			memset(&request, 0, sizeof(request));
			request.type = _unit_request_melee_attack;
			request.melee_attack.mode = lunge ? _melee_lunge : _melee_strike;
			request.melee_attack.target_index = target_index;
			if (unit_request_dispatch(unit_index, &request) && start_cooldown)
				player->melee_ticks = (char)game_seconds_to_ticks_round(k_lunge_cooldown_seconds);
		}
	}

	// The main weapon can block this grenade request but cannot cancel the boarding seat's request.
	if (unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->primary_weapon_slot) != NONE &&
		TEST_FIELD_BIT(HELD_WEAPON_DEFINITION(object_get_unchecked(
			unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->primary_weapon_slot)))->blocks_grenade_input))
	{
		action->buttons &= ~(long)k_grenade_button;
	}
	if (action->buttons & k_grenade_button)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = _unit_request_throw_grenade;
		unit_request_dispatch(unit_index, &request);
	}

	// The unit's own choice of weapons replaces the input's when both hands have slots or the main weapon cannot be stowed.
	// In the latter case alone, primary fire or a grenade request tries to drop the weapon.
	// The holder is the same unit, looked up again to match the original's code.
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_unit_record *holder = (s_unit_record *)headers[unit_index & k_object_pool_index_mask].object;

	if (holder->primary_weapon_slot != NONE && holder->secondary_weapon_slot != NONE)
	{
		action->desired_weapons.bits = unit->desired_weapon_set;
	}
	else
	{
		long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->primary_weapon_slot);

		if (weapon_index != NONE && TEST_FIELD_BIT(HELD_WEAPON_DEFINITION(headers[weapon_index & k_object_pool_index_mask].object)->cannot_be_stowed))
		{
			action->desired_weapons.bits = unit->desired_weapon_set;
			if (action->buttons & k_drop_unstowable_weapon_buttons)
				player_drop_hand_weapon(player_index, true);
		}
	}

	// Outside multiplayer, an unattached unit builds sprint time with enough forward input and rest time otherwise.
	// An airborne biped builds neither.
	if (unit->parent_index == NONE && g_current_game->game_mode != _game_mode_multiplayer)
	{
		s_player_look_settings *settings = g_globals_tag->player_control_settings;
		bool has_forward_sprint_input = false;
		long sprint_delay_ticks = game_seconds_to_ticks_round(settings->sprint_delay);
		long sprint_duration_ticks = game_seconds_to_ticks_round(settings->sprint_duration);
		real rest_scale = settings->sprint_rest_scale;
		long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->primary_weapon_slot);
		bool weapon_blocks_sprint = false;

		if (weapon_index != NONE)
			weapon_blocks_sprint = weapon_prevents_sprinting(weapon_index);

		real angle = (real)atan2(action->throttle_j, action->throttle_i);
		// The two adjacent throttle components form a vector in the movement plane.
		real magnitude = magnitude2d((vector2f const *)&action->throttle_i);

		if (magnitude > settings->minimum_throttle &&
			angle > -settings->maximum_throttle_angle * k_radians_per_degree &&
			angle < settings->maximum_throttle_angle * k_radians_per_degree)
		{
			has_forward_sprint_input = true;
		}

		// Subtract the scaled rest time when checking the sprint limits. Clamp the result to zero
		// or the combined delay and duration before counting this tick's movement.
		real idle = (real)player->sprint_rest_ticks * rest_scale;

		if ((real)player->sprint_ticks - idle < 0.0f)
		{
			player->sprint_rest_ticks = 0;
			player->sprint_ticks = 0;
		}
		else if ((real)player->sprint_ticks - idle >= (real)(sprint_duration_ticks + sprint_delay_ticks))
		{
			player->sprint_rest_ticks = 0;
			player->sprint_ticks = (short)(sprint_duration_ticks + sprint_delay_ticks);
		}

		// All reactions and requests are checked even when one already limits the sprint.
		bool limit_sprint = unit_is_playing_hit_reaction(unit_index) |
			(action->desired_zoom_level != unit->current_zoom_level) |
			TEST_FIELD_BIT(action->button_bits.reload_requested) | TEST_FIELD_BIT(action->button_bits.crouch_requested);
		bool cancel_sprint = unit_is_playing_hard_flinch(unit_index) |
			TEST_FIELD_BIT(action->button_bits.grenade_requested) |
			TEST_FIELD_BIT(action->button_bits.secondary_fire_held) |
			TEST_FIELD_BIT(action->button_bits.primary_fire_held) |
			TEST_FIELD_BIT(action->button_bits.melee_requested) |
			TEST_FIELD_BIT(action->button_bits.equipment_requested) |
			TEST_FIELD_BIT(action->button_bits.crouch_requested) | weapon_blocks_sprint;

		if (limit_sprint || cancel_sprint)
		{
			long ticks = player->sprint_ticks - player_round_ticks((real)player->sprint_rest_ticks * rest_scale);

			player->sprint_ticks = (short)(ticks < 0 ? 0 : ticks);
			player->sprint_rest_ticks = 0;
			if (limit_sprint)
				player->sprint_ticks = (short)(player->sprint_ticks > sprint_delay_ticks ? sprint_delay_ticks : player->sprint_ticks);
			if (cancel_sprint)
				player->sprint_ticks = 0;
		}

		// An airborne biped builds up neither sprint nor rest time.
		if (unit->object_type != _object_kind_biped || !biped_is_airborne(unit_index))
		{
			if (has_forward_sprint_input)
				player->sprint_ticks++;
			else
				player->sprint_rest_ticks++;
		}
	}
	else
	{
		player->sprint_ticks = 0;
		player->sprint_rest_ticks = 0;
	}

	// Either tracking weapon can keep the last target and marker through a brief loss of aim.
	long primary_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->primary_weapon_slot);
	long secondary_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->secondary_weapon_slot);

	if ((primary_index != NONE && weapon_is_tracking_target(primary_index)) || (secondary_index != NONE && weapon_is_tracking_target(secondary_index)))
	{
		if (action->target_object_index != NONE && !(action->targeting_weights.flags & k_aim_requires_target))
		{
			player->latched_object_index = action->target_object_index;
			player->latched_marker_index = (short)action->target_marker_index;
			player->latched_ticks = 0;
		}
		else if (player->latched_object_index != NONE)
		{
			player->latched_ticks++;
			if ((real)player->latched_ticks * g_game_time_globals->seconds_per_tick > k_tracking_memory_seconds)
			{
				player->latched_object_index = NONE;
				player->latched_marker_index = NONE;
				player->latched_ticks = 0;
			}
		}
	}
	else
	{
		player->latched_object_index = NONE;
		player->latched_marker_index = NONE;
		player->latched_ticks = 0;
	}
}

/* Advances to the next occupied player slot and returns true if it finds one.
   The iterator holds the record and its full index, or a null pointer and NONE at the end.
   This does the same as data_datum_iterator_next. The separate address is there to match the original's code. */
static inline bool player_datum_iterator_next(s_data_datum_iterator *iterator)
{
	s_record_pool *pool = iterator->data;
	long index = record_pool_get_next_used_index(pool, iterator->index + 1);
	byte *datum;

	if (index != NONE)
	{
		byte *address = pool->data + pool->size * index;
		iterator->index = index;
		iterator->datum_index = (((s_player_datum *)address)->identifier << k_record_pool_salt_shift) | index;
		datum = address;
	}
	else
	{
		iterator->index = pool->maximum_count;
		iterator->datum_index = NONE;
		datum = 0;
	}
	iterator->datum = datum;
	return datum != 0;
}

// Counts down the cooperative respawn delay and tries to return missing players near a teammate.
// Cutscenes pause the timer and block even a forced respawn. Players return beside the last player unit
// that passes the airborne check, even if its player has lost the connection or left. Only unattached bipeds
// and riders' root vehicles get that check. No target or a failed spawn or teleport leaves the request pending.
// @retail 0x14cdd0
void players_update_respawn_countdown(void)
{
	s_players_globals *globals = (s_players_globals *)g_local_player_assignments;
	globals->respawn_block_reason = _respawn_clear;
	if (globals->respawn_delay_ticks > 0 && !cutscene_is_playing())
		--globals->respawn_delay_ticks;
	if (!globals->is_respawn_pending)
		return;

	// A forced retry skips the delay, revert and danger checks only.
	if (cutscene_is_playing())
		globals->respawn_block_reason = _respawn_blocked_by_cutscene;
	else if (!globals->bypass_respawn_checks)
	{
		if (globals->respawn_delay_ticks > 0)
			globals->respawn_block_reason = _respawn_blocked_by_delay;
		else if (g_current_game->is_reverting)
			globals->respawn_block_reason = _respawn_blocked_by_revert;
		else
		{
			long blocking_unit;
			if (units_find_attacking_or_dying(&blocking_unit))
				globals->respawn_block_reason = _respawn_blocked_by_unit;
			else if (ai_is_respawn_blocked())
				globals->respawn_block_reason = _respawn_blocked_by_enemies;
		}
	}
	if (globals->respawn_block_reason != _respawn_clear)
		return;

	// Keep the last teammate who passes the airborne check. A teammate who fails can set the HUD reason
	// without disqualifying a different teammate.
	long last_unit_index = NONE;
	point3f last_position;
	s_data_datum_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_datum_iterator_next(&iterator))
	{
		s_player_datum *player = (s_player_datum *)iterator.datum;
		long unit_index = player->unit_index;
		if (unit_index == NONE)
			continue;
		long root_index = unit_index;
		for (long current = unit_index; current != NONE; current = object_get_unchecked(current)->parent_index)
			root_index = current;
		bool airborne = false;
		if (root_index == unit_index)
		{
			if (object_try_get(unit_index, k_object_biped_flag))
				airborne = biped_is_airborne(unit_index);
		}
		else
		{
			s_vehicle_record *vehicle = (s_vehicle_record *)object_try_get(root_index, k_object_vehicle_flag);
			if (vehicle)
				airborne = vehicle->airborne_ticks > 0;
		}
		if (!airborne)
		{
			s_object_common_datum *unit_object = object_get_unchecked(player->unit_index);
			last_unit_index = player->unit_index;
			last_position = unit_object->bounds_center;
		}
		else
			((s_players_globals *)g_local_player_assignments)->respawn_block_reason = _respawn_blocked_by_airborne_teammate;
	}

	// Connected players still in the game without a unit share one target. The port first skips initial spawns
	// beside a teammate and, on a placement retry, fallen players. Neither skip fails the pass.
	// For other players waiting for a ride to end, the skip restarts the countdown and fails the pass
	// if every player unit still rides.
	if (last_unit_index != NONE)
	{
		bool failed = false;
		PORT_ONLY(s_campaign_respawn const respawn = campaign_respawn_begin();)
		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (data_datum_iterator_next(&iterator))
		{
			s_player_datum *player = (s_player_datum *)iterator.datum;
			if (!(player->flags_word & k_player_has_left_flag) && (player->flags_word & k_player_connected_flag) && player->unit_index == NONE)
			{
				long index = iterator.datum_index;
				PORT_CONTINUE_IF(campaign_respawn_must_wait(&respawn, index, &failed));
				if (!player_spawn_unit(index) || !player_teleport_biped(index, last_unit_index, &last_position))
					failed = true;
			}
		}
		if (failed)
			return;
		((s_players_globals *)g_local_player_assignments)->is_respawn_pending = false;
	}
}

enum
{
	k_maximum_outside_ticks = 254,
	k_world_check_interval_ticks = 16,
	k_bsp_switch_timeout_ticks = 12
};

#define k_outside_world_grace_seconds 0.5f
#define k_teleporter_warning_seconds 3.0f
#define k_teleporter_warning_scale 0.33333334f  /* one over the seconds above */

/* The effect that plays after a teleport, in the player settings of the globals tag. */
struct s_teleport_effect_settings
{
	byte unknown00[0xb4];
	long teleport_effect_index;
};
CHECK_OFFSET(s_teleport_effect_settings, teleport_effect_index, 0xb4);

// This view of s_damage_event uses a plain material index to match the original's code.
// The teleporter writes NONE before initialization overwrites it.
// The #define gives the view the record's own name, which the damage functions take.
#define s_teleporter_damage_event_view s_damage_event
struct s_teleporter_damage_event_view
{
	long definition_index;
	union
	{
		byte flag_bytes[4];
		dword flags;
	};
	s_damage_owner owner;
	long owner_object_index;
	long ignored_object_index;
	long leaf_index;
	short cluster_index;
	short bsp_index;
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
	// The port uses a byte so copies preserve all bits of the damage kind.
	t_whole_byte damage_kind; /* The low six bits give the damage kind and the high two select a modifier. See damage.h. */
	byte unused_after_damage_kind[3];
};
#undef s_teleporter_damage_event_view
CHECK_SIZE(s_damage_event, 0x88);
CHECK_OFFSET(s_damage_event, material_index, 0x7c);
CHECK_OFFSET(s_damage_event, damage_kind, 0x84);

/* A walk over the player pool with the current record beside the cursor to match the original's code. */
struct s_player_update_iterator
{
	byte *current;
	s_record_pool_iterator cursor;
};

// The late update reads and sets one bit of the vitality flags, _vitality_request_death_bit in unit_object_type.h.
struct s_unit_damage_flags
{
	word : 5;
	word is_death_pending : 1;
	word : 10;
};

/* Updates player timers, BSP switches, pickups and hints late in the tick. More than half a second
   continuously detected outside the world marks a unit for death. Blocking a teleporter builds up a warning
   and requests fatal damage from three seconds on unless death is pending. Distributed clients only warn. */
// @retail 0x14d8b0
void players_late_update(void)
{
	s_player_datum *player;
	s_player_update_iterator iterator = { NULL, { g_player_records, NONE, NONE } };
	while ((player = (s_player_datum *)(iterator.current = data_iterator_next_inlined(&iterator.cursor))) != NULL)
	{
		long index = iterator.cursor.datum_index;

		// Try the teleport effect once, even if it cannot play.
		if (player->flags_word & k_player_teleport_effect)
		{
			s_teleport_effect_settings const *settings = (s_teleport_effect_settings const *)g_globals_tag->player_information;
			long effect_index = settings->teleport_effect_index;
			long unit_index = player->unit_index;
			/* The effect test compares the unit index with zero instead of NONE in the original code. */
			if (unit_index != 0 && effect_index != NONE)
				effect_start_at_object_position(effect_index, (s_effect_owner const *)NULL, unit_index, 0.0f, 0.0f, NULL, NULL);
			player->flags_high &= ~(long)k_teleport_effect_high;
		}
		long unit_index = player->unit_index;
		if (unit_index != NONE && g_current_game->simulation_mode != _simulation_distributed_client)
		{
			long outside_ticks;
			// Stagger checks by slot. Recheck every tick while the root body's center of mass
			// is in solid geometry. Fixed and keyframed bodies never count.
			if (((g_game_time_globals->game_time + (short)index) % k_world_check_interval_ticks == 0 ||
				player->outside_world_ticks) && object_root_is_outside_world(unit_index))
			{
				outside_ticks = player->outside_world_ticks + 1;
				if (outside_ticks > k_maximum_outside_ticks)
					outside_ticks = k_maximum_outside_ticks;
			}
			else
				outside_ticks = 0;
			player->outside_world_ticks = (byte)outside_ticks;
			long grace_ticks = player_round_ticks((real)g_game_time_globals->ticks_per_second * k_outside_world_grace_seconds);

			// After the grace period, wake the unit so its pending death can be processed.
			if (player->outside_world_ticks > grace_ticks)
			{
				unit_index = player->unit_index;
				if (unit_index != NONE)
				{
					s_unit_damage_flags *flags = (s_unit_damage_flags *)&object_get_unchecked(unit_index)->vitality_flags_word;
					flags->is_death_pending = true;
					object_wake_with_parents(unit_index);
				}
			}
		}
		else
			player->outside_world_ticks = 0;

		// Build up the warning while a player blocks a teleporter. Distributed clients skip the damage.
		long &warning_ticks = player->death_warning_ticks;
		if ((player->flags & k_blocking_teleporter) && (unit_index = player->unit_index) != NONE)
		{
			s_game_time_globals *time_globals = g_game_time_globals;
			++warning_ticks;
			real warning_seconds = time_globals->seconds_per_tick * (real)warning_ticks;
			if (time_globals->seconds_per_tick * (real)warning_ticks >= k_teleporter_warning_seconds)
			{
				if (!TEST_FIELD_BIT(((s_unit_damage_flags *)&object_get_unchecked(unit_index)->vitality_flags_word)->is_death_pending))
				{
					if (g_current_game->simulation_mode != _simulation_distributed_client)
					{
						s_event event;
						game_engine_event_initialize_inline(&event, _game_event_group_general, _match_event_teleporter_blocked);
						event.effect_player_index = index;
						simulation_event_send_game_engine(&event);
						game_engine_event_dispatch(&event);
						{
							s_damage_event damage;
							damage.material_index = NONE;
							// A blocked teleporter uses the fatal fall effect from the globals tag.
							damage_event_initialize(&damage, ((s_falling_damage_settings *)g_globals_tag->falling_damage)->fatal_fall_damage_index);
							// The console declares damage_kind as bool. A byte store preserves its value.
							*(byte *)&damage.damage_kind = _damage_blocked_teleporter;
							damage.flags |= (long)k_damage_kill_outright;
							object_get_damage_owner(player->unit_index, &damage.owner);
							damage_apply_to_object(&damage, player->unit_index, NONE, NONE, NONE, NULL);
						}
					}
					rumble_reset_motor_levels(index);
				}
			}
			else
				camera_effects_warn_of_damage(player->user_index, warning_seconds * k_teleporter_warning_scale);
			if (g_current_game->simulation_mode != _simulation_distributed_client)
				player->flags &= ~(long)k_blocking_teleporter;
		}
		/* The warning counter drops one tick at a time. Clearing rumble in place matches the original. */
		else if (warning_ticks > 0 && --warning_ticks == 0)
		{
			if (game_engine_get())
			{
				long player_entity_index = game_engine_multiplayer_state()->player_entity_indices[(short)index];
				if (player_entity_index != NONE)
					simulation_entity_mark_changed(player_entity_index, k_player_update_teleporter_warning_flag);
			}
			long user_index = player_get(index)->user_index;
			if (user_index != NONE)
			{
				s_player_rumble_state *entry = g_rumble_state->entries + user_index;
				entry->base_left_motor = 0.0f;
				entry->base_right_motor = 0.0f;
			}
		}

		// Count down melee cooldowns. The host reports expired vehicle bans to the other machines.
		if (player->signed_melee_ticks > 0)
			--player->melee_ticks_byte;
		if (player->signed_secondary_melee_ticks > 0)
			--player->secondary_melee_ticks_byte;
		if (g_current_game->simulation_mode != _simulation_distributed_client)
		{
			if (player->vehicle_entry_ban_ticks > 0 && --player->vehicle_entry_ban_ticks == 0)
			{
				player->flags_high &= ~(long)k_vehicle_ban_high;
				if (game_engine_get())
				{
					long player_entity_index = game_engine_multiplayer_state()->player_entity_indices[(short)index];
					if (player_entity_index != NONE)
						simulation_entity_mark_changed(player_entity_index, k_player_update_vehicle_ban_flag);
				}
			}
		}
		if (player->unit_index != NONE)
			player_update_timed_effects(index);
		unit_index = player->unit_index;
		if (unit_index != NONE)
		{
			// Only test switch volumes when the root of the unit is inside the BSP.
			long root_index = unit_index;
			for (long current = unit_index; current != NONE; current = object_get_unchecked(current)->parent_index)
				root_index = current;
			if (!(bool)((object_get_unchecked(root_index)->object_flags >> (long)_object_outside_structure_bit) & 1))
			{
				s_loaded_scenario *scenario = g_scenario;
				for (short trigger = 0; trigger < scenario->bsp_switch_trigger_count; ++trigger)
				{
					s_bsp_switch_trigger *volume = &scenario->bsp_switch_triggers[trigger];
					if (volume->source_bsp_index == g_scenario_loaded_structure)
					{
						if (trigger_volume_contains_object(player->unit_index, volume->trigger_volume_index))
						{
							s_players_globals *globals = (s_players_globals *)g_local_player_assignments;
							globals->bsp_switch_trigger_index = trigger;
							globals->bsp_switch_ticks = 0;
							globals->bsp_switch_player_index = index;
							main_ask_to_change_bsp(volume->destination_bsp_index);
						}
					}
				}
			}
		}
		player_touch_nearby_items(index);
		if (player->user_index != NONE)
			player_hint_update(index);
	}
	s_players_globals *globals = (s_players_globals *)g_local_player_assignments;

	// Forget who triggered the switch after the timeout. The BSP load clears the trigger index.
	if (globals->bsp_switch_player_index != NONE && ++globals->bsp_switch_ticks > k_bsp_switch_timeout_ticks)
	{
		globals->bsp_switch_player_index = NONE;
		globals->bsp_switch_ticks = 0;
	}
}

// Returns true if the player has a local controller and the shared count of earlier
// boot requests is within the configured limit. The check stays out of line here
// to match the original's code.
__declspec(noinline) bool player_can_boot_betrayer(long player_index);

// Updates connections and spawns, rechecking multiplayer respawns in random order.
// Applies valid input from the player mask to controllable units. input is the tick's s_simulation_tick_controls.
// Only a local player without an active unit can answer a prompt to boot a betrayer.
// @retail 0x14d3a0
void __stdcall players_update_spawns_and_actions(byte const *input)
{
	// Taking the address keeps the input pointer on the stack until the action pass.
	byte const *const *input_reference = &input;
	players_update_connections();
	long pending[k_variant_player_limit];
	long count = 0;
	s_player_update_iterator iterator;
	iterator.cursor.data = g_player_records;
	iterator.cursor.index = NONE;
	iterator.cursor.datum_index = NONE;
	s_player_datum *player;

	// Queue multiplayer spawns, try campaign starts and schedule cooperative respawns.
	while ((player = (s_player_datum *)(iterator.current = data_iterator_next_inlined(&iterator.cursor))) != NULL)
	{
		long index = iterator.cursor.datum_index;
		word flags = player->flags_word;
		if ((flags & k_player_has_left_flag) || !(flags & k_player_connected_flag) || player->unit_index != NONE)
			continue;
		if (g_current_game->game_mode == _game_mode_multiplayer)
		{
			if (g_current_game->simulation_mode != _simulation_distributed_client && game_engine_update_player_respawn(index))
				pending[count++] = index;
			else
				player_predict_spawn_resources(index);
		}
		else if (g_current_game->game_mode == _game_mode_campaign_level && g_current_game->simulation_mode != _simulation_distributed_client)
		{
			// In the port, a first spawn with a kept unit waits until the cutscene ends.
			PORT_CONTINUE_IF((flags & k_player_initial_spawn_flag) && player->kept_unit_index != NONE && cutscene_is_playing());
			if (flags & k_player_initial_spawn_flag)
				player_spawn_unit(index);
			else if (game_has_coop_players() && game_allows_cooperative_respawn())
				players_start_countdown();
		}
	}

	// Spawn the queued players in random order. Each spawn can change who is eligible to come back next.
	while (count > 0)
	{
		long selected = 0;
		if (count > 1)
		{
			g_random_seeds->deterministic_seed = g_random_seeds->deterministic_seed * k_random_multiplier + k_random_increment;
			selected = (long)(g_random_seeds->deterministic_seed >> k_random_result_shift) % count;
		}
		long index = pending[selected];
		if (game_engine_update_player_respawn(index))
		{
			player_spawn_unit(index);
			game_engine_update_respawn_holds();
		}
		else
		{
			// A fresh lookup of the full record. It goes through the appearance view for the original's load order.
			player = (s_player_datum *)player_appearance_slot_get(index);
			if (player->flags & k_player_initial_spawn_flag)
				player->respawn_ticks = player_round_ticks((real)g_current_game->respawn_time * (real)g_game_time_globals->ticks_per_second);
		}
		if (selected != count - 1)
			pending[selected] = pending[count - 1];
		--count;
	}

	// Finish cooperative spawns before recording each player's last known cluster.
	players_update_respawn_countdown();
	iterator.cursor.data = g_player_records;
	iterator.cursor.index = NONE;
	iterator.cursor.datum_index = NONE;
	while ((player = (s_player_datum *)(iterator.current = data_iterator_next_inlined(&iterator.cursor))) != NULL)
	{
		long unit_index = player->unit_index;
		if (unit_index == NONE)
			unit_index = player->previous_unit_index;
		if (unit_index == NONE)
			continue;
		long root_index = NONE;
		for (long current = unit_index; current != NONE; current = object_get_unchecked(current)->parent_index)
			root_index = current;
		s_object_common_datum *root_object = object_get_unchecked(root_index);
		// This is player->cluster_index = root_object->location.cluster_index.
		// The store by byte address matches the original's code, which does not reload the player pool after it.
		if (root_object->location.cluster_index != NONE)
			*(short *)((byte *)player + (long)offsetof(s_player_datum, cluster_index)) = root_object->location.cluster_index;
	}

	// Only a submitted and valid action can control a unit or answer a prompt.
	iterator.cursor.data = g_player_records;
	iterator.cursor.index = NONE;
	iterator.cursor.datum_index = NONE;
	while ((player = (s_player_datum *)(iterator.current = data_iterator_next_inlined(&iterator.cursor))) != NULL)
	{
		long index = iterator.cursor.datum_index;
		long slot_index = index & k_player_slot_mask;
		byte const *controls = *input_reference;
		if (!(((s_simulation_tick_controls const *)controls)->player_mask & (1 << slot_index)))
			continue;
		// This is &actions[slot_index] of the s_simulation_tick_controls.
		// The byte address keeps the original's stack layout for the copy of the action below.
		s_player_action const *action = (s_player_action const *)(controls +
			(long)offsetof(s_simulation_tick_controls, actions) + slot_index * (long)sizeof(s_player_action));
		if (!player_action_input_has_valid_values(action) || !action)
			continue;
		long unit_index = player->unit_index;
		s_unit_record *object = NULL;
		if (unit_index != NONE)
			object = (s_unit_record *)object_get_unchecked(unit_index);
		if (unit_index != NONE && (object->state_flags & k_unit_active_flag))
		{
			// An allowed revert cancels the pending checkpoint and BSP change.
			s_cutscene_globals *cutscene = g_cutscene_globals;
			if (action->flags & k_interaction_confirm)
			{
				byte revert = cutscene->allows_player_revert;
				if (revert && cutscene->requires_revert_check)
					revert = !campaign_next_map_is_pending();
				if (revert)
				{
					main_globals.switch_structure_bsp = false;
					main_globals.save_map = false;
					main_globals.player_revert_pending = true;
				}
			}

			// With control disabled, leave actors in control and give other units idle input.
			// With look only enabled, keep just yaw and pitch from the local player's input.
			// The button check below can still report releases for buttons down last tick.
			s_local_player_assignments *globals = g_local_player_assignments;
			if (!globals->control_disabled)
			{
				s_player_action current = *action;
				if (globals->allows_look_only && player_get(index)->user_index != NONE)
				{
					long yaw_bits = current.facing_yaw_bits;
					long pitch_bits = current.facing_pitch_bits;
					player_action_initialize(&current);
					current.facing_yaw_bits = yaw_bits;
					current.facing_pitch_bits = pitch_bits;
				}
				player_action_update_latches(index, &current);
				player_hint_record_action(index, &current);
				// First the single requests, such as entering a vehicle or a melee blow, and the sprint count. They
				// can change the action. Then its movement, aim, triggers and weapon choice go to the unit.
				player_perform_action_requests(index, player->unit_index, &current);
				player_apply_unit_controls(index, player->unit_index, &current);
			}
			else if (object->actor_index == NONE)
				unit_apply_idle_control(player->unit_index);
		}
		else if (player->user_index != NONE)
		{
			// Allow another boot request when the Use button's held flag is clear.
			// The button can still be down before it reaches the hold threshold.
			long betrayer_index;
			if (game_engine_has_betrayal_prompt(index, &betrayer_index) && player_can_boot_betrayer(index))
			{
				word &flags = player->flags_word;
				if (action->flags & k_use_held)
				{
					if (!(flags & k_boot_requested) && (flags & k_can_request_boot))
					{
						flags |= (long)k_boot_requested;
						player_betrayal_record_boot(index);
						if (g_current_game->simulation_mode == _simulation_distributed_client)
							simulation_event_request_player_boot(betrayer_index, index);
						else
							game_engine_boot_player(betrayer_index);
					}
					player->flags_high &= ~(long)k_can_request_boot_high;
				}
				else
					flags = (flags & k_clear_boot_requested) | k_can_request_boot;
			}
		}
	}
}

