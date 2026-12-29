// @flags /O2 /arch:SSE /Gr
/* The conditions of the 32 control hints. player_hint_can_start tests whether a hint may be shown to a local
   player, player_hint_has_met_goal whether the player has done what it asks for. Both have one case for each
   hint in e_player_hint (player_hint_state.h), so look for the same case in both to follow one hint.
   player_hint_update in player_hints.cpp calls them each tick. */

#include "player_hint_conditions.h"
#include "player_hint_state.h"
#include "player_hints.h"
#include "cutscene_state.h"
#include "damage.h"
#include "voice_recent_talker.h"
#include "game_engine_state_queries.h"
#include "game_loop.h"
#include "input_gamepads.h"
#include "local_player_lookup.h"
#include "network_voice.h"
#include "object_kinds.h"
#include "object_queries.h"
#include "player_control_gamepad_input.h"
#include "player_datum.h"
#include "player_interaction.h"
#include "radar_blips.h"
#include "simulation_entity_create.h"
#include "unit_object_type.h"
#include "unit_record.h"
#include "unit_request_dispatch.h"
#include "unit_weapon_queries.h"
#include "units.h"
#include "vehicle_tag_definition.h"
#include "vehicles.h"
#include "weapon_status.h"
#include "weapons.h"
#include <math.h>

enum
{
	k_hint_exclude_multiplayer = 1,
	k_hint_release_threshold = 3,
	k_hint_switch_threshold = 3,
	k_hint_second_hand_flags = k_interaction_second_hand_pickup_flag | k_interaction_second_hand_swap_flag
};

#define k_hint_look_angle 0.17453292f
#define k_hint_turn_each_way 0.34906584f
#define k_hint_move_distance_squared 0.25f
#define k_hint_low_shield 0.25f
#define k_hint_full_shield 0.9999f

// Returns the signed turn from previous to angle, in radians. It takes the shorter way around, so crossing
// the yaw wrap does not count as almost a full turn.
PRIVATE __forceinline real player_hint_angle_delta(real angle, real previous)
{
	real delta = angle - previous;
	if (delta > k_unit_half_turn)
		delta -= k_unit_full_turn;
	if (delta < -k_unit_half_turn)
		delta += k_unit_full_turn;
	return delta;
}

// Gets the object data from its slot in the object header table.
// Both lookups stay macros to preserve the original address calculations.
#define player_hint_get_object_bytes(object_index, headers) \
	(*(byte **)((headers) + ((object_index) & k_object_pool_index_mask) * (long)sizeof(s_object_header_datum) + \
		(long)offsetof(s_object_header_datum, object)))

// Read the signed inventory slot of the chosen hand, then resolve it to a weapon object index.
#define player_hint_get_weapon(player, secondary, headers) \
	unit_inventory_weapon_index((player)->unit_index, *(signed char *)(player_hint_get_object_bytes( \
		(player)->unit_index, (headers)) + (long)offsetof(s_unit_record, weapon_slots) + (secondary)))

// Accesses a field of the local player's hint state as the specified type.
// Direct member access changes the generated code in both tests. Each read keeps its original width.
#define HINT_FIELD(type, member) (*(type *)(hint_bytes + (long)offsetof(s_player_hint_state, member)))

// Tests whether a control hint can start for the local player's unit.
// Testing a new look, movement or zoom hint can reset the current goal's starting point.
// @retail 0x1e7ab0
bool player_hint_can_start(long local_index, long type)
{
	s_player_hint_state *state = &g_player_hint_globals->players[local_index];
	byte *hint_bytes = (byte *)state;
	bool result = false;
	long player_index = player_get_index(local_index);
	s_player_hint_definition *entry = player_hint_get_definition(type);
	if (player_index != NONE && entry &&
		(!(entry->flags & k_hint_exclude_multiplayer) || g_current_game->game_mode != _game_mode_multiplayer))
	{
		s_player_datum *player = PLAYER_DATUM_AT(player_index);
		long unit_index = player->unit_index;
		if (unit_index != NONE)
		{
			s_unit_record *unit = (s_unit_record *)player_hint_get_object_bytes(unit_index, g_object_headers->data);
			switch (type)
			{
			// Drivers need a vehicle with a driving hint group. On foot, the unit must be unattached.
			case _hint_look_while_driving:
				if (!cutscene_is_playing() && unit->parent_seat_index != NONE && unit->parent_index != NONE &&
					player_drives_vehicle_for_hint(unit_index, NONE, true))
				{
					result = true;
					if (HINT_FIELD(long, current_hint_index) != _hint_look_while_driving)
						HINT_FIELD(byte, goal_initialized) = false;
				}
				break;
			case _hint_drive:
				if (!cutscene_is_playing() && unit->parent_seat_index != NONE && unit->parent_index != NONE &&
					player_drives_vehicle_for_hint(unit_index, NONE, true))
				{
					result = true;
					if (HINT_FIELD(long, current_hint_index) != _hint_drive)
						HINT_FIELD(byte, goal_initialized) = false;
				}
				break;
			case _hint_look_on_foot:
				if (!cutscene_is_playing() && unit->parent_index == NONE)
				{
					result = true;
					if (HINT_FIELD(long, current_hint_index) != _hint_look_on_foot)
						HINT_FIELD(byte, goal_initialized) = false;
				}
				break;
			case _hint_walk:
				if (!cutscene_is_playing() && unit->parent_index == NONE)
				{
					result = true;
					if (HINT_FIELD(long, current_hint_index) != _hint_walk)
						HINT_FIELD(byte, goal_initialized) = false;
				}
				break;

			// Offer to end zoom only until the player has earned zoom progress.
			case _hint_end_zoom:
				if (player_hint_get_progress(local_index, _hint_zoom) == 0 && unit_current_magnification_step(unit_index) != NONE)
					result = true;
				break;

			// Looking both ways follows the basic on-foot look hint.
			case _hint_look_both_ways:
				if (!cutscene_is_playing() && player_hint_is_complete(local_index, _hint_look_on_foot) &&
					unit->parent_index == NONE)
				{
					result = true;
					if (HINT_FIELD(long, current_hint_index) != _hint_look_both_ways)
						HINT_FIELD(byte, goal_initialized) = false;
				}
				break;

			// Prompt a passenger to leave only if no other occupant can steer.
			case _hint_leave_seat:
				if (!cutscene_is_playing())
				{
					long parent_index = unit->parent_index;
					if (parent_index != NONE)
					{
						short seat = unit->parent_seat_index;
						if (seat != NONE)
						{
							s_unit_definition const *definition = (s_unit_definition const *)g_tag_instances[
								((s_object_common_datum *)player_hint_get_object_bytes(parent_index,
									g_object_headers->data))->definition_index & k_tag_index_mask].bytes;
							s_unit_seat_definition const *seat_data =
								&((s_unit_seat_definition const *)definition->unit.seats.address)[seat];
							if (!((bool)seat_data->flags.can_steer) && !((bool)seat_data->flags.controls_weapon) &&
								!((bool)seat_data->flags.is_boarding_seat))
							{
								s_unit_child_iterator iterator;
								attached_unit_iterator_begin(parent_index, &iterator);
								bool has_driver = false;
								while (attached_unit_iterator_next(&iterator))
								{
									if (iterator.seat_index != NONE && iterator.unit_index != unit_index &&
										((bool)((s_unit_seat_definition const *)definition->unit.seats.address)
											[iterator.seat_index].flags.can_steer))
									{
										has_driver = true;
										break;
									}
								}
								if (!has_driver)
									result = true;
							}
						}
					}
				}
				break;

			// Only show the melee prompt after the weapon kill hint is complete.
			case _hint_weapon_kill:
				if (player_hint_get_weapon(player, false, g_object_headers->data) != NONE &&
					!motion_sensor_enemy_nearby(local_index))
					result = true;
				break;
			case _hint_melee_kill:
				if (player_hint_get_weapon(player, false, g_object_headers->data) != NONE &&
					!motion_sensor_enemy_nearby(local_index) &&
					player_hint_is_complete(local_index, _hint_weapon_kill))
					result = true;
				break;

			// These three hints start only when a script requests them. Each has its own bit in pending_hint_flags.
			case _hint_toggle:
				result = (state->pending_hint_flags & k_hint_request_toggle) != 0;
				break;
			case _hint_crouch:
				result = ((state->pending_hint_flags >> (long)_hint_request_crouch_bit) & 1) != 0;
				break;
			case _hint_priority_toggle:
				result = ((state->pending_hint_flags >> (long)_hint_request_priority_toggle_bit) & 1) != 0;
				break;

			// A grenade pickup opens a brief opportunity outside a seat.
			case _hint_grenade_kill:
				if (state->grenade_pickup_ticks > 0 && unit->parent_seat_index == NONE)
					result = true;
				break;

			// Team chat needs both a recent talker and a controller that can transmit.
			case _hint_team_chat:
				if (g_current_game->game_mode == _game_mode_multiplayer && game_engine_is_team_game() &&
					voice_get_recent_talker(local_index) != NONE)
				{
					long gamepad = player->controller_index;
					if (gamepad != NONE && voice_port_can_talk(gamepad))
						result = true;
				}
				break;

			// The zoom hint requires a free offhand and a weapon with zoom. An idle weapon needs at least two
			// levels because the step after level zero is NONE with just one. While a magazine is busy the step
			// stays at level zero, so a weapon with one level passes then.
			case _hint_zoom:
				if (!motion_sensor_enemy_nearby(local_index) &&
					player_hint_get_weapon(player, false, g_object_headers->data) != NONE &&
					player_hint_get_weapon(player, true, g_object_headers->data) == NONE &&
					weapon_has_zoom(player_hint_get_weapon(player, false, g_object_headers->data)) &&
					weapon_get_next_zoom_level(player_hint_get_weapon(player, false, g_object_headers->data), 0) != NONE)
				{
					result = true;
					if (HINT_FIELD(long, current_hint_index) != _hint_zoom)
						HINT_FIELD(byte, goal_initialized) = false;
				}
				break;

			// Check for a boarding opportunity while the player is outside a seat.
			case _hint_board_vehicle:
				if (motion_sensor_enemy_vehicle_outside_front_cone(local_index) && unit->parent_seat_index == NONE)
					result = true;
				break;

			// Offer a reload at half a magazine or less if there are rounds in reserve.
			case _hint_reload:
				if (!motion_sensor_enemy_nearby(local_index) &&
					player_hint_get_weapon(player, false, g_object_headers->data) != NONE)
				{
					s_weapon_status status;
					weapon_get_status(player_hint_get_weapon(player, false, g_object_headers->data), &status);
					if (status.magazine_count > 0 && status.magazines[_first_magazine].magazine_capacity != 0 &&
						status.magazines[_first_magazine].loaded_round_count * 2 <=
							status.magazines[_first_magazine].magazine_capacity &&
						status.magazines[_first_magazine].reserve_capacity != 0 &&
						status.magazines[_first_magazine].reserve_round_count > 0)
						result = true;
				}
				break;
			case _hint_fire_second_weapon:
				if (player_hint_get_weapon(player, true, g_object_headers->data) != NONE &&
					weapon_has_ammunition(player_hint_get_weapon(player, true, g_object_headers->data)))
					result = true;
				break;

			// The vehicle tag selects which control prompts apply.
			case _hint_vehicle_3_fire:
			case _hint_vehicle_3_boost:
				if (player_drives_vehicle_for_hint(unit_index, _vehicle_hint_fire_and_boost, false))
					result = true;
				break;
			case _hint_vehicle_1_offhand_trigger:
				if (player_drives_vehicle_for_hint(unit_index, _vehicle_hint_offhand_trigger, false))
					result = true;
				break;
			case _hint_vehicle_4_boost:
			case _hint_vehicle_4_b_button:
			case _hint_vehicle_4_trick:
				if (player_drives_vehicle_for_hint(unit_index, _vehicle_hint_tricks, false))
					result = true;
				break;

			// Both start below a quarter shield, the recharge hint only while the shield recharges. From a quarter
			// up, only the hint that is current stays eligible: the low shield hint if the recharge hint is
			// complete, the recharge hint for as long as the shield still recharges.
			case _hint_low_shield:
				if (unit->shield_vitality < k_hint_low_shield ||
					(HINT_FIELD(long, current_hint_index) == _hint_low_shield &&
					player_hint_is_complete(local_index, _hint_shield_recharging)))
					result = true;
				break;
			case _hint_shield_recharging:
				if ((bool)(((dword)unit->vitality_flags_word >> (long)_damage_object_flag_shield_recharging_bit) & 1))
					if (unit->shield_vitality < k_hint_low_shield ||
						HINT_FIELD(long, current_hint_index) == _hint_shield_recharging)
						result = true;
				break;

			// Three releases of the use button at one target suggest that the player taps it instead of holding it.
			// The second weapon hint counts weapon switch requests instead.
			case _hint_use_device:
				if (HINT_FIELD(word, interaction.type) == _interaction_control &&
					HINT_FIELD(word, interaction.release_count) >= k_hint_release_threshold)
					result = true;
				break;
			case _hint_enter_vehicle:
				if (HINT_FIELD(word, interaction.type) == _interaction_available_seat &&
					HINT_FIELD(word, interaction.release_count) >= k_hint_release_threshold)
				{
					s_object_common_datum *target = (s_object_common_datum *)object_try_get(
						state->interaction.object_index, k_object_vehicle_flag);
					if (target && ((s_vehicle_tag_definition const *)g_tag_instances[
						target->definition_index & k_tag_index_mask].bytes)->hint_type != _vehicle_hint_none)
						result = true;
				}
				break;
			case _hint_take_weapon:
				if (HINT_FIELD(word, interaction.type) == _interaction_weapon &&
					((HINT_FIELD(word, interaction.target_value) & k_interaction_pickup_flag) ||
					 (HINT_FIELD(word, interaction.target_value) & k_interaction_swap_flag)) &&
					HINT_FIELD(word, interaction.release_count) >= k_hint_release_threshold)
					result = true;
				break;
			case _hint_take_second_weapon:
				if (HINT_FIELD(word, interaction.type) == _interaction_weapon &&
					(HINT_FIELD(byte, interaction.target_value) & k_hint_second_hand_flags) &&
					state->weapon_switch_count >= k_hint_switch_threshold)
					result = true;
				break;
			case _hint_unused_3:
				break;
			case _hint_unused_19:
				break;
			}
		}
	}
	return result;
}

// Tests whether the local player has met the hint's goal. A look, movement or zoom hold goal can be met only
// while its hint is current. The first test of such a goal records its starting values and returns false.
// Each later zoom hold test counts one tick while zoomed in. A kill can satisfy its goal only once.
// Meeting a scripted hint clears only its own pending request.
// @retail 0x1e83c0
bool player_hint_has_met_goal(long local_index, long type)
{
	s_player_hint_state *state = &g_player_hint_globals->players[local_index];
	byte *hint_bytes = (byte *)state;
	bool result = false;
	long player_index = local_index == NONE ? NONE : g_local_player_assignments->players_by_user[local_index];
	if (player_index != NONE)
	{
		s_player_datum *player = PLAYER_DATUM_AT(player_index);
		long unit_index = player->unit_index;
		if (unit_index != NONE)
		{
			s_unit_record *unit = UNIT_RECORD_AT(unit_index);
			switch (type)
			{
			// Measure from the first goal test. A turn of more than ten degrees on either axis counts.
			case _hint_look_while_driving:
				if (HINT_FIELD(long, current_hint_index) == _hint_look_while_driving)
				{
					if (!HINT_FIELD(byte, goal_initialized))
					{
						HINT_FIELD(point2f, start_angles) = HINT_FIELD(point2f, action.facing_yaw);
						state->goal_initialized = true;
					}
					else
					{
						real yaw = HINT_FIELD(real, action.facing_yaw) - HINT_FIELD(real, start_yaw);
						real pitch = HINT_FIELD(real, action.facing_pitch) - HINT_FIELD(real, start_pitch);
						if (yaw > k_unit_half_turn)
							yaw -= k_unit_full_turn;
						if (yaw < -k_unit_half_turn)
							yaw += k_unit_full_turn;
						if (fabs(yaw) > k_hint_look_angle || fabs(pitch) > k_hint_look_angle)
							result = true;
					}
				}
				break;

			// Use world positions because a seated driver's unit position stays relative to the vehicle.
			case _hint_drive:
				if (HINT_FIELD(long, current_hint_index) == _hint_drive)
				{
					if (!HINT_FIELD(byte, goal_initialized))
					{
						object_get_world_position(unit_index, &HINT_FIELD(point3f, start_position));
						state->goal_initialized = true;
					}
					else
					{
						point3f point;
						object_get_world_position(unit_index, &point);
						real x = HINT_FIELD(real, start_position.x) - point.x;
						real y = state->start_position.y - point.y;
						real z = state->start_position.z - point.z;
						if (z * z + y * y + x * x > k_hint_move_distance_squared)
							result = true;
					}
				}
				break;

			// Looking on foot uses the same yaw and pitch thresholds as looking while driving.
			case _hint_look_on_foot:
				if (HINT_FIELD(long, current_hint_index) == _hint_look_on_foot)
				{
					if (!HINT_FIELD(byte, goal_initialized))
					{
						HINT_FIELD(point2f, start_angles) = HINT_FIELD(point2f, action.facing_yaw);
						state->goal_initialized = true;
					}
					else
					{
						real yaw = HINT_FIELD(real, action.facing_yaw) - HINT_FIELD(real, start_yaw);
						real pitch = HINT_FIELD(real, action.facing_pitch) - HINT_FIELD(real, start_pitch);
						if (yaw > k_unit_half_turn)
							yaw -= k_unit_full_turn;
						if (yaw < -k_unit_half_turn)
							yaw += k_unit_full_turn;
						if (fabs(yaw) > k_hint_look_angle || fabs(pitch) > k_hint_look_angle)
							result = true;
					}
				}
				break;

			// Measure walking from the unit's own position. This is a world position while the unit
			// has no parent. The goal test keeps using it even if the player enters a vehicle.
			case _hint_walk:
				if (HINT_FIELD(long, current_hint_index) == _hint_walk)
				{
					if (!HINT_FIELD(byte, goal_initialized))
					{
						HINT_FIELD(point3f, start_position) = unit->position;
						state->goal_initialized = true;
					}
					else
					{
						point3f point = unit->position;
						real x = HINT_FIELD(real, start_position.x) - point.x;
						real y = state->start_position.y - point.y;
						real z = state->start_position.z - point.z;
						if (z * z + y * y + x * x > k_hint_move_distance_squared)
							result = true;
					}
				}
				break;
			case _hint_end_zoom:
				if (unit_current_magnification_step(unit_index) == NONE)
					result = true;
				break;

			// Both turns must pass twenty degrees from the same starting yaw.
			case _hint_look_both_ways:
				if (HINT_FIELD(long, current_hint_index) == _hint_look_both_ways)
				{
					if (!HINT_FIELD(byte, goal_initialized))
					{
						HINT_FIELD(byte, turned_negative) = false;
						HINT_FIELD(byte, turned_positive) = false;
						HINT_FIELD(real, start_yaw) = HINT_FIELD(real, action.facing_yaw);
						state->goal_initialized = true;
					}
					else
					{
						real delta = player_hint_angle_delta(HINT_FIELD(real, action.facing_yaw), HINT_FIELD(real, start_yaw));
						if (delta < -k_hint_turn_each_way)
							state->turned_negative = true;
						if (delta > k_hint_turn_each_way)
							state->turned_positive = true;
						if (state->turned_positive && state->turned_negative)
							result = true;
					}
				}
				break;

			// An exit request in the last second counts even if it failed.
			case _hint_leave_seat:
				if (player_request_is_recent(state->requests, _unit_request_vehicle_exit, g_game_time_globals->ticks_per_second))
					result = true;
				break;
			case _hint_weapon_kill:
				if (state->weapon_kill_ticks > 0)
				{
					result = true;
					state->weapon_kill_ticks = 0;
				}
				break;
			case _hint_melee_kill:
				if (state->melee_kill_ticks > 0)
				{
					result = true;
					state->melee_kill_ticks = 0;
				}
				break;

			// Both toggle hints ask for the light or camouflage button.
			case _hint_toggle:
				if (HINT_FIELD(byte, action.low_buttons) & (1 << (long)_input_light_bit))
				{
					result = true;
					state->pending_hint_flags &= ~(long)k_hint_request_toggle;
				}
				break;
			case _hint_crouch:
				if (HINT_FIELD(byte, action.low_buttons) & (1 << (long)_input_crouch_bit))
				{
					result = true;
					state->pending_hint_flags &= ~(long)k_hint_request_crouch;
				}
				break;
			case _hint_priority_toggle:
				if (HINT_FIELD(byte, action.low_buttons) & (1 << (long)_input_light_bit))
				{
					result = true;
					state->pending_hint_flags &= ~(long)k_hint_request_priority_toggle;
				}
				break;
			case _hint_grenade_kill:
				if (state->grenade_kill_ticks > 0)
				{
					result = true;
					state->grenade_kill_ticks = 0;
				}
				break;

			// Check the physical buttons only while team chat applies.
			case _hint_team_chat:
				if (g_current_game->game_mode == _game_mode_multiplayer && game_engine_is_team_game())
				{
					if (player->controller_index != NONE)
					{
						const s_input_controller_sample *input = input_current_buttons_and_sticks(player->controller_index_low);
						if (input && (input->all_button_frames_down[_gamepad_button_white] > 0 ||
							input->all_button_frames_down[_gamepad_button_pad_up] > 0))
							result = true;
					}
				}
				break;

			// Any break in zoom restarts the half-second hold.
			case _hint_zoom:
				if (HINT_FIELD(long, current_hint_index) == _hint_zoom)
				{
					if (!HINT_FIELD(byte, goal_initialized))
					{
						HINT_FIELD(byte, goal_initialized) = true;
						HINT_FIELD(long, zoom_ticks) = 0;
					}
					else
					{
						if (unit_current_magnification_step(unit_index) != NONE)
							++HINT_FIELD(long, zoom_ticks);
						else
							HINT_FIELD(long, zoom_ticks) = 0;
						if (state->zoom_ticks > g_game_time_globals->ticks_per_second / 2)
							result = true;
					}
				}
				break;

			// Boarding and entering use separate requests in the history.
			case _hint_board_vehicle:
				if (player_request_is_recent(state->requests, _unit_request_vehicle_board, g_game_time_globals->ticks_per_second))
					result = true;
				break;

			// A reload press counts while the main magazine has room.
			case _hint_reload:
				if (unit_inventory_weapon_index(player->unit_index,
					UNIT_RECORD_AT(player->unit_index)->weapon_slots[_unit_hand_primary]) != NONE)
				{
					s_weapon_status status;
					s_unit_record *current_unit = UNIT_RECORD_AT(player->unit_index);
					weapon_get_status(unit_inventory_weapon_index(player->unit_index,
						current_unit->weapon_slots[_unit_hand_primary]), &status);
					if (status.magazine_count > 0 && status.magazines[_first_magazine].magazine_capacity != 0 &&
						status.magazines[_first_magazine].loaded_round_count <
							status.magazines[_first_magazine].magazine_capacity &&
						(unit->input_buttons & k_unit_reload_button))
						result = true;
				}
				break;

			// Read the recorded action except for tricks, which the vehicle must actually perform.
			case _hint_fire_second_weapon:
				if (HINT_FIELD(dword, action.buttons) & (1 << (long)_input_offhand_primary_fire_bit))
					result = true;
				break;
			case _hint_vehicle_3_fire:
				if (HINT_FIELD(dword, action.buttons) & (1 << (long)_input_primary_fire_held_bit))
					result = true;
				break;
			case _hint_vehicle_4_trick:
				if (player_drives_vehicle_for_hint(unit_index, _vehicle_hint_tricks, false) &&
					vehicle_is_performing_trick(unit->parent_index))
					result = true;
				break;
			case _hint_vehicle_4_b_button:
				if (HINT_FIELD(dword, action.buttons) & (1 << (long)_input_non_multiplayer_b_button_bit))
					result = true;
				break;
			case _hint_vehicle_1_offhand_trigger:
				if (HINT_FIELD(dword, action.buttons) & (1 << (long)_input_offhand_trigger_14_bit))
					result = true;
				break;
			case _hint_vehicle_4_boost:
				if (HINT_FIELD(dword, action.buttons) & k_unit_boost_button)
					result = true;
				break;
			case _hint_vehicle_3_boost:
				if (HINT_FIELD(dword, action.buttons) & k_unit_boost_button)
					result = true;
				break;

			// Both shield prompts require a nearly full shield.
			case _hint_shield_recharging:
				if (unit->shield_vitality >= k_hint_full_shield)
					result = true;
				break;
			case _hint_low_shield:
				if (unit->shield_vitality >= k_hint_full_shield)
					result = true;
				break;

			// A request in the last second to use a device or enter a vehicle counts even if denied.
			// For weapons, check the hold bit that matches the tracked pickup or swap: the use button for the
			// main hand, the switch button for the second hand.
			case _hint_use_device:
				if (state->device_use_ticks > 0)
					result = true;
				break;
			case _hint_enter_vehicle:
				if (player_request_is_recent(state->requests, _unit_request_vehicle_entry, g_game_time_globals->ticks_per_second))
					result = true;
				break;
			case _hint_take_weapon:
				if (HINT_FIELD(word, interaction.type) == _interaction_weapon &&
					((HINT_FIELD(word, interaction.target_value) & k_interaction_pickup_flag) ||
					 (HINT_FIELD(word, interaction.target_value) & k_interaction_swap_flag)) &&
					HINT_FIELD(word, interaction.release_count) >= k_hint_release_threshold &&
					(HINT_FIELD(byte, action.low_flags) & (1 << (long)_interaction_use_held_bit)))
					result = true;
				break;
			case _hint_take_second_weapon:
				if (HINT_FIELD(word, interaction.type) == _interaction_weapon &&
					(HINT_FIELD(byte, interaction.target_value) & k_hint_second_hand_flags) &&
					(HINT_FIELD(byte, action.low_flags) & (1 << (long)_interaction_switch_held_bit)))
					result = true;
				break;
			case _hint_unused_3:
				break;
			case _hint_unused_19:
				break;
			}
		}
	}
	return result;
}
