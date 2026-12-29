// @flags /O1 /arch:SSE /Gr
/* The HUD offers actions for nearby objects, suggests a weapon change and reports pickups.
   Each local view draws its own prompts, messages and markers.
   Start at hud_draw_for_current_player, near the end. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "units.h"
#include "player_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "player_control_gamepad_input.h"
#include "vehicle_tag_definition.h"
#include "x87_round.h"
#include "object_markers.h"
#include "data_array.h"
#include "view_context_storage.h"
#include "hud_prompts_and_item_messages.h"
#include "new_hud_state_and_layouts.h"
#include "hud_message_display.h"
#include "local_player_lookup.h"
#include "unit_weapon_queries.h"
#include "unit_object_type.h"
#include "weapons.h"
#include "weapon_status.h"
#include "player_lifecycle.h"
#include "game_loop.h"
#include "player_interaction.h"
#include "object_queries.h"
#include "device_control.h"
#include "game_engine_shared_rules.h"
#include "camera_modes.h"
#include "hud_scripted_waypoints.h"
#include "new_hud_frame.h"
#include "matrix_products.h"
#include "render_light_setup.h"
#include "interface.h"
#include "bitmap_tag_lookups.h"
#include "render_device.h"
#include "interface_quads.h"
#include "cutscene_state.h"
#include "game_allegiances.h"
#include "render_view_records.h"

// Returns true if the HUD counts the weapon as depleted when deciding whether to suggest another one.
// The first magazine must have capacity but no loaded or reserve rounds. Reserve capacity does not matter.
// A fully spent battery also counts as depleted, regardless of the magazine.
// @retail 0x1916dc
bool weapon_status_is_depleted(s_weapon_status const *status)
{
	bool depleted = false;

	if (status->magazine_count > 0 && status->magazines[0].magazine_capacity != 0 &&
		status->magazines[0].loaded_round_count == 0 && status->magazines[0].reserve_round_count == 0)
		depleted = true;

	if (status->battery_used_fraction == 1.0f)
		depleted = true;

	return depleted;
}

/* Adds one item to the count in the player's pickup message, as a grenade pickup does.
   The new total can change the message to its plural form. */
// @retail 0x191e51
void __stdcall hud_message_item_announce_single(long definition_index, long local_player_index)
{
	if (local_player_index != NONE)
	{
		s_item_definition *definition =
			(s_item_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
		word text[k_hud_message_text_length];
		word plural_text[k_hud_message_text_length];

		text[0] = 0;
		plural_text[0] = 0;
		hud_get_message_text(definition->singular_message, text);
		hud_get_message_text(definition->plural_message, plural_text);
		hud_message_add_count(local_player_index, text, plural_text, 1);
	}
}

/* Adds the quantity picked up to the player's item message and selects the singular or plural text.
   Ammunition pickups add the number of rounds the weapon receives. */
// @retail 0x191ec4
void __stdcall hud_message_item_announce_quantity(long local_player_index, long definition_index, short count)
{
	if (local_player_index != NONE)
	{
		s_item_definition *definition =
			(s_item_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
		word text[k_hud_message_text_length];
		word plural_text[k_hud_message_text_length];

		text[0] = 0;
		plural_text[0] = 0;
		hud_get_message_text(definition->singular_message, text);
		hud_get_message_text(definition->plural_message, plural_text);
		hud_message_add_count(local_player_index, text, plural_text, count);
	}
}

// Ends the count of an item in the player's pickup message. The old total stays visible, but the next
// pickup starts a new count.
// @retail 0x191f3a
void __stdcall hud_message_expire_item_count(long local_player_index, long definition_index)
{
	if (local_player_index != NONE)
	{
		s_item_definition *definition =
			(s_item_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
		word text[k_hud_message_text_length];
		word plural_text[k_hud_message_text_length];

		text[0] = 0;
		plural_text[0] = 0;
		hud_get_message_text(definition->singular_message, text);
		hud_get_message_text(definition->plural_message, plural_text);
		hud_message_expire_count(local_player_index, text, plural_text);
	}
}

// Tells a player what item was picked up, without a count.
// @retail 0x191fab
void __stdcall hud_message_show_item_pickup(long definition_index, long local_player_index)
{
	if (local_player_index != NONE)
	{
		s_item_definition *definition =
			(s_item_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;

		hud_message_queue_string_id(local_player_index, definition->message);
	}
}

/* An object prompt adds an action key to the low 16 bits of the object index. The fallback
   pickup prompt uses the low bits alone. Respawn keys stand alone. A change of key restarts the flash.
   The HUD has a key and text for _respawn_blocked_unused, but nothing sets that reason. */
enum e_hud_prompt_key
{
	k_prompt_key_respawn_blocked_by_unit = 0x1,
	k_prompt_key_respawn_blocked_by_enemies = 0x2,
	k_prompt_key_respawn_blocked_by_airborne_teammate = 0x4,
	k_prompt_key_respawn_blocked_unused = 0x8,
	k_prompt_key_switch_weapon = 0x10,
	k_prompt_key_pickup_or_second_hand = 0x20,
	k_prompt_key_swap_or_second_hand = 0x40,
	k_prompt_key_second_hand = 0x80,
	k_prompt_key_pickup = 0x100,
	k_prompt_key_swap = 0x200,
	k_prompt_key_control = 0x400,
	k_prompt_key_seat = 0x800,
	k_prompt_key_flip_vehicle = 0x1000,
	k_prompt_key_trade = 0x4000,
	k_prompt_key_board = 0x8000,
	k_prompt_key_board_with_grenade = 0x10000
};

/* Respawn message handles. The high byte holds the string length and the low three bytes hold its table index. */
enum
{
	_hud_string_respawn_blocked_by_unit = 0x1a0006a6,
	_hud_string_respawn_blocked_by_enemies = 0x1a0006a7,
	_hud_string_respawn_blocked_by_airborne_teammate = 0x1a0006a8,
	_hud_string_respawn_blocked_unused = 0x1b0006a9
};

/* Where the interaction target of the first user lies in the player controls. */
enum
{
	k_player_control_target_offset = offsetof(s_player_control_globals_view, entries) +
		offsetof(s_player_control_action_state, interaction_targets)
};

// Returns the object record for a prompt target or a weapon.
// Inlining the pool expression by hand changes the code of the prompt switch.
static __forceinline s_object_common_datum *hud_prompt_get_object(long index)
{
	return OBJECT_DATUM_AT(index);
}

// Returns the tag data. The action determines whether it describes an item, a unit or a vehicle.
static __forceinline byte *hud_prompt_get_object_definition(long index)
{
	return g_tag_instances[hud_prompt_get_object(index)->definition_index & k_tag_index_mask].bytes;
}

// Chooses the prompt for what the player can do now. Some respawn delays leave the prompt unchanged. The current
// interaction target selects the prompt. Without a target, seat actions take precedence over a weapon change,
// which requires every held weapon to be depleted.
// @retail 0x19188c
void hud_update_action_prompt(long user_index)
{
	// Keep the returned index in a stack slot for the player lookup.
	long const &player_index = player_get_index(user_index);
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	// The shared respawn reason follows the local assignments in s_players_globals.
	short respawn_block_reason = ((s_players_globals *)g_local_player_assignments)->respawn_block_reason;
	// The user's s_player_control_action_state holds the interaction target in interaction_targets.reference.
	// The HUD reaches it by byte offset to match the original's code.
	s_target_candidate *candidate = (s_target_candidate *)((byte *)g_player_control_globals +
		user_index * sizeof(s_player_control_view) + k_player_control_target_offset);

	// While the player waits to respawn, only the reason for the delay can supply a prompt.
	if (respawn_block_reason != _respawn_clear && player->unit_index == NONE)
	{
		switch (respawn_block_reason)
		{
		case _respawn_blocked_by_unit:
			hud_prompt_set_from_string(user_index, _hud_string_respawn_blocked_by_unit,
				k_prompt_key_respawn_blocked_by_unit, g_hud_tag_settings->prompt_sound);
			break;
		case _respawn_blocked_by_enemies:
			hud_prompt_set_from_string(user_index, _hud_string_respawn_blocked_by_enemies,
				k_prompt_key_respawn_blocked_by_enemies, g_hud_tag_settings->prompt_sound);
			break;
		case _respawn_blocked_by_airborne_teammate:
			hud_prompt_set_from_string(user_index, _hud_string_respawn_blocked_by_airborne_teammate,
				k_prompt_key_respawn_blocked_by_airborne_teammate, g_hud_tag_settings->prompt_sound);
			break;
		case _respawn_blocked_unused:
			hud_prompt_set_from_string(user_index, _hud_string_respawn_blocked_unused,
				k_prompt_key_respawn_blocked_unused, g_hud_tag_settings->prompt_sound);
			break;
		}
		return;
	}

	// With nothing in reach, check what the player can do from the current seat.
	if (candidate->priority == _interaction_none)
	{
		long unit_index = player->unit_index;
		if (unit_index == NONE)
		{
			hud_prompt_set_visible(user_index, false);
		}
		else
		{
			long primary = unit_inventory_weapon_index(player->unit_index,
				((s_unit_record *)hud_prompt_get_object(player->unit_index))->primary_weapon_slot);
			long secondary = unit_inventory_weapon_index(player->unit_index,
				((s_unit_record *)hud_prompt_get_object(player->unit_index))->secondary_weapon_slot);
			long message = 0;
			s_unit_record *unit = (s_unit_record *)hud_prompt_get_object(unit_index);
			bool allow_weapon_switch = true;

			// Steering or controlling a gun blocks the weapon suggestion. Boarding takes priority.
			if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
			{
				s_unit_definition *parent = (s_unit_definition *)hud_prompt_get_object_definition(unit->parent_index);
				s_unit_seat_definition *seat =
					(s_unit_seat_definition *)parent->unit.seats.address + unit->parent_seat_index;
				dword flags = seat->flag_bits;
				allow_weapon_switch = !((bool)((flags >> _seat_controls_weapon_bit) & 1) ||
					(bool)((flags >> _seat_steer_bit) & 1));
				if ((bool)((flags >> _seat_boarding_bit) & 1))
				{
					if (unit_grenades_left_of_type(unit_index, unit_get_selected_grenade_type(unit_index)) > 0 &&
						seat->grenade_marker_name)
					{
						s_object_marker marker;
						if (object_find_markers(unit->parent_index, seat->grenade_marker_name, &marker, 1, false) == 1)
							message = seat->grenade_message;
					}
					long seat_message = seat->boarding_message;
					if (message)
					{
						hud_prompt_set_from_string(user_index, message,
							(unit->parent_index & k_object_pool_index_mask) + k_prompt_key_board_with_grenade,
								g_hud_tag_settings->alternate_prompt_sound);
						return;
					}
					if (seat_message)
					{
						hud_prompt_set_from_string(user_index, seat_message,
							(unit->parent_index & k_object_pool_index_mask) + k_prompt_key_board,
								g_hud_tag_settings->alternate_prompt_sound);
						return;
					}
				}
			}

			// Offer the first usable spare when every held weapon has run out.
			if (primary != NONE && allow_weapon_switch)
			{
				// One buffer takes the status of each weapon in turn.
				byte status[sizeof(s_weapon_status)];
				weapon_get_status(primary, (s_weapon_status *)status);
				bool depleted = weapon_status_is_depleted((s_weapon_status *)status);
				if (secondary != NONE)
				{
					weapon_get_status(secondary, (s_weapon_status *)status);
					depleted = depleted && weapon_status_is_depleted((s_weapon_status *)status);
				}
				if (depleted)
				{
					for (long i = 0; i < k_unit_weapon_slot_count; i++)
					{
						long weapon = unit->weapon_object_indices[i];
						if (weapon != NONE && weapon != primary && weapon != secondary)
						{
							weapon_get_status(weapon, (s_weapon_status *)status);
							if (!weapon_status_is_depleted((s_weapon_status *)status))
							{
								hud_prompt_set_from_string(user_index,
									((s_item_definition *)hud_prompt_get_object_definition(weapon))->switch_prompt,
									(weapon & k_object_pool_index_mask) + k_prompt_key_switch_weapon,
										g_hud_tag_settings->alternate_prompt_sound);
								return;
							}
						}
					}
				}
			}
			hud_prompt_set_text(user_index, (word const *)L"", NONE, NONE);
			hud_prompt_set_visible(user_index, false);
		}
		return;
	}

	// The target carries a seat index for entry and hand flags for pickups.
	switch (candidate->priority)
	{
	case _interaction_flip_vehicle:
		if (player_interaction_target_has_type(candidate, k_object_vehicle_flag))
		{
			long object_index = candidate->object_index;
			hud_prompt_set_from_string(user_index,
				((s_vehicle_tag_definition *)hud_prompt_get_object_definition(object_index))->flip_prompt,
				(object_index & k_object_pool_index_mask) + k_prompt_key_flip_vehicle, g_hud_tag_settings->prompt_sound);
		}
		break;
	case _interaction_friendly_occupied_seat:
	case _interaction_available_seat:
	case _interaction_boarding_seat:
		if (player_interaction_target_has_type(candidate, k_object_unit_mask))
		{
			long object_index = candidate->object_index;
			s_unit_definition *definition = (s_unit_definition *)hud_prompt_get_object_definition(object_index);
			long seat_index = candidate->seat_index;
			long message = 0;
			if (seat_index >= 0 && seat_index < definition->unit.seats.count)
				message = ((s_unit_seat_definition *)definition->unit.seats.address)[seat_index].entry_message;
			hud_prompt_set_from_string(user_index, message,
				(object_index & k_object_pool_index_mask) + k_prompt_key_seat, g_hud_tag_settings->prompt_sound);
		}
		break;
	case _interaction_control:
		if (player_interaction_target_has_type(candidate, k_object_control_flag))
		{
			long object_index = candidate->object_index;
			long message = control_get_prompt_text(object_index);
			if (message)
				hud_prompt_set_from_string(user_index, message,
					(object_index & k_object_pool_index_mask) + k_prompt_key_control, g_hud_tag_settings->prompt_sound);
		}
		break;
	// An ally offers the weapon in its primary hand for trade.
	case _interaction_trade_weapons:
		if (object_try_get(candidate->object_index, k_object_unit_mask))
		{
			long weapon = unit_inventory_weapon_index(candidate->object_index,
				((s_unit_record *)hud_prompt_get_object(candidate->object_index))->primary_weapon_slot);
			if (weapon != NONE)
			{
				long message = ((s_item_definition *)hud_prompt_get_object_definition(weapon))->trade_prompt;
				if (message && message != NONE)
					hud_prompt_set_from_string(user_index, message,
						(candidate->object_index & k_object_pool_index_mask) + k_prompt_key_trade, g_hud_tag_settings->prompt_sound);
			}
		}
		break;
	// A second hand changes both the text and the sound of the pickup prompt.
	case _interaction_weapon:
	case _interaction_objective_weapon:
		if (player_interaction_target_has_type(candidate, k_object_weapon_flag))
		{
			long object_index = candidate->object_index;
			dword flags = candidate->flags;
			/* The texts are read by their offsets to match the original's code. The two hand choices select one of
			   five item prompts. */
			byte *definition = hud_prompt_get_object_definition(object_index);
			long message;
			long prompt_key = object_index & k_object_pool_index_mask;
			long sound_tag_index = NONE;
			if (!(flags & (k_interaction_second_hand_pickup_flag | k_interaction_second_hand_swap_flag)))
			{
				bool has_sound = true;
				if (flags & k_interaction_pickup_flag)
				{
					message = *(long *)(definition + offsetof(s_item_definition, pickup_prompt));
					prompt_key += k_prompt_key_pickup;
				}
				else if (flags & k_interaction_swap_flag)
				{
					message = *(long *)(definition + offsetof(s_item_definition, swap_prompt));
					prompt_key += k_prompt_key_swap;
				}
				else
				{
					// With no hand action flagged, the pickup prompt stays silent.
					message = *(long *)(definition + offsetof(s_item_definition, pickup_prompt));
					has_sound = false;
				}
				if (has_sound)
					sound_tag_index = g_hud_tag_settings->prompt_sound;
			}
			else
			{
				// The main hand determines which offhand prompt appears.
				if (flags & k_interaction_pickup_flag)
				{
					message = *(long *)(definition + offsetof(s_item_definition, pickup_or_second_hand_prompt));
					prompt_key += k_prompt_key_pickup_or_second_hand;
					sound_tag_index = g_hud_tag_settings->alternate_prompt_sound;
				}
				else if (flags & k_interaction_swap_flag)
				{
					message = *(long *)(definition + offsetof(s_item_definition, swap_or_second_hand_prompt));
					prompt_key += k_prompt_key_swap_or_second_hand;
					sound_tag_index = g_hud_tag_settings->alternate_prompt_sound;
				}
				else
				{
					message = *(long *)(definition + offsetof(s_item_definition, second_hand_prompt));
					prompt_key += k_prompt_key_second_hand;
					sound_tag_index = g_hud_tag_settings->alternate_prompt_sound;
				}
			}
			hud_prompt_set_from_string(user_index, message, prompt_key, sound_tag_index);
		}
		break;
	}
}

void hud_draw_teammate_markers(long local_player_index);

/* The place of the teammate marker in the interface tag list of the globals tag. */
enum { _interface_tag_teammate_marker = 9 };

/* The marker stands this far above the head, in world units. */
#define k_teammate_marker_height 0.3f

// The marker is cropped from the top. The crop grows within the first hundredth of the depth range, then stays the
// same. The lower half always remains, along with at least 7.5 percent of the upper half.
#define k_teammate_marker_depth_scale 100.0f
#define k_teammate_marker_least_fraction 0.075f

// Draws the marker over a teammate's head. Its visible height shrinks with depth in the camera view.
// @retail 0x191fd8
void hud_draw_teammate_marker(long player_index)
{
	s_camera const *camera = &g_render_view_storage.projection.camera;
	// Projection uses the view fields at the start of camera storage.
	s_view const *view = (s_view const *)&g_render_view_storage.camera;
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	point3f position, camera_space_position;
	point2f projected;
	unit_locate_head(player->unit_index, &position);
	position.z += k_teammate_marker_height;
	// The first transform in the projection takes the head position into camera space.
	transform4x3f_apply_point((transform4x3f const *)camera, &position, &camera_space_position);
	if (render_project_point_to_screen(camera, NULL, (vector3f const *)&camera_space_position, &projected, view))
	{
		// The first frame of the first sequence.
		s_bitmap_element *bitmap =
			bitmap_tag_get_sequence_bitmap(interface_globals_tag_at(_interface_tag_teammate_marker), 0, 0);
		if (bitmap_request_texture((s_bitmap_view *)bitmap, 0.0f))
		{
			short_point2d screen;
			screen.x = (short)(real_to_long(projected.x) - g_render_view_storage.camera.left);
			screen.y = (short)(real_to_long(projected.y) - g_render_view_storage.camera.top);
			real fraction = 1.0f - ((-camera_space_position.z - g_render_view_storage.camera.near_distance) *
				k_teammate_marker_depth_scale) /
				(g_render_view_storage.camera.far_distance - g_render_view_storage.camera.near_distance);
			if (fraction < k_teammate_marker_least_fraction)
				fraction = k_teammate_marker_least_fraction;
			else if (fraction > 1.0f)
				fraction = 1.0f;
			{
				box2f bounds = { 0.0f, 1.0f, (1.0f - fraction) * 0.5f, 1.0f };
				// At full size, without a turn and opaque.
				bitmap_draw_about_origin(bitmap, &screen, &bounds, 1.0f, 0.0f, 1.0f);
			}
		}
	}
}

// Draws the HUD for the current local view. Two flags of g_hud_visibility_flags apply to a player with a visible HUD.
// With draw_prompt_and_markers the prompt updates in any view, but only first person or following views with a unit
// draw markers.
// With draw_messages the prompt is drawn with the messages.
// The new HUD (the layout widgets for units, seats, weapons and scores) always follows and checks its own visibility.
// @retail 0x1917eb
void hud_draw_for_current_player(void)
{
	long local_player_index = g_render_view_storage.view_context.local_user;
	long player_index = player_get_index(local_player_index);
	if (player_index != NONE && game_engine_hud_is_visible(player_index))
	{
		short view_type = (short)camera_get_view_type(local_player_index);
		if (g_hud_visibility_flags->draw_prompt_and_markers)
		{
			bool draw_markers = false;
			if (view_type != _camera_view_other && view_type != _camera_view_scripted &&
				PLAYER_DATUM_AT(player_index)->unit_index != NONE)
				draw_markers = true;
			hud_update_action_prompt(local_player_index);
			if (draw_markers)
			{
				hud_draw_teammate_markers(g_render_view_storage.view_context.local_user);
				hud_nav_points_draw(g_render_view_storage.view_context.local_user);
			}
		}
		if (g_hud_visibility_flags->draw_messages)
			hud_draw_player_messages(g_render_view_storage.view_context.local_user);
	}
	new_hud_render_current_view();
}

// Draws markers over the other members of the viewer's team who have units.
// Markers appear only in the campaign and outside cutscenes. The viewer has no marker.
// @retail 0x192129
void hud_draw_teammate_markers(long local_player_index)
{
	long player_index = player_get_index(local_player_index);
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	if (g_current_game->game_mode == _game_mode_campaign_level && !cutscene_is_playing())
	{
		s_data_datum_iterator iterator;
		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (data_datum_iterator_next(&iterator))
		{
			s_player_datum *other = (s_player_datum *)iterator.datum;
			bool is_opponent;
			// The second campaign check matches the original's code. Campaign compares team bytes directly.
			if (g_current_game->game_mode == _game_mode_campaign_level)
				is_opponent = other->team_byte != player->team_byte;
			else
				is_opponent = game_engine_is_opposing_team((signed char)other->team_byte,
					(signed char)player->team_byte);
			if (iterator.datum_index != player_index && !is_opponent && other->unit_index != NONE)
				hud_draw_teammate_marker(iterator.datum_index);
		}
	}
}
