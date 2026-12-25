// @flags /O2 /arch:SSE /Gr
/* Builds the marker that multiplayer games show over a player: at the head of the player's unit, colored by
   voice chat and activity, or for a while at the place where the player died. */

#include "string_handles.h"
#include "base_definitions.h"
#include "font_loading.h"
#include "globals.h"
#include "actor_shared_records.h"
#include "map_marker_lists.h"
#include "network_voice_state.h"

#include "view_context_storage.h"
#include "player_hud_markers.h"

/* the players (0x21c bytes each), as this file sees them */
struct s_marker_player
{
	byte unknown00[0x2c];
	long unit_index;
	byte unknown30[0x88 - 0x30];
	byte type;
	byte unknown89[0x21c - 0x89];
};

/* the constant colors (pointers to white, grey, black, red, blue, yellow) */
extern point3f *g_color_rgb_white;
color3f *g_color_rgb_gray = (color3f *)&g_color_opaque_gray.red;
color3f *g_color_rgb_red = (color3f *)&g_color_opaque_red.red;
color3f *g_color_rgb_blue = (color3f *)&g_color_opaque_blue.red;
color3f *g_color_rgb_yellow = (color3f *)&g_color_opaque_yellow.red;

/* the voice object; its initialized flag is at +4 (network_voice.h) */
class c_voice_xhv;
extern c_voice_xhv g_voice_xhv;
extern long g_render_player_view_count;

bool voice_player_is_speaking(long player_index);

/* whether voice chat runs in its mode for a running game */
static inline bool engine_mode_one_active()
{
	bool result = false;

	if (g_voice_globals.initialized && (*(bool *)((byte *)&g_voice_xhv + 4)))
		result = g_voice_globals.mode == 1;
	return result;
}

static inline s_marker_player *marker_player_get(long player_index)
{
	return (s_marker_player *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_marker_player));
}

/* the line height of a font of the font table, or 10 if it is not loaded */
static inline long player_marker_get_font_height(long font)
{
	long index = g_font_index_table[font];
	s_font_header *header = font_get(index);
	long result = 10;

	if (header)
		result = header->leading_height + header->descending_height + header->ascending_height;
	return result;
}

// Builds a marker for hud_marker_draw_list. The viewer's type sets the head marker's primary color.
// Speaking in game chat overrides the marker state's secondary color with white. Without a unit,
// the marker needs a valid death position and nonzero respawn time. It fills in red as time runs out.
// @retail 0x162550
bool player_marker_build(long player_index, s_marker_list *list)
{
	long absolute_index = player_index & 0xffff;
	s_marker_player *player = marker_player_get(player_index);
	s_game_engine_player_state *info = &g_multiplayer_match_state->players[absolute_index];
	bool result = true;
	short height = (short)player_marker_get_font_height(g_render_player_view_count > 1 ? 5 : 6);

	list->base_height = 0.05f;
	list->b0 = false;
	list->b1 = false;
	list->label_index = 1;
	list->maximum_lift = 0.0f;
	list->screen_height_offset = (real)height;
	list->ignored_object_index = player->unit_index;
	list->alpha = 1.0f;
	list->fill_fraction = 1.0f;
	list->count = 1;
	list->items[0].kind = 3;
	list->items[0].a = *(s_color_bits *)g_color_rgb_black;
	list->items[0].b = *(s_color_bits *)g_color_rgb_black;
	list->items[0].r = 0.0f;
	list->items[0].index = player_index;

	if (player->unit_index != NONE)
	{
		s_object_marker marker;

		list->b0 = info->waypoint_action != 0;
		object_find_markers(player->unit_index, _marker_head, &marker, 1, false);
		list->position = marker.matrix.position;

		s_color_bits *color = (s_color_bits *)&g_hud_marker_style_colors[0].red;
		if (g_render_view_storage.view_context.local_user != NONE)
		{
			long local_player_index = g_local_player_assignments->entries[g_render_view_storage.view_context.local_user];

			if (local_player_index != NONE)
			{
				s_marker_player *local_player = marker_player_get(local_player_index);

				if (local_player->type == 1 || local_player->type == 3)
					color = (s_color_bits *)&g_hud_marker_style_colors[1].red;
			}
		}
		list->primary_color = *color;

		if (engine_mode_one_active() && voice_player_is_speaking(absolute_index))
		{
			list->b1 = true;
			list->secondary_color = *(s_color_bits *)g_color_rgb_white;
		}
		else
		{
			switch ((char)info->waypoint_action)
			{
			case 0:
				list->secondary_color = *player_get_marker_color(g_render_view_storage.view_context.local_user);
				break;
			case 1:
				list->b1 = true;
				list->secondary_color = *(s_color_bits *)g_color_rgb_yellow;
				break;
			case 2:
				list->b1 = true;
				list->secondary_color = *(s_color_bits *)g_color_rgb_white;
				break;
			case 3:
				list->b1 = true;
				list->secondary_color = *(s_color_bits *)g_color_rgb_red;
				break;
			case 4:
				list->b1 = true;
				list->secondary_color = *(s_color_bits *)g_color_rgb_blue;
				break;
			case 5:
				list->b1 = true;
				list->secondary_color = *(s_color_bits *)g_color_rgb_gray;
				break;
			default:
				list->b1 = true;
				list->secondary_color = *(s_color_bits *)g_color_rgb_red;
				break;
			}
		}
	}
	else if (info->has_death_marker && info->death_marker_duration_ticks)
	{
		list->position = info->death_position;
		list->primary_color = *(s_color_bits *)g_color_rgb_red;
		list->secondary_color = *(s_color_bits *)g_color_rgb_red;
		list->fill_fraction = 1.0f - (real)(short)info->death_marker_remaining_ticks / (real)(short)info->death_marker_duration_ticks;
		list->items[0].kind = 4;
		list->items[0].a = *(s_color_bits *)g_color_rgb_red;
		list->items[0].b = *(s_color_bits *)g_color_rgb_red;
	}
	else
	{
		result = false;
	}

	return result;
}
