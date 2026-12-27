// @flags /O2 /arch:SSE /Gr
/* Keeps track of cutscene playback, the letterbox bars, titles and the subtitle.
   This file sets up the saved state and resets it for each map. Start at cutscene_update
   to see what changes each tick. cutscene_draw.cpp draws the result.
   cutscene_subtitles_are_wanted checks player preferences and the game and map languages
   to decide whether to show subtitles. */

#include "base_definitions.h"
#include "layout_checks.h"
#include "x87_round.h"
#include "camera_storage.h"
#include "game_state_memory.h"
#include "globals.h"
#include "render_view_records.h"
#include "language.h"
#include "game_loop.h"
#include "player_slots.h"
#include "settings_menu_rows.h"
#include <string.h>
#include "cutscene_state.h"
#include "localized_string_tables.h"
#include "shader_pass_parameters.h"

/* the part of the screen's height that a full letterbox bar covers */
#define k_letterbox_maximum_bar_fraction 0.125f

s_cutscene_globals *g_cutscene_globals;

// Frees every title slot: index and ticks both become NONE.
PRIVATE __forceinline void titles_clear(s_title_state *titles)
{
	memset(titles, 0xff, k_cutscene_title_slot_count * sizeof(*titles));
}

// Allocates the cutscene state in the game state, which is saved with the game, and clears it.
// @retail 0x13bf00
void cutscene_initialize(void)
{
	g_cutscene_globals = (s_cutscene_globals *)game_state_reserve_block("unknown", "unknown", sizeof(s_cutscene_globals));
	memset(g_cutscene_globals, 0, sizeof(*g_cutscene_globals));
}

// Clears the cutscene state and all titles for a new map. In the campaign the letterbox fade is already
// at its maximum.
// @retail 0x13bf60
void cutscene_state_reset(void)
{
	s_cutscene_globals *state = g_cutscene_globals;

	memset(state, 0, sizeof(*state));
	titles_clear(state->titles);
	if (g_current_game->game_type == _game_state_campaign)
	{
		state->shows_letterbox = true;
		state->letterbox_fade = 1.0f;
	}
}

// Marks the cutscene as stopped at map end. Outside the campaign it also clears the letterbox request.
// @retail 0x13bfc0
void cutscene_state_stop(void)
{
	if (g_current_game->game_type != _game_state_campaign)
	{
		g_cutscene_globals->shows_letterbox = false;
	}
	g_cutscene_globals->is_playing = false;
	g_cutscene_globals->requires_revert_check = false;
}

// Puts a title of the scenario in a free slot, to appear after the given seconds. With four titles already
// there, the new one is dropped.
// @retail 0x13c1e0
void __stdcall cutscene_title_show(short title_index, real delay_seconds)
{
	s_cutscene_globals *state = g_cutscene_globals;
	short slot_index;
	for (slot_index = 0; slot_index < k_cutscene_title_slot_count; slot_index++)
	{
		if (state->titles[slot_index].index == NONE)
		{
			break;
		}
	}
	if (slot_index < k_cutscene_title_slot_count)
	{
		state->titles[slot_index].index = title_index;
		state->titles[slot_index].ticks =
			(short)-real_to_long(g_game_time_globals->ticks_per_second * delay_seconds);
	}
}

// Counts down the time of the subtitle and clears the subtitle when it is over.
static inline void cutscene_subtitle_update()
{
	s_cutscene_globals *state = g_cutscene_globals;
	if (state->subtitle.string_handle)
	{
		state->subtitle.seconds_left -= g_game_time_globals->seconds_per_tick;
		if (0.0f >= state->subtitle.seconds_left)
		{
			memset(&state->subtitle, 0, sizeof(state->subtitle));
		}
	}
}

// Advances the letterbox, the titles and the subtitle by one tick and removes the titles that have faded out.
// The letterbox takes one second to appear or to go.
// @retail 0x13c680
void cutscene_update(void)
{
	s_game_time_globals *game_time = g_game_time_globals;
	cutscene_subtitle_update();

	s_cutscene_globals *state = g_cutscene_globals;
	if (state)
	{
		// Both the count and the title array use this saved pointer. Reading g_scenario again changes the code.
		s_loaded_scenario *scenario = g_scenario;
		// The same fade controls bar height and opacity.
		if (state->shows_letterbox || state->letterbox_fade > 0.0f)
		{
			real fade;
			if (state->shows_letterbox)
			{
				fade = game_time->seconds_per_tick + state->letterbox_fade;
				state->letterbox_fade = fade;
				if (fade > 1.0f)
				{
					fade = 1.0f;
				}
			}
			else
			{
				fade = state->letterbox_fade - game_time->seconds_per_tick;
				state->letterbox_fade = fade;
				if (!(fade > 0.0f))
				{
					fade = 0.0f;
				}
			}
			state->letterbox_fade = fade;
		}

		// Delayed titles count up from negative ticks. The scenario stores the signed title count
		// as four bytes. Only indices unchanged by clamping name a title.
		s_title_state *title = state->titles;
		long count = k_cutscene_title_slot_count;
		do
		{
			short index = title->index;
			long pinned = index < 0 ? 0 :
				(index > *(long const *)scenario->title_count - 1 ?
					*(long const *)scenario->title_count - 1 : index);
			if (pinned == index)
			{
				s_cutscene_title_definition *definition = &scenario->cutscene_titles[index];
				title->ticks++;
				// Free the slot when the title finishes fading out.
				real duration = definition->fade_out_time + definition->fade_out_start_time;
				if (title->ticks * game_time->seconds_per_tick >= duration)
				{
					title->index = NONE;
					title->ticks = NONE;
				}
			}
			title++;
		} while (--count);
	}
}

// Returns whether a script has started a cutscene and not yet ended it.
// @retail 0x13cb40
bool cutscene_is_playing(void)
{
	bool result = false;
	if (g_cutscene_globals)
	{
		result = g_cutscene_globals->is_playing;
	}
	return result;
}

// Sets the current subtitle for the given number of seconds plus 1.5 seconds for the fade out
// (display_text_get_alpha). A missing scenario or an empty or missing string leaves the current
// subtitle alone. cutscene_draw_subtitle checks whether to display it.
// @retail 0x13cb50
void cutscene_subtitle_show(long string_handle, real seconds)
{
	if (g_scenario)
	{
		word string[k_localized_text_capacity];
		string[0] = 0;
		localized_text_copy(g_scenario->subtitle_strings_index, string_handle, string);
		if (string[0])
		{
			s_cutscene_globals *state = g_cutscene_globals;
			state->subtitle.string_handle = string_handle;
			state->subtitle.seconds_left = seconds + k_subtitle_fade_seconds;
		}
	}
}

// Returns the part of the screen's height that each letterbox bar covers now. On a widescreen display the bars
// appear only while the main menu is running.
static __forceinline real cutscene_letterbox_get_fraction(void)
{
	real result = 0.0f;
	if ((g_current_game && g_current_game->map_active && g_current_game->active_bsp_index != NONE &&
		g_current_game->game_type == _game_loop_state_main_menu) || !g_video_widescreen_enabled)
	{
		result = g_cutscene_globals->letterbox_fade * k_letterbox_maximum_bar_fraction;
	}
	return result;
}

// Gets the part of the screen between the letterbox bars, and the rectangles of the two bars.
// @retail 0x13ccf0
void cutscene_letterbox_get_rectangles(short_rectangle2d *screen, short_rectangle2d *top_bar, short_rectangle2d *bottom_bar)
{
	real letterbox = cutscene_letterbox_get_fraction();
	real height;

	height = (real)(g_render_view_storage.camera.bottom - g_render_view_storage.camera.top);
	screen->left = (short)real_to_long((real)g_render_view_storage.camera.left);
	screen->right = (short)real_to_long((real)g_render_view_storage.camera.right);
	letterbox *= height;
	screen->top = (short)real_to_long((real)g_render_view_storage.camera.top + letterbox);
	screen->bottom = (short)real_to_long((real)g_render_view_storage.camera.bottom - letterbox);
	top_bar->left = (short)real_to_long((real)g_render_view_storage.camera.left);
	top_bar->right = (short)real_to_long((real)g_render_view_storage.camera.right);
	top_bar->top = (short)real_to_long((real)g_render_view_storage.camera.top);
	top_bar->bottom = (short)real_to_long((real)g_render_view_storage.camera.top + letterbox);
	bottom_bar->left = (short)real_to_long((real)g_render_view_storage.camera.left);
	bottom_bar->right = (short)real_to_long((real)g_render_view_storage.camera.right);
	bottom_bar->top = (short)real_to_long((real)g_render_view_storage.camera.bottom - letterbox);
	bottom_bar->bottom = (short)real_to_long((real)g_render_view_storage.camera.bottom);
}

/* The language that the map's globals tag was made for. */
struct s_language_globals_view
{
	byte unknown000[0xac];
	long language;
};

// Returns the controller slot with its player profile, or NULL for NONE.
// The shared slot record exposes the sign-in flags. This view also gives the full profile.
static inline s_player_slot_view *subtitle_slot_get(long index)
{
	return index != NONE ? (s_player_slot_view *)&g_player_slots[index] : NULL;
}

// Returns whether any signed-in player wants subtitles. On always requests them. Default requests them
// when the game and map languages differ. The map language defaults to English.
// get_current_language initializes g_game_language if it is still NONE.
// @retail 0x13cbf0
bool cutscene_subtitles_are_wanted(void)
{
	long map_language;
	long slot_index;

	bool result = false;
	get_current_language();
	map_language = _language_english;
	if (g_scenario)
	{
		s_language_globals_view *globals = (s_language_globals_view *)g_globals_tag;
		if (globals->language >= 0 && globals->language < k_language_count)
		{
			map_language = globals->language;
		}
	}

	for (slot_index = 0; slot_index != NONE; slot_index = player_slot_iterate_next(slot_index))
	{
		if (TEST_FIELD_BIT(g_player_slots[slot_index].signed_in))
		{
			s_player_slot_view *slot = subtitle_slot_get(slot_index);
			s_player_profile profile;

			if (slot && (slot->flags & _player_slot_flag_signed_in))
			{
				profile = slot->profile;
			}
			else
			{
				memset(&profile, 0, sizeof(profile));
			}
			if (profile.subtitles == _subtitle_setting_on)
			{
				result = true;
			}
			else if (profile.subtitles == _subtitle_setting_default && g_game_language != map_language)
			{
				result = true;
			}
		}
	}

	return result;
}
