// @flags /O1 /Oi /arch:SSE /Gr
/* Builds the HUD for one local player from the unit, its seat and its weapons.
   The score, game timer and voice indicator can still appear when the player has no unit. */

#include "object_kinds.h"
#include "hud_status.h"
#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "units.h"
#include "player_datum.h"
#include "unit_record.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_dispatch.h"
#include <string.h>

#include "hud_player_status.h"
#include "unit_object_type.h"
#include "unit_weapon_queries.h"
#include "weapons.h"
#include "game_engine_shared_rules.h"
#include "new_hud_unit_and_seat.h"
#include "new_hud_state_and_layouts.h"
#include "game_engine_state_queries.h"
#include "unicode_characters.h"
#include "game_engine_scoreboard.h"
#include "game_loop.h"
#include "local_player_lookup.h"

/* What unit_describe_held_weapons tells: whether the unit holds one weapon or two. */
struct s_unit_weapon_hands
{
	byte unknown00[8];
	bool one;
	bool two;
	bool seat_disallows_weapons;
	byte unknown0b;
};

/* The score display of a multiplayer game, as game_engine_build_score_display fills it in. */
struct s_player_score_display
{
	long type;
	bool teams;
	byte unknown05[3];
	long limit;
	word name[32];
	bool timer;
	byte unknown4d;
	word timer_text[8];
	byte unknown5e[2];
	color3f color;
	bool leading;
	byte unknown6d[3];
	long player_index;
	long score;
	word score_text[8];
	bool rival;
	byte unknown89[3];
	long rival_index;
	color3f rival_color;
	long rival_score;
	word rival_text[8];
	bool charge;
	byte unknownb1[3];
	real charge_fraction;
	long zone_count;
	dword zone_colors[8];
	real zone_progress[8];
};

#define MAX(a, b) ((a) > (b) ? (a) : (b))

enum { k_weapon_slot_count = sizeof(((s_unit_record *)0)->weapon_object_indices) / sizeof(long) };

/* Bits of s_unit_seat_definition::flag_bits. */
enum
{
	_seat_controls_weapon_bit = 3,
	_seat_allows_personal_weapons_bit = 5
};

/* Both tests use bit 26. The object flags identify a child created by the parent's variant.
   The unit tag lets the parent act as the child's gunner. */
enum
{
	_object_is_part_of_parent_bit = 26,
	_unit_lends_weapon_to_parent_bit = 26
};

/* The score layout in the part of the multiplayer globals that matches use. */
enum
{
	k_multiplayer_globals_match_block_offset = 0xc,
	k_match_globals_score_layout_offset = 0x544
};

/* Fills in what the HUD of a local player shows: the layouts of the unit, its seat, its weapons and the score
   display, and the values that their widgets read. A missing layout stays at NONE. Multiplayer uses the second
   unit and seat layouts when available. */
// @retail 0x13992a
void hud_player_status_build(byte *status_data, long local_player_index)
{
	s_hud_player_status *status = (s_hud_player_status *)status_data;
	memset(status, 0, sizeof(s_hud_player_status));
	status->unit_layout_index = NONE;
	status->seat_layout_index = NONE;
	status->vehicle_weapon_layout_index = NONE;
	status->primary_weapon_layout_index = NONE;
	status->secondary_weapon_layout_index = NONE;
	status->stowed_weapon_layout_index = NONE;
	status->score_layout_index = NONE;
	long player_handle = player_get_index(local_player_index);
	if (player_handle != NONE)
	{
		s_player_datum const *player = PLAYER_DATUM_AT(player_handle);
		if (player->unit_index != NONE)
		{
			s_unit_record const *unit_obj = (s_unit_record const *)((byte const *)OBJECT_DATUM_AT(player->unit_index));
			/* The parent lookup reads the unit again to match the original's code. */
			s_object_common_datum const *unit =
				(s_object_common_datum const *)((byte const *)OBJECT_DATUM_AT(player->unit_index));

			/* The unit itself: vitality, aim, grenades, zoom and equipment. */
			s_unit_weapon_hands hands;
			bool hide_personal_weapons = false;
			unit_describe_held_weapons(player->unit_index, &hands);
			status->has_unit = true;
			status->primary_aim_strength_bits = unit_obj->primary_aim_strength_bits;
			status->secondary_aim_strength_bits = unit_obj->secondary_aim_strength_bits;
			status->body_vitality_bits = unit_obj->body_vitality_bits;
			status->shield_vitality_bits = unit_obj->shield_vitality_bits;
			status->selected_grenade_type = unit_get_selected_grenade_type(player->unit_index);
			status->selected_grenade_count = unit_grenades_left_of_type(player->unit_index,
				unit_get_selected_grenade_type(player->unit_index));
			status->holds_one_weapon = hands.one;
			status->holds_two_weapons = hands.two;
			status->magnification_step = unit_current_magnification_step(player->unit_index);
			status->seat_disallows_weapons = hands.seat_disallows_weapons;
			status->grenade_count_0 = unit_grenades_left_of_type(player->unit_index, 0);
			status->grenade_count_1 = unit_grenades_left_of_type(player->unit_index, 1);
			status->signed_vitality_flags = unit_obj->signed_vitality_flags;

			// This flag requires a primary weapon that cannot zoom at the moment.
			status->zoom_without_weapon = false;
			if (status->magnification_step != NONE && unit_inventory_weapon_index(player->unit_index,
				(short)UNIT_RECORD_AT(player->unit_index)->weapon_slots[0]) != NONE)
			{
				if (!weapon_can_zoom(unit_inventory_weapon_index(player->unit_index,
					(short)UNIT_RECORD_AT(player->unit_index)->weapon_slots[0])))
					status->zoom_without_weapon = true;
			}
			status->has_motion_sensor = game_engine_player_has_motion_sensor(player_handle);
			status->has_shields = game_engine_player_has_shields(player_handle);
			status->camouflage_spent_fraction = unit_camouflage_get_spent_fraction(player->unit_index);
			status->unit_layout_index =
				new_hud_get_unit_layout(
					(s_new_hud_unit_definition const *)g_tag_instances[unit_obj->definition_index & 0xffff].bytes,
					g_current_game->game_type == _game_state_multiplayer);

			/* The seat it rides in, and the weapon mounted there. */
			if (unit_obj->parent_index != NONE && unit_obj->parent_seat_index != NONE)
			{
				s_object_common_datum const *parent =
					(s_object_common_datum const *)((byte const *)OBJECT_DATUM_AT(unit->parent_index));
				byte const *parent_tag = g_tag_instances[parent->definition_index & 0xffff].bytes;
				byte const *seat =
					*(byte *const *)(parent_tag + offsetof(s_unit_definition,
					unit.seats.address)) + unit_obj->parent_seat_index * sizeof(s_unit_seat_definition);
				status_data[offsetof(s_hud_player_status, in_seat)] = true;
				status->seat_layout_index =
					new_hud_get_seat_layout(
						(s_new_hud_seat_table const *)g_tag_instances[parent->definition_index & 0xffff].bytes,
						unit_obj->parent_seat_index, g_current_game->game_type == _game_state_multiplayer);
				if (!(bool)((((s_unit_seat_definition const *)seat)->flag_bits >> _seat_allows_personal_weapons_bit) & 1))
					hide_personal_weapons = true;
				if ((bool)((((s_unit_seat_definition const *)seat)->flag_bits >> _seat_controls_weapon_bit) & 1))
				{
					long mounted_weapon = unit_inventory_weapon_index(unit_obj->parent_index,
						UNIT_RECORD_AT(unit_obj->parent_index)->weapon_slots[0]);
					/* A unit built into the vehicle can supply the weapon when the vehicle has none. */
					if (mounted_weapon == NONE)
					{
						long child_index = parent->first_child_index;
						while (child_index != NONE)
						{
							s_unit_record const *child = (s_unit_record const *)OBJECT_DATUM_AT(child_index);
							if ((bool)((child->object_flags >> _object_is_part_of_parent_bit) & 1)
								&& ((1 << child->object_type) & k_object_unit_mask)
								&& (bool)((((s_unit_definition *)g_tag_instances[child->definition_index & 0xffff].bytes)
									->unit.flags >> _unit_lends_weapon_to_parent_bit) & 1))
							{
								mounted_weapon = unit_inventory_weapon_index(child_index, child->weapon_slots[0]);
								if (mounted_weapon != NONE)
									break;
							}
							child_index = child->next_sibling_index;
						}
					}
					if (mounted_weapon != NONE)
						new_hud_status_set_weapon(mounted_weapon, &status->vehicle_weapon_layout_index,
							&status->vehicle_weapon);
				}
			}

			/* The weapons in its hands. */
			if (!hide_personal_weapons)
			{
				if (unit_inventory_weapon_index(player->unit_index,
					UNIT_RECORD_AT(player->unit_index)->weapon_slots[0]) != NONE)
				{
					new_hud_status_set_weapon(unit_inventory_weapon_index(player->unit_index,
						UNIT_RECORD_AT(player->unit_index)->weapon_slots[0]),
						&status->primary_weapon_layout_index, &status->primary_weapon);
				}
				if (unit_inventory_weapon_index(player->unit_index,
					UNIT_RECORD_AT(player->unit_index)->weapon_slots[1]) != NONE)
				{
					new_hud_status_set_weapon(unit_inventory_weapon_index(player->unit_index,
						UNIT_RECORD_AT(player->unit_index)->weapon_slots[1]),
						&status->secondary_weapon_layout_index, &status->secondary_weapon);
				}
				/* The second hand is checked twice to match the original's code. */
				if (unit_inventory_weapon_index(player->unit_index,
					UNIT_RECORD_AT(player->unit_index)->weapon_slots[1]) != NONE)
				{
					new_hud_status_set_weapon(unit_inventory_weapon_index(player->unit_index,
						UNIT_RECORD_AT(player->unit_index)->weapon_slots[1]),
						&status->secondary_weapon_layout_index, &status->secondary_weapon);
				}
			}

			/* Normally the first weapon in neither hand fills the stowed slot. If a weapon cannot
			   be stowed, choose the most recently readied weapon outside that weapon's slot instead. */
			long unstowable_slot = unit_find_unstowable_weapon_slot(player->unit_index);
			long spare_weapon = unit_find_unused_weapon(player->unit_index);
			if (unstowable_slot != NONE)
			{
				long latest_ready_time = NONE;
				spare_weapon = NONE;
				for (long slot = 0; slot < k_weapon_slot_count; slot++)
				{
					if (slot != unstowable_slot && unit_obj->weapon_object_indices[slot] != NONE
						&& unit_obj->last_weapon_ready_time[slot] > latest_ready_time)
					{
						latest_ready_time = unit_obj->last_weapon_ready_time[slot];
						spare_weapon = unit_obj->weapon_object_indices[slot];
					}
				}
			}
			if (!hide_personal_weapons && spare_weapon != NONE)
				new_hud_status_set_weapon(spare_weapon, &status->stowed_weapon_layout_index, &status->stowed_weapon);
			new_hud_status_set_target_flags(player->unit_index, status);
		}

		/* The score display and the voice indicator of a multiplayer game. */
		if (game_engine_is_active())
		{
			byte const *multiplayer_globals =
				*(byte **)(g_tag_instances[g_globals_tag->index & 0xffff].bytes + k_multiplayer_globals_match_block_offset);
			/* _hud_game_mode_teams follows _hud_game_mode_free_for_all. */
			status->game_mode = (long)_hud_game_mode_free_for_all + (game_engine_is_team_game() ? 1 : 0);
			s_player_score_display display;
			if (game_engine_build_score_display(local_player_index, &display))
			{
				status->show_score = true;
				status->score_layout_index = *(long *)(multiplayer_globals + k_match_globals_score_layout_offset);
				status->timer = display.timer;
				unicode_string_copy(status->timer_text, display.timer_text, sizeof(status->timer_text) / sizeof(word));
				status->teams = display.teams;
				status->leading = display.leading;
				status->has_rival = display.rival;
				status->show_charge = display.charge;
				status->charge_fraction = display.charge_fraction;
				unicode_string_copy(status->variant_name, display.name, sizeof(status->variant_name) / sizeof(word));
				status->color = display.color;
				status->player_index = display.player_index;
				unicode_string_copy(status->score_text, display.score_text, sizeof(status->score_text) / sizeof(word));
				/* With no limit, both bars use the higher score as their scale, with a minimum of 1. */
				status->score_fraction = !display.limit ? (real)display.score / (real)MAX(display.score,
					MAX(display.rival_score, 1))
					: (real)display.score / (real)display.limit;
				if (display.rival)
				{
					status->rival_color = display.rival_color;
					status->rival_index = display.rival_index;
					unicode_string_copy(status->rival_text, display.rival_text,
						sizeof(status->rival_text) / sizeof(word));
					status->rival_score_fraction = !display.limit ?
						(real)display.rival_score / (real)MAX(display.score, MAX(display.rival_score, 1))
						: (real)display.rival_score / (real)display.limit;
				}
				status->zone_count = display.zone_count;
				for (long zone_index = 0; zone_index < status->zone_count; zone_index++)
				{
					*(dword *)(status_data + offsetof(s_hud_player_status, zone_colors) + zone_index * sizeof(dword)) =
						display.zone_colors[zone_index];
					*(real *)(status_data + offsetof(s_hud_player_status, zone_progress) + zone_index * sizeof(real)) =
						display.zone_progress[zone_index];
				}
			}
			else
				status->show_score = false;
			status->recent_talker = voice_get_recent_talker(local_player_index);
			status->has_talker = status->recent_talker != NONE;
		}
		else
		{
			memset(status_data + offsetof(s_hud_player_status, show_score), 0,
				sizeof(s_hud_player_status) - offsetof(s_hud_player_status, show_score));
			status->show_score = true;
			status->game_mode = game_is_cooperative() ? _hud_game_mode_cooperative : _hud_game_mode_campaign;
		}
	}
}
