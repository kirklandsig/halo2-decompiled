// @flags /O1 /arch:SSE /Gr
/* The HUD offers actions for nearby objects, suggests a weapon change and reports pickups.
   Each local view draws its own prompts, messages and markers. */

#include "base_definitions.h"
#include "camera_storage.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_markers.h"
#include "data_array.h"

#include "projection_storage.h"
#include "view_context_storage.h"

/* In the record from weapon_get_status, age holds heat and total_rounds holds the magazine count.
   The last three fields hold the first magazine's loaded rounds, capacity and reserve. */
struct s_weapon_rounds_status_view
{
	byte unknown00[4];
	real age;
	byte unknown08[0x24 - 0x08];
	short total_rounds;
	byte unknown26[2];
	short loaded_rounds;
	short magazines;
	short charge;
};

// Full heat counts as depletion. Only the first magazine matters for ammunition.
// It must have nonzero capacity and no rounds loaded or in reserve to count as depleted.
// @retail 0x1916dc
bool weapon_status_is_depleted(s_weapon_rounds_status_view const *state)
{
	bool depleted = false;

	if (state->total_rounds > 0 && state->magazines != 0 && state->loaded_rounds == 0 && state->charge == 0)
		depleted = true;

	if (state->age == 1.0f)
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

void hud_get_message_text(long string_handle, word *buffer);
void hud_message_add_count(long player_index, word const *text, word const *plural_text, long count);
void hud_message_expire_count(long player_index, word const *text, word const *plural_text);
void hud_message_queue_string_id(long player_index, long string_handle);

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
struct s_object;
long player_get_index(long user_index);
long unit_inventory_weapon_index(long unit_index, short slot);
short unit_get_selected_grenade_type(long unit_index);
short unit_grenades_left_of_type(long unit_index, short grenade_type);
void weapon_get_status(long weapon_index, s_weapon_status *status);
bool player_interaction_target_has_type(s_target_candidate *candidate, dword type_mask);
s_object *object_try_get(long object_index, dword type_mask);
long control_get_prompt_text(long control_index);
void hud_prompt_set_visible(long index, bool flag);
void hud_prompt_set_text(long player_index, word const *text, long sound, long tag_index);
void hud_prompt_set_from_string(long player_index, long string_handle, long sound, long tag_index);

struct s_hud_prompt_object_header { byte unknown00[8]; byte *object; };
static __forceinline byte *hud_prompt_get_object(long index)
{
    return ((s_hud_prompt_object_header *)g_object_headers->data)[index & 0xffff].object;
}
static __forceinline byte *hud_prompt_get_object_definition(long index)
{
    return g_tag_instances[*(long *)hud_prompt_get_object(index) & 0xffff].bytes;
}

// The current interaction target selects the prompt. Without a target, seat actions take
// precedence over a weapon change, which requires every held weapon to be depleted.
// @retail 0x19188c
void hud_update_action_prompt(long user_index)
{
    long const &player_index = player_get_index(user_index);
    byte *player = g_player_records->data + (player_index & 0xffff) * 0x21c;
    short state = *(short *)((byte *)g_local_player_assignments + 0x9c);
    s_target_candidate *candidate = (s_target_candidate *)((byte *)g_player_control_globals + user_index * 0x94 + 0x80);
    if (state != 0 && *(long *)(player + 0x2c) == NONE)
    {
        switch (state)
        {
        case 4: hud_prompt_set_from_string(user_index, 0x1a0006a6, 1, *(long *)((byte *)g_hud_tag_settings + 0x42c)); break;
        case 5: hud_prompt_set_from_string(user_index, 0x1a0006a7, 2, *(long *)((byte *)g_hud_tag_settings + 0x42c)); break;
        case 6: hud_prompt_set_from_string(user_index, 0x1a0006a8, 4, *(long *)((byte *)g_hud_tag_settings + 0x42c)); break;
        case 7: hud_prompt_set_from_string(user_index, 0x1b0006a9, 8, *(long *)((byte *)g_hud_tag_settings + 0x42c)); break;
        }
        return;
    }
    if (candidate->priority == 0)
    {
        long unit_index = *(long *)(player + 0x2c);
        if (unit_index == NONE)
        {
            hud_prompt_set_visible(user_index, false);
        }
        else
        {
            long primary = unit_inventory_weapon_index(*(long *)(player + 0x2c), *(char *)(hud_prompt_get_object(*(long *)(player + 0x2c)) + 0x212));
            long secondary = unit_inventory_weapon_index(*(long *)(player + 0x2c), *(char *)(hud_prompt_get_object(*(long *)(player + 0x2c)) + 0x213));
            long message = 0;
            byte *unit = hud_prompt_get_object(unit_index);
            bool allow_weapons = true;
            if (*(long *)(unit + 0x14) != NONE && *(short *)(unit + 0x1fc) != NONE)
            {
                byte *seat = *(byte **)(hud_prompt_get_object_definition(*(long *)(unit + 0x14)) + 0x1cc) + *(short *)(unit + 0x1fc) * 0xb0;
                dword flags = *(dword *)seat;
                allow_weapons = !((bool)((flags >> 3) & 1) || (bool)((flags >> 2) & 1));
                if ((bool)((flags >> 11) & 1))
                {
                    if (unit_grenades_left_of_type(unit_index, unit_get_selected_grenade_type(unit_index)) > 0 && *(long *)(seat + 0x10))
                    {
                        s_object_marker marker;
                        if (object_find_markers(*(long *)(unit + 0x14), *(long *)(seat + 0x10), &marker, 1, false) == 1)
                            message = *(long *)(seat + 0x14);
                    }
                    long seat_message = *(long *)(seat + 0x18);
                    if (message)
                    {
                        hud_prompt_set_from_string(user_index, message, (*(long *)(unit + 0x14) & 0xffff) + 0x10000, *(long *)((byte *)g_hud_tag_settings + 0x434));
                        return;
                    }
                    if (seat_message)
                    {
                        hud_prompt_set_from_string(user_index, seat_message, (*(long *)(unit + 0x14) & 0xffff) + 0x8000, *(long *)((byte *)g_hud_tag_settings + 0x434));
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
                        long weapon = ((long *)(unit + 0x218))[i];
                        if (weapon != NONE && weapon != primary && weapon != secondary)
                        {
                            weapon_get_status(weapon, (s_weapon_status *)status);
                            if (!weapon_status_is_depleted((s_weapon_rounds_status_view *)status))
                            {
                                hud_prompt_set_from_string(user_index, *(long *)(hud_prompt_get_object_definition(weapon) + 0xec), (weapon & 0xffff) + 0x10, *(long *)((byte *)g_hud_tag_settings + 0x434));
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
        if (player_interaction_target_has_type(candidate, 2))
        {
            long object_index = candidate->object_index;
            hud_prompt_set_from_string(user_index, *(long *)(hud_prompt_get_object_definition(object_index) + 0x21c),
                (object_index & 0xffff) + 0x1000, *(long *)((byte *)g_hud_tag_settings + 0x42c));
        }
        break;
    case 4:
    case 5:
    case 6:
        if (player_interaction_target_has_type(candidate, 3))
        {
            long object_index = candidate->object_index;
            byte *definition = hud_prompt_get_object_definition(object_index);
            long seat = *(short *)((byte *)candidate + 2);
            long message = 0;
            if (seat >= 0 && seat < *(long *)(definition + 0x1c8))
                message = *(long *)(*(byte **)(definition + 0x1cc) + seat * 0xb0 + 0x84);
            hud_prompt_set_from_string(user_index, message, (object_index & 0xffff) + 0x800, *(long *)((byte *)g_hud_tag_settings + 0x42c));
        }
        break;
    case 3:
        if (player_interaction_target_has_type(candidate, 0x100))
        {
            long object_index = candidate->object_index;
            long message = control_get_prompt_text(object_index);
            if (message)
                hud_prompt_set_from_string(user_index, message, (object_index & 0xffff) + 0x400, *(long *)((byte *)g_hud_tag_settings + 0x42c));
        }
        break;
    // An ally offers the weapon in its primary hand for trade.
    case 2:
        if (object_try_get(candidate->object_index, 3))
        {
            long weapon = unit_inventory_weapon_index(candidate->object_index, *(char *)(hud_prompt_get_object(candidate->object_index) + 0x212));
            if (weapon != NONE)
            {
                long message = *(long *)(hud_prompt_get_object_definition(weapon) + 0xf0);
                if (message && message != NONE)
                    hud_prompt_set_from_string(user_index, message, (candidate->object_index & 0xffff) + 0x4000, *(long *)((byte *)g_hud_tag_settings + 0x42c));
            }
        }
        break;
    case 1:
    case 7:
        if (player_interaction_target_has_type(candidate, 4))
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
                    tag_index = *(long *)((byte *)g_hud_tag_settings + 0x42c);
            }
            else
            {
                if (flags & 1)
                {
                    message = *(long *)(definition + 0xd4);
                    sound += 0x20;
                    tag_index = *(long *)((byte *)g_hud_tag_settings + 0x434);
                }
                else if (flags & 2)
                {
                    message = *(long *)(definition + 0xd8);
                    sound += 0x40;
                    tag_index = *(long *)((byte *)g_hud_tag_settings + 0x434);
                }
                else
                {
                    message = *(long *)(definition + 0xdc);
                    sound += 0x80;
                    tag_index = *(long *)((byte *)g_hud_tag_settings + 0x434);
                }
            }
            hud_prompt_set_from_string(user_index, message, sound, tag_index);
        }
        break;
    }
}

void hud_draw_teammate_markers(long local_player_index);
struct s_view_globals;
extern s_view_globals *g_hud_visibility_flags;
bool game_engine_hud_is_visible(long player_index);
long camera_get_view_type(long local_player_index);
void hud_nav_points_draw(long local_player_index);
void hud_draw_player_messages(long local_player_index);
void new_hud_render_current_view(void);
void hud_draw_teammate_marker(long player_index);

#include "render_view_records.h"
struct s_bitmap_view;
struct D3DTexture;
struct s_bitmap_element;
struct s_bitmap_screen_position { short x, y; };
void unit_locate_head(long unit_index, point3f *point);
point3f *transform4x3f_apply_point(transform4x3f const *matrix, point3f const *point, point3f *out);
bool render_project_point_to_screen(s_camera const *camera, short_rectangle2d const *rect,
	vector3f const *v, point2f *out, s_view const *view);
long interface_globals_tag_at(short index);
s_bitmap_element *bitmap_tag_get_sequence_bitmap(long group_index, short sequence_index, short frame_index);
D3DTexture *bitmap_request_texture(s_bitmap_view *bitmap, real priority);
void bitmap_draw_about_origin(byte const *bitmap, s_bitmap_screen_position const *position, box2f const *bounds,
	real scale, real angle, real alpha);

// The marker sits 0.3 world units above the head. Its visible height shrinks with camera depth.
// @retail 0x191fd8
void hud_draw_teammate_marker(long player_index)
{
	s_camera const *camera = (s_camera const *)&g_render_view_storage.projection.camera;
	s_view const *view = (s_view const *)&g_render_view_storage.camera;
	byte *player = g_player_records->data + (player_index & 0xffff) * 0x21c;
	point3f position, transformed;
	point2f projected;
	unit_locate_head(*(long *)(player + 0x2c), &position);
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

bool cutscene_is_playing(void);
bool game_engine_is_opposing_team(short first, short second);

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
            if (mode != 3 && mode != 2 && *(long *)(g_player_records->data + (player_index & 0xffff) * 0x21c + 0x2c) != NONE)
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
    if (g_current_game_options->state == 1 && !cutscene_is_playing())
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
            if (g_current_game_options->state == 1)
                different = other[0xc0] != player[0xc0];
            else
                different = game_engine_is_opposing_team((signed char)other[0xc0], (signed char)player[0xc0]);
            if (iterator.datum_index != player_index && !different && *(long *)(other + 0x2c) != NONE)
                hud_draw_teammate_marker(iterator.datum_index);
        }
    }
}
