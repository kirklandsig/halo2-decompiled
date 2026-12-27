// @flags /O2 /arch:SSE /Gr
/* Builds the marker that multiplayer games show over a player. Voice chat and activity
   determine its color at the unit's head. After death it can mark the place where the
   player died for a while.
   Also defines the shared RGB pointers for gray, red, blue and yellow. */

#include "string_handles.h"
#include "base_definitions.h"
#include "font_loading.h"
#include "globals.h"
#include "object_markers.h"
#include "player_datum.h"
#include "first_person_users.h"
#include "game_engine_shared_rules.h"
#include "map_marker_lists.h"
#include "network_voice_state.h"
#include "view_context_storage.h"
#include "player_hud_markers.h"

enum
{
	k_player_marker_icon = 3,
	k_death_marker_icon = 4,
	k_split_screen_marker_font = 5,
	k_full_screen_marker_font = 6,
	k_default_marker_height = 10,
	k_no_marker_activity = 0,
	k_marker_activity_white = 2
};

#define k_head_marker_lift 0.05f

// The shared pointers omit alpha. Their declarations allow writes, but the opaque colors are constant.
color3f *g_color_rgb_gray = (color3f *)&g_color_opaque_gray.rgb;
color3f *g_color_rgb_red = (color3f *)&g_color_opaque_red.rgb;
color3f *g_color_rgb_blue = (color3f *)&g_color_opaque_blue.rgb;
color3f *g_color_rgb_yellow = (color3f *)&g_color_opaque_yellow.rgb;

extern long g_render_player_view_count;

// The marker needs only the voice engine's initialized flag. It is read through the start of c_voice_xhv
// because reading it through the whole class in network_voice.h makes other code.
class c_voice_xhv;
extern c_voice_xhv g_voice_xhv;
bool voice_player_is_speaking(long player_slot);

struct s_voice_engine_prefix
{
	void *vtable;
	bool initialized;
};
CHECK_OFFSET(s_voice_engine_prefix, initialized, 4);

// Tells whether voice chat is set up and running for a game, not for a lobby.
static inline bool game_voice_is_active()
{
	bool result = false;

	if (g_voice_globals.initialized && ((s_voice_engine_prefix *)&g_voice_xhv)->initialized)
		result = g_voice_globals.mode == _voice_mode_in_game;
	return result;
}

// Returns the height of one line of text in pixels, or ten if the font is missing.
static inline long player_marker_get_font_height(long font)
{
	long index = g_font_index_table[font];
	s_font_header *header = font_get(index);
	long result = k_default_marker_height;

	if (header)
		result = header->leading_height + header->descending_height + header->ascending_height;
	return result;
}

// Returns true if it builds a player marker for hud_marker_draw_list.
// Places the marker at the unit's head or at its first node if the head marker is missing.
// Without a unit, it uses the last death position if a death marker is available and has
// a nonzero duration. Otherwise it returns false after filling part of the list.
// @retail 0x162550
bool player_marker_build(long player_index, s_marker_list *list)
{
	// The marker keeps the full player handle. Voice and activity use its low word as a slot.
	long player_slot = player_index & k_player_slot_mask;
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	s_game_engine_player_state *info = &g_multiplayer_match_state->players[player_slot];
	bool result = true;
	short height = (short)player_marker_get_font_height(g_render_player_view_count > 1 ?
		k_split_screen_marker_font : k_full_screen_marker_font);

	// Start with a single icon and shift it up by one line of text.
	list->base_height = k_head_marker_lift;
	list->never_fades = false;
	list->has_border = false;
	list->label_index = k_hud_marker_label_index;
	list->maximum_lift = 0.0f;
	list->screen_height_offset = (real)height;
	list->ignored_object_index = player->unit_index;
	list->alpha = 1.0f;
	list->fill_fraction = 1.0f;
	list->count = 1;
	list->items[0].kind = k_player_marker_icon;
	// The shared black and white colors are declared as points with one coordinate per channel.
	list->items[0].primary_color.rgb = *(color3f *)g_color_rgb_black;
	list->items[0].secondary_color.rgb = *(color3f *)g_color_rgb_black;
	list->items[0].timer_fraction = 0.0f;
	list->items[0].player_index = player_index;

	if (player->unit_index != NONE)
	{
		s_object_marker marker;

		list->never_fades = info->waypoint_action != k_no_marker_activity;
		// A missing head marker still gives us the position of the unit's first node.
		object_find_markers(player->unit_index, _marker_head, &marker, 1, false);
		list->position = marker.matrix.position;

		// The viewer's model selects the heads-up display (HUD) style, even when looking at another player.
		// This lookup stays inline to match the original code. The marker copies the three RGB words together.
		color3f *color = &g_hud_marker_style_colors[_hud_marker_style_default].rgb;
		if (g_render_view_storage.view_context.local_user != NONE)
		{
			long local_player_index = g_local_player_assignments->entries[g_render_view_storage.view_context.local_user];

			if (local_player_index != NONE)
			{
				s_player_datum *local_player = PLAYER_DATUM_AT(local_player_index);

				if (local_player->settings.representation_byte == _first_person_character_alternate_hud ||
					local_player->settings.representation_byte == _multiplayer_representation_alternate_hud)
					color = &g_hud_marker_style_colors[_hud_marker_style_alternate].rgb;
			}
		}
		list->primary_color.rgb = *color;

		// Speech overrides the border color. Only activity keeps the pointer visible at the screen edge.
		if (game_voice_is_active() && voice_player_is_speaking(player_slot))
		{
			list->has_border = true;
			list->secondary_color.rgb = *(color3f *)g_color_rgb_white;
		}
		else
		{
			switch ((char)info->waypoint_action)
			{
			case k_no_marker_activity:
				list->secondary_color = *player_get_marker_color(g_render_view_storage.view_context.local_user);
				break;
			case k_marker_activity_firing:
				list->has_border = true;
				list->secondary_color.rgb = *g_color_rgb_yellow;
				break;
			case k_marker_activity_white:
				list->has_border = true;
				list->secondary_color.rgb = *(color3f *)g_color_rgb_white;
				break;
			case k_marker_activity_damaged:
				list->has_border = true;
				list->secondary_color.rgb = *g_color_rgb_red;
				break;
			case k_marker_activity_lean_right:
				list->has_border = true;
				list->secondary_color.rgb = *g_color_rgb_blue;
				break;
			case k_marker_activity_lean_left:
				list->has_border = true;
				list->secondary_color.rgb = *g_color_rgb_gray;
				break;
			default:
				list->has_border = true;
				list->secondary_color.rgb = *g_color_rgb_red;
				break;
			}
		}
	}
	else if (info->has_death_marker && info->death_marker_duration_ticks)
	{
		// The red fill shows how much of the respawn delay has elapsed.
		list->position = info->death_position;
		list->primary_color.rgb = *g_color_rgb_red;
		list->secondary_color.rgb = *g_color_rgb_red;
		list->fill_fraction = 1.0f - (real)(short)info->death_marker_remaining_ticks /
			(real)(short)info->death_marker_duration_ticks;
		list->items[0].kind = k_death_marker_icon;
		list->items[0].primary_color.rgb = *g_color_rgb_red;
		list->items[0].secondary_color.rgb = *g_color_rgb_red;
	}
	else
	{
		result = false;
	}

	return result;
}
