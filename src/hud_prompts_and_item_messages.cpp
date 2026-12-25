// @flags /O1 /arch:SSE /Gr
/* The HUD offers actions for nearby objects, suggests a weapon change and reports pickups.
   Each local view draws its own prompts, messages and markers. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "units.h"
#include "player_datum.h"
#include "unit_record.h"
#include "camera_storage.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_markers.h"
#include "data_array.h"

#include "projection_storage.h"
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
#include "biped_airborne.h"

// Depletion means an empty battery or a first magazine with capacity and no rounds loaded or in reserve.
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

/* The texts of an item's tag. The first five are prompts for a weapon that lies in reach: to take it or to swap
   for it with the main hand, the same when the other hand could take it too, and for the other hand alone. The
   next three report a pickup, two of them for pickups that accumulate. switch_prompt offers a spare weapon, and
   trade_prompt the weapon of an ally. */
struct s_item_message_definition
{
	byte unknown00[0xcc];
	long pickup_prompt;
	long swap_prompt;
	long pickup_or_second_hand_prompt;
	long swap_or_second_hand_prompt;
	long second_hand_prompt;
	long message;
	long singular_message;
	long plural_message;
	long switch_prompt;
	long trade_prompt;
};
CHECK_OFFSET(s_item_message_definition, message, 0xe0);
CHECK_OFFSET(s_item_message_definition, trade_prompt, 0xf0);

/* A grenade pickup adds one to the total and can change the message to its plural form. */
// @retail 0x191e51
void __stdcall hud_message_item_announce_single(long definition_index, long player_index)
{
	if (player_index != NONE)
	{
		s_item_message_definition *definition = (s_item_message_definition *)g_tag_instances[definition_index & 0xffff].bytes;
		word text[k_hud_message_text_length];
		word plural_text[k_hud_message_text_length];

		text[0] = 0;
		plural_text[0] = 0;
		hud_get_message_text(definition->singular_message, text);
		hud_get_message_text(definition->plural_message, plural_text);
		hud_message_add_count(player_index, text, plural_text, 1);
	}
}

/* Ammunition pickups add the number of rounds taken from the other weapon. */
// @retail 0x191ec4
void __stdcall hud_message_item_announce_quantity(long player_index, long definition_index, short count)
{
	if (player_index != NONE)
	{
		s_item_message_definition *definition = (s_item_message_definition *)g_tag_instances[definition_index & 0xffff].bytes;
		word text[k_hud_message_text_length];
		word plural_text[k_hud_message_text_length];

		text[0] = 0;
		plural_text[0] = 0;
		hud_get_message_text(definition->singular_message, text);
		hud_get_message_text(definition->plural_message, plural_text);
		hud_message_add_count(player_index, text, plural_text, count);
	}
}

// The old total stays visible, but the next pickup starts a new count.
// @retail 0x191f3a
void __stdcall hud_message_expire_item_count(long player_index, long definition_index)
{
	if (player_index != NONE)
	{
		s_item_message_definition *definition = (s_item_message_definition *)g_tag_instances[definition_index & 0xffff].bytes;
		word text[k_hud_message_text_length];
		word plural_text[k_hud_message_text_length];

		text[0] = 0;
		plural_text[0] = 0;
		hud_get_message_text(definition->singular_message, text);
		hud_get_message_text(definition->plural_message, plural_text);
		hud_message_expire_count(player_index, text, plural_text);
	}
}

// @retail 0x191fab
void __stdcall hud_message_show_item_pickup(long definition_index, long player_index)
{
	if (player_index != NONE)
	{
		s_item_message_definition *definition = (s_item_message_definition *)g_tag_instances[definition_index & 0xffff].bytes;

		hud_message_queue_string_id(player_index, definition->message);
	}
}

/* What a player can do with the object in reach (s_target_candidate::priority). */
enum e_interaction_kind
{
	_interaction_none = 0,
	_interaction_weapon,
	_interaction_trade_weapons,
	_interaction_control,
	_interaction_first_seat_kind,
	_interaction_second_seat_kind,
	_interaction_third_seat_kind,
	_interaction_objective_weapon,
	_interaction_flip_vehicle
};

/* For a weapon, the flags tell which hand can take it or swap for it. */
enum e_interaction_weapon_flags
{
	k_interaction_pickup_flag = 1 << 0,
	k_interaction_swap_flag = 1 << 1,
	k_interaction_second_hand_pickup_flag = 1 << 2,
	k_interaction_second_hand_swap_flag = 1 << 3
};

/* The object in reach of a player. For a seat, the two bytes starting at flags hold its index. */
struct s_target_candidate
{
	short priority;
	byte flags;
	byte unknown03;
	long object_index;
};

/* Where the interaction target of the first local player lies in g_player_control_globals. */
enum { k_player_control_target_offset = 0x80 };

/* A prompt is known by the index of its object plus one of these. A new key starts the flash of the prompt
   anew. The keys of the respawn messages stand alone. */
enum e_hud_prompt_key
{
	k_prompt_key_respawn_blocked_by_unit = 0x1,
	k_prompt_key_respawn_blocked_by_enemies = 0x2,
	k_prompt_key_respawn_blocked_by_airborne_teammate = 0x4,
	k_prompt_key_respawn_blocked_7 = 0x8,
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

/* The values of s_players_globals::respawn_block_reason with a message of their own. Nothing sets the last. */
enum
{
	_respawn_blocked_by_unit = 4,
	_respawn_blocked_by_enemies,
	_respawn_blocked_by_airborne_teammate,
	_respawn_blocked_7
};

enum
{
	_hud_string_respawn_blocked_by_unit = 0x1a0006a6,
	_hud_string_respawn_blocked_by_enemies = 0x1a0006a7,
	_hud_string_respawn_blocked_by_airborne_teammate = 0x1a0006a8,
	_hud_string_respawn_blocked_7 = 0x1b0006a9
};

/* Bits of s_unit_seat_definition::flag_bits. */
enum
{
	_seat_can_steer_bit = 2,
	_seat_controls_weapon_bit = 3,
	_seat_is_boarding_seat_bit = 11
};

/* The prompt that offers to turn a vehicle over, in the vehicle's tag. */
enum { k_vehicle_flip_prompt_offset = 0x21c };

enum { k_weapon_slot_count = sizeof(((s_unit_record *)0)->weapon_object_indices) / sizeof(long) };

struct s_hud_prompt_object_header
{
	byte unknown00[8];
	byte *object;
};

static __forceinline byte *hud_prompt_get_object(long index)
{
	return ((s_hud_prompt_object_header *)g_object_headers->data)[index & 0xffff].object;
}
static __forceinline byte *hud_prompt_get_object_definition(long index)
{
	return g_tag_instances[((s_object_common_datum *)hud_prompt_get_object(index))->definition_index & 0xffff].bytes;
}

// Chooses the prompt for what the player can do now. A player who waits to respawn is told why. The current
// interaction target selects the prompt. Without a target, seat actions take precedence over a weapon change,
// which requires every held weapon to be depleted.
// @retail 0x19188c
void hud_update_action_prompt(long user_index)
{
	long const &player_index = player_get_index(user_index);
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	short respawn_block_reason = ((s_players_globals *)g_local_player_assignments)->respawn_block_reason;
	s_target_candidate *candidate = (s_target_candidate *)((byte *)g_player_control_globals + user_index * sizeof(s_player_control_view) + k_player_control_target_offset);
	if (respawn_block_reason != 0 && player->unit_index == NONE)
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
		case _respawn_blocked_7:
			hud_prompt_set_from_string(user_index, _hud_string_respawn_blocked_7,
				k_prompt_key_respawn_blocked_7, g_hud_tag_settings->prompt_sound);
			break;
		}
		return;
	}

	/* Nothing in reach: the actions of a boarding seat, or a change of weapon. */
	if (candidate->priority == _interaction_none)
	{
		long unit_index = player->unit_index;
		if (unit_index == NONE)
		{
			hud_prompt_set_visible(user_index, false);
		}
		else
		{
			long primary = unit_inventory_weapon_index(player->unit_index, ((s_unit_record *)hud_prompt_get_object(player->unit_index))->current_weapon_index);
			long secondary = unit_inventory_weapon_index(player->unit_index, ((s_unit_record *)hud_prompt_get_object(player->unit_index))->secondary_weapon_index);
			long message = 0;
			s_unit_record *unit = (s_unit_record *)hud_prompt_get_object(unit_index);
			bool allow_weapons = true;
			if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
			{
				s_unit_definition *parent = (s_unit_definition *)hud_prompt_get_object_definition(unit->parent_index);
				s_unit_seat_definition *seat = (s_unit_seat_definition *)parent->unit.seats.address + unit->parent_seat_index;
				dword flags = seat->flag_bits;
				allow_weapons = !((bool)((flags >> _seat_controls_weapon_bit) & 1) || (bool)((flags >> _seat_can_steer_bit) & 1));
				if ((bool)((flags >> _seat_is_boarding_seat_bit) & 1))
				{
					if (unit_grenades_left_of_type(unit_index, unit_get_selected_grenade_type(unit_index)) > 0 && seat->grenade_marker_name)
					{
						s_object_marker marker;
						if (object_find_markers(unit->parent_index, seat->grenade_marker_name, &marker, 1, false) == 1)
							message = seat->grenade_message;
					}
					long seat_message = seat->boarding_message;
					if (message)
					{
						hud_prompt_set_from_string(user_index, message, (unit->parent_index & 0xffff) + k_prompt_key_board_with_grenade, g_hud_tag_settings->alternate_prompt_sound);
						return;
					}
					if (seat_message)
					{
						hud_prompt_set_from_string(user_index, seat_message, (unit->parent_index & 0xffff) + k_prompt_key_board, g_hud_tag_settings->alternate_prompt_sound);
						return;
					}
				}
			}
			if (primary != NONE && allow_weapons)
			{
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
					for (long i = 0; i < k_weapon_slot_count; i++)
					{
						long weapon = unit->weapon_object_indices[i];
						if (weapon != NONE && weapon != primary && weapon != secondary)
						{
							weapon_get_status(weapon, (s_weapon_status *)status);
							if (!weapon_status_is_depleted((s_weapon_status *)status))
							{
								hud_prompt_set_from_string(user_index, ((s_item_message_definition *)hud_prompt_get_object_definition(weapon))->switch_prompt,
									(weapon & 0xffff) + k_prompt_key_switch_weapon, g_hud_tag_settings->alternate_prompt_sound);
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

	/* What the object in reach offers. */
	switch (candidate->priority)
	{
	case _interaction_flip_vehicle:
		if (player_interaction_target_has_type(candidate, k_object_vehicle_flag))
		{
			long object_index = candidate->object_index;
			hud_prompt_set_from_string(user_index, *(long *)(hud_prompt_get_object_definition(object_index) + k_vehicle_flip_prompt_offset),
				(object_index & 0xffff) + k_prompt_key_flip_vehicle, g_hud_tag_settings->prompt_sound);
		}
		break;
	case _interaction_first_seat_kind:
	case _interaction_second_seat_kind:
	case _interaction_third_seat_kind:
		if (player_interaction_target_has_type(candidate, k_object_unit_mask))
		{
			long object_index = candidate->object_index;
			s_unit_definition *definition = (s_unit_definition *)hud_prompt_get_object_definition(object_index);
			long seat = *(short *)&candidate->flags;
			long message = 0;
			if (seat >= 0 && seat < definition->unit.seats.count)
				message = ((s_unit_seat_definition *)definition->unit.seats.address)[seat].entry_message;
			hud_prompt_set_from_string(user_index, message, (object_index & 0xffff) + k_prompt_key_seat, g_hud_tag_settings->prompt_sound);
		}
		break;
	case _interaction_control:
		if (player_interaction_target_has_type(candidate, k_object_control_flag))
		{
			long object_index = candidate->object_index;
			long message = control_get_prompt_text(object_index);
			if (message)
				hud_prompt_set_from_string(user_index, message, (object_index & 0xffff) + k_prompt_key_control, g_hud_tag_settings->prompt_sound);
		}
		break;
	// An ally offers the weapon in its primary hand for trade.
	case _interaction_trade_weapons:
		if (object_try_get(candidate->object_index, k_object_unit_mask))
		{
			long weapon = unit_inventory_weapon_index(candidate->object_index, ((s_unit_record *)hud_prompt_get_object(candidate->object_index))->current_weapon_index);
			if (weapon != NONE)
			{
				long message = ((s_item_message_definition *)hud_prompt_get_object_definition(weapon))->trade_prompt;
				if (message && message != NONE)
					hud_prompt_set_from_string(user_index, message, (candidate->object_index & 0xffff) + k_prompt_key_trade, g_hud_tag_settings->prompt_sound);
			}
		}
		break;
	case _interaction_weapon:
	case _interaction_objective_weapon:
		if (player_interaction_target_has_type(candidate, k_object_weapon_flag))
		{
			long object_index = candidate->object_index;
			dword flags = candidate->flags;
			/* The texts are read by their offsets to match the original's code. */
			byte *definition = hud_prompt_get_object_definition(object_index);
			long message;
			long prompt_key = object_index & 0xffff;
			long sound_tag_index = NONE;
			if (!(flags & (k_interaction_second_hand_pickup_flag | k_interaction_second_hand_swap_flag)))
			{
				bool has_sound = true;
				if (flags & k_interaction_pickup_flag)
				{
					message = *(long *)(definition + offsetof(s_item_message_definition, pickup_prompt));
					prompt_key += k_prompt_key_pickup;
				}
				else if (flags & k_interaction_swap_flag)
				{
					message = *(long *)(definition + offsetof(s_item_message_definition, swap_prompt));
					prompt_key += k_prompt_key_swap;
				}
				else
				{
					message = *(long *)(definition + offsetof(s_item_message_definition, pickup_prompt));
					has_sound = false;
				}
				if (has_sound)
					sound_tag_index = g_hud_tag_settings->prompt_sound;
			}
			else
			{
				if (flags & k_interaction_pickup_flag)
				{
					message = *(long *)(definition + offsetof(s_item_message_definition, pickup_or_second_hand_prompt));
					prompt_key += k_prompt_key_pickup_or_second_hand;
					sound_tag_index = g_hud_tag_settings->alternate_prompt_sound;
				}
				else if (flags & k_interaction_swap_flag)
				{
					message = *(long *)(definition + offsetof(s_item_message_definition, swap_or_second_hand_prompt));
					prompt_key += k_prompt_key_swap_or_second_hand;
					sound_tag_index = g_hud_tag_settings->alternate_prompt_sound;
				}
				else
				{
					message = *(long *)(definition + offsetof(s_item_message_definition, second_hand_prompt));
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

#include "render_view_records.h"

struct s_bitmap_view;
struct s_bitmap_element;
struct s_bitmap_screen_position { short x, y; };

/* The place of the teammate marker in the interface tag list of the globals tag. */
enum { _interface_tag_teammate_marker = 9 };

/* The marker stands this far above the head, in world units. */
#define k_teammate_marker_height 0.3f

/* The marker loses height with its distance: all of it at a hundredth of the view's depth, but never less than
   the least visible part. */
#define k_teammate_marker_depth_scale 100.0f
#define k_teammate_marker_least_fraction 0.075f

// Draws the marker over a teammate's head. Its visible height shrinks with the distance from the camera.
// @retail 0x191fd8
void hud_draw_teammate_marker(long player_index)
{
	s_camera const *camera = (s_camera const *)&g_render_view_storage.projection.camera;
	s_view const *view = (s_view const *)&g_render_view_storage.camera;
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	point3f position, transformed;
	point2f projected;
	unit_locate_head(player->unit_index, &position);
	position.z += k_teammate_marker_height;
	transform4x3f_apply_point((transform4x3f const *)camera, &position, &transformed);
	if (render_project_point_to_screen(camera, NULL, (vector3f const *)&transformed, &projected, view))
	{
		s_bitmap_element *bitmap = bitmap_tag_get_sequence_bitmap(interface_globals_tag_at(_interface_tag_teammate_marker), 0, 0);
		if (bitmap_request_texture((s_bitmap_view *)bitmap, 0.0f))
		{
			s_bitmap_screen_position screen;
			screen.x = (short)(real_to_long(projected.x) - g_render_view_storage.camera.left);
			screen.y = (short)(real_to_long(projected.y) - g_render_view_storage.camera.top);
			real fraction = 1.0f - ((-transformed.z - g_render_view_storage.camera.near_distance) * k_teammate_marker_depth_scale) / (g_render_view_storage.camera.far_distance - g_render_view_storage.camera.near_distance);
			if (fraction < k_teammate_marker_least_fraction)
				fraction = k_teammate_marker_least_fraction;
			else if (fraction > 1.0f)
				fraction = 1.0f;
			{
				box2f bounds = { 0.0f, 1.0f, (1.0f - fraction) * 0.5f, 1.0f };
				bitmap_draw_about_origin((byte const *)bitmap, &screen, &bounds, 1.0f, 0.0f, 1.0f);
			}
		}
	}
}

// Draws the HUD of the player whose view is being rendered: the prompt, the markers, the messages and then the
// new HUD, which checks its own visibility. The markers show only in a first person or a following view.
// @retail 0x1917eb
void hud_draw_for_current_player(void)
{
	long local_player_index = g_render_view_storage.view_context.local_user;
	long player_index = player_get_index(local_player_index);
	if (player_index != NONE && game_engine_hud_is_visible(player_index))
	{
		short view_type = (short)camera_get_view_type(local_player_index);
		if (g_hud_visibility_flags->draw_items)
		{
			bool draw_markers = false;
			if (view_type != _camera_view_other && view_type != _camera_view_scripted && PLAYER_DATUM_AT(player_index)->unit_index != NONE)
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

// Campaign teammates with a unit get markers outside cutscenes. The viewer has no marker.
// @retail 0x192129
void hud_draw_teammate_markers(long local_player_index)
{
	long player_index = player_get_index(local_player_index);
	byte *player = g_player_records->data + (player_index & 0xffff) * sizeof(s_player_datum);
	if (g_current_game->game_type == _game_state_campaign && !cutscene_is_playing())
	{
		s_data_datum_iterator iterator;
		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (data_datum_iterator_next(&iterator))
		{
			byte *other = iterator.datum;
			bool is_opponent;
			// The second campaign check matches the original's code.
			if (g_current_game->game_type == _game_state_campaign)
				is_opponent = other[offsetof(s_player_datum, team)] != player[offsetof(s_player_datum, team)];
			else
				is_opponent = game_engine_is_opposing_team((signed char)other[offsetof(s_player_datum, team)], (signed char)player[offsetof(s_player_datum, team)]);
			if (iterator.datum_index != player_index && !is_opponent && *(long *)(other + offsetof(s_player_datum, unit_index)) != NONE)
				hud_draw_teammate_marker(iterator.datum_index);
		}
	}
}
