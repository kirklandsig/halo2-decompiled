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

/* The counts after magazine_count describe the first magazine. */
struct s_weapon_rounds_status_view
{
	byte unknown00[4];
	real battery_used_fraction;
	byte unknown08[0x24 - 0x08];
	short magazine_count;
	byte unknown26[2];
	short loaded_round_count;
	short magazine_capacity;
	short reserve_round_count;
};

// Depletion means an empty battery or a first magazine with capacity and no rounds loaded or in reserve.
// @retail 0x1916dc
bool weapon_status_is_depleted(s_weapon_rounds_status_view const *state)
{
	bool depleted = false;

	if (state->magazine_count > 0 && state->magazine_capacity != 0 && state->loaded_round_count == 0 && state->reserve_round_count == 0)
		depleted = true;

	if (state->battery_used_fraction == 1.0f)
		depleted = true;

	return depleted;
}

/* The item supplies a plain pickup message and two forms for pickups that accumulate. */
struct s_item_message_definition
{
	byte unknown00[0xe0];
	long message;
	long singular_message;
	long plural_message;
};

/* A grenade pickup adds one to the total and can change the message to its plural form. */
// @retail 0x191e51
void __stdcall hud_message_item_announce_single(long definition_index, long player_index)
{
	if (player_index != NONE)
	{
		s_item_message_definition *definition = (s_item_message_definition *)g_tag_instances[definition_index & 0xffff].bytes;
		word text[0x100];
		word plural_text[0x100];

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
		word text[0x100];
		word plural_text[0x100];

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
		word text[0x100];
		word plural_text[0x100];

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

/* Priority identifies the action. For a seat, the two bytes starting at flags hold its index.
   For a weapon, bits 0 and 1 offer pickup and swap for the main hand, and bits 2 and 3 do the
   same for the other hand. */
struct s_target_candidate
{
    short priority;
    byte flags;
    byte unknown03;
    long object_index;
};
struct s_weapon_status;

struct s_hud_prompt_object_header { byte unknown00[8]; byte *object; };
static __forceinline byte *hud_prompt_get_object(long index)
{
    return ((s_hud_prompt_object_header *)g_object_headers->data)[index & 0xffff].object;
}
static __forceinline byte *hud_prompt_get_object_definition(long index)
{
    return g_tag_instances[((s_object_common_datum *)hud_prompt_get_object(index))->definition_index & 0xffff].bytes;
}

// The current interaction target selects the prompt. Without a target, seat actions take
// precedence over a weapon change, which requires every held weapon to be depleted.
// @retail 0x19188c
void hud_update_action_prompt(long user_index)
{
    long const &player_index = player_get_index(user_index);
    s_player_datum *player = PLAYER_DATUM_AT(player_index);
    short state = *(short *)((byte *)g_local_player_assignments + 0x9c);
    s_target_candidate *candidate = (s_target_candidate *)((byte *)g_player_control_globals + user_index * 0x94 + 0x80);
    if (state != 0 && player->unit_index == NONE)
    {
        switch (state)
        {
        case 4: hud_prompt_set_from_string(user_index, 0x1a0006a6, 1, g_hud_tag_settings->unknown42c); break;
        case 5: hud_prompt_set_from_string(user_index, 0x1a0006a7, 2, g_hud_tag_settings->unknown42c); break;
        case 6: hud_prompt_set_from_string(user_index, 0x1a0006a8, 4, g_hud_tag_settings->unknown42c); break;
        case 7: hud_prompt_set_from_string(user_index, 0x1b0006a9, 8, g_hud_tag_settings->unknown42c); break;
        }
        return;
    }
    if (candidate->priority == 0)
    {
        long unit_index = player->unit_index;
        if (unit_index == NONE)
        {
            hud_prompt_set_visible(user_index, false);
        }
        else
        {
            long primary = unit_inventory_weapon_index(player->unit_index, *(char *)(hud_prompt_get_object(player->unit_index) + 0x212));
            long secondary = unit_inventory_weapon_index(player->unit_index, *(char *)(hud_prompt_get_object(player->unit_index) + 0x213));
            long message = 0;
            s_unit_record *unit = (s_unit_record *)hud_prompt_get_object(unit_index);
            bool allow_weapons = true;
            if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
            {
                s_unit_definition *parent = (s_unit_definition *)hud_prompt_get_object_definition(unit->parent_index);
                s_unit_seat_definition *seat = (s_unit_seat_definition *)parent->unit.seats.address + unit->parent_seat_index;
                dword flags = seat->flag_bits;
                allow_weapons = !((bool)((flags >> 3) & 1) || (bool)((flags >> 2) & 1));
                if ((bool)((flags >> 11) & 1))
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
                        hud_prompt_set_from_string(user_index, message, (unit->parent_index & 0xffff) + 0x10000, g_hud_tag_settings->unknown434);
                        return;
                    }
                    if (seat_message)
                    {
                        hud_prompt_set_from_string(user_index, seat_message, (unit->parent_index & 0xffff) + 0x8000, g_hud_tag_settings->unknown434);
                        return;
                    }
                }
            }
            if (primary != NONE && allow_weapons)
            {
                byte status[0x3c];
                weapon_get_status(primary, (s_weapon_status *)status);
                bool depleted = weapon_status_is_depleted((s_weapon_rounds_status_view *)status);
                if (secondary != NONE)
                {
                    weapon_get_status(secondary, (s_weapon_status *)status);
                    depleted = depleted && weapon_status_is_depleted((s_weapon_rounds_status_view *)status);
                }
                if (depleted)
                {
                    for (long i = 0; i < 4; i++)
                    {
                        long weapon = ((long *)((byte *)unit + 0x218))[i];
                        if (weapon != NONE && weapon != primary && weapon != secondary)
                        {
                            weapon_get_status(weapon, (s_weapon_status *)status);
                            if (!weapon_status_is_depleted((s_weapon_rounds_status_view *)status))
                            {
                                hud_prompt_set_from_string(user_index, *(long *)(hud_prompt_get_object_definition(weapon) + 0xec), (weapon & 0xffff) + 0x10, g_hud_tag_settings->unknown434);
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
    // The prompt key combines the object index with an offset for the action. A new key
    // restarts the flash in hud_prompt_set_text. All three seat actions share one offset.
    switch (candidate->priority)
    {
    // An overturned vehicle offers a chance to flip it.
    case 8:
        if (player_interaction_target_has_type(candidate, k_object_vehicle_flag))
        {
            long object_index = candidate->object_index;
            hud_prompt_set_from_string(user_index, *(long *)(hud_prompt_get_object_definition(object_index) + 0x21c),
                (object_index & 0xffff) + 0x1000, g_hud_tag_settings->unknown42c);
        }
        break;
    case 4:
    case 5:
    case 6:
        if (player_interaction_target_has_type(candidate, k_object_unit_mask))
        {
            long object_index = candidate->object_index;
            s_unit_definition *definition = (s_unit_definition *)hud_prompt_get_object_definition(object_index);
            long seat = *(short *)((byte *)candidate + 2);
            long message = 0;
            if (seat >= 0 && seat < definition->unit.seats.count)
                message = ((s_unit_seat_definition *)definition->unit.seats.address)[seat].entry_message;
            hud_prompt_set_from_string(user_index, message, (object_index & 0xffff) + 0x800, g_hud_tag_settings->unknown42c);
        }
        break;
    case 3:
        if (player_interaction_target_has_type(candidate, k_object_control_flag))
        {
            long object_index = candidate->object_index;
            long message = control_get_prompt_text(object_index);
            if (message)
                hud_prompt_set_from_string(user_index, message, (object_index & 0xffff) + 0x400, g_hud_tag_settings->unknown42c);
        }
        break;
    // An ally offers the weapon in its primary hand for trade.
    case 2:
        if (object_try_get(candidate->object_index, k_object_unit_mask))
        {
            long weapon = unit_inventory_weapon_index(candidate->object_index, ((s_unit_record *)hud_prompt_get_object(candidate->object_index))->current_weapon_index);
            if (weapon != NONE)
            {
                long message = *(long *)(hud_prompt_get_object_definition(weapon) + 0xf0);
                if (message && message != NONE)
                    hud_prompt_set_from_string(user_index, message, (candidate->object_index & 0xffff) + 0x4000, g_hud_tag_settings->unknown42c);
            }
        }
        break;
    case 1:
    case 7:
        if (player_interaction_target_has_type(candidate, k_object_weapon_flag))
        {
            long object_index = candidate->object_index;
            dword flags = candidate->flags;
            byte *definition = hud_prompt_get_object_definition(object_index);
            long message;
            // Here sound is the key for the prompt. The sound to play comes from tag_index.
            long sound = object_index & 0xffff;
            long tag_index = NONE;
            if (!(flags & 12))
            {
                bool has_tag = true;
                if (flags & 1)
                {
                    message = *(long *)(definition + 0xcc);
                    sound += 0x100;
                }
                else if (flags & 2)
                {
                    message = *(long *)(definition + 0xd0);
                    sound += 0x200;
                }
                else
                {
                    message = *(long *)(definition + 0xcc);
                    has_tag = false;
                }
                if (has_tag)
                    tag_index = g_hud_tag_settings->unknown42c;
            }
            else
            {
                if (flags & 1)
                {
                    message = *(long *)(definition + 0xd4);
                    sound += 0x20;
                    tag_index = g_hud_tag_settings->unknown434;
                }
                else if (flags & 2)
                {
                    message = *(long *)(definition + 0xd8);
                    sound += 0x40;
                    tag_index = g_hud_tag_settings->unknown434;
                }
                else
                {
                    message = *(long *)(definition + 0xdc);
                    sound += 0x80;
                    tag_index = g_hud_tag_settings->unknown434;
                }
            }
            hud_prompt_set_from_string(user_index, message, sound, tag_index);
        }
        break;
    }
}

void hud_draw_teammate_markers(long local_player_index);
void hud_draw_teammate_marker(long player_index);

#include "render_view_records.h"
struct s_bitmap_view;
struct D3DTexture;
struct s_bitmap_element;
struct s_bitmap_screen_position { short x, y; };

// The marker sits 0.3 world units above the head. Its visible height shrinks with camera depth.
// @retail 0x191fd8
void hud_draw_teammate_marker(long player_index)
{
	s_camera const *camera = (s_camera const *)&g_render_view_storage.projection.camera;
	s_view const *view = (s_view const *)&g_render_view_storage.camera;
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	point3f position, transformed;
	point2f projected;
	unit_locate_head(player->unit_index, &position);
	position.z += 0.3f;
	transform4x3f_apply_point((transform4x3f const *)camera, &position, &transformed);
	if (render_project_point_to_screen(camera, NULL, (vector3f const *)&transformed, &projected, view))
	{
		s_bitmap_element *bitmap = bitmap_tag_get_sequence_bitmap(interface_globals_tag_at(9), 0, 0);
		if (bitmap_request_texture((s_bitmap_view *)bitmap, 0.0f))
		{
			s_bitmap_screen_position screen;
			screen.x = (short)(real_to_long(projected.x) - g_render_view_storage.camera.left);
			screen.y = (short)(real_to_long(projected.y) - g_render_view_storage.camera.top);
			real fraction = 1.0f - ((-transformed.z - g_render_view_storage.camera.near_distance) * 100.0f) / (g_render_view_storage.camera.far_distance - g_render_view_storage.camera.near_distance);
			if (fraction < 0.075f) fraction = 0.075f;
			else if (fraction > 1.0f) fraction = 1.0f;
			{
				box2f bounds = { 0.0f, 1.0f, (1.0f - fraction) * 0.5f, 1.0f };
				bitmap_draw_about_origin((byte const *)bitmap, &screen, &bounds, 1.0f, 0.0f, 1.0f);
			}
		}
	}
}

struct s_hud_visibility_flags_view
{
    bool draw_items;
    byte unknown01;
    bool draw_messages;
};

// Camera modes 2 and 3 hide the markers but still allow prompt updates.
// The new HUD checks its own visibility after the messages and markers.
// @retail 0x1917eb
void hud_draw_for_current_player(void)
{
    long local_player_index = g_render_view_storage.view_context.local_user;
    long player_index = player_get_index(local_player_index);
    if (player_index != NONE && game_engine_hud_is_visible(player_index))
    {
        short mode = (short)camera_get_view_type(local_player_index);
        if (((s_hud_visibility_flags_view *)g_hud_visibility_flags)->draw_items)
        {
            bool draw = false;
            if (mode != 3 && mode != 2 && PLAYER_DATUM_AT(player_index)->unit_index != NONE)
                draw = true;
            hud_update_action_prompt(local_player_index);
            if (draw)
            {
                hud_draw_teammate_markers(g_render_view_storage.view_context.local_user);
                hud_nav_points_draw(g_render_view_storage.view_context.local_user);
            }
        }
        if (((s_hud_visibility_flags_view *)g_hud_visibility_flags)->draw_messages)
            hud_draw_player_messages(g_render_view_storage.view_context.local_user);
    }
    new_hud_render_current_view();
}

// Campaign teammates with a unit get markers outside cutscenes. The viewer has no marker.
// @retail 0x192129
void hud_draw_teammate_markers(long local_player_index)
{
    long player_index = player_get_index(local_player_index);
    byte *player = g_player_records->data + (player_index & 0xffff) * 0x21c;
    if (g_current_game->game_type == 1 && !cutscene_is_playing())
    {
        s_data_datum_iterator iterator;
        iterator.data = g_player_records;
        iterator.index = NONE;
        iterator.datum_index = NONE;
        while (data_datum_iterator_next(&iterator))
        {
            byte *other = iterator.datum;
            bool different;
            // The second campaign check matches the original's code.
            if (g_current_game->game_type == 1)
                different = other[0xc0] != player[0xc0];
            else
                different = game_engine_is_opposing_team((signed char)other[0xc0], (signed char)player[0xc0]);
            if (iterator.datum_index != player_index && !different && *(long *)(other + 0x2c) != NONE)
                hud_draw_teammate_marker(iterator.datum_index);
        }
    }
}
