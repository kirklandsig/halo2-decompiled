// @flags /O2 /arch:SSE /Gr
/* The state of the running cutscene: the letterbox, the titles and the subtitle on the screen, and
   whether a cutscene is playing. Here it is set up, reset for a map and advanced each tick;
   cutscene_draw.cpp draws it. */

#include "base_definitions.h"
#include "x87_round.h"
#include "camera_storage.h"
#include "game_state_memory.h"
#include "globals.h"
#include "render_view_records.h"
#include "language.h"
#include "game_loop.h"
#include "player_slots.h"
#include <string.h>
#include "cutscene_state.h"
#include "localized_string_tables.h"
#include "shader_pass_parameters.h"

enum
{
	k_cutscene_title_slot_count = 4,
	k_cutscene_subtitle_text_length = 256,
	/* The eight languages of e_language plus entry 8. */
	k_map_language_count = 9
};

/* Values of s_player_profile::subtitles: default shows subtitles when the map and game languages differ. */
enum
{
	_subtitles_default = 0,
	_subtitles_on = 1,
	_subtitles_off = 2
};

#define k_subtitle_fade_out_seconds 1.5f
#define k_letterbox_maximum_bar_fraction 0.125f

/* Clearing these four words sets both fields of every title slot in s_cutscene_overlay_view to NONE. */
struct s_unknown_ids
{
	long values[k_cutscene_title_slot_count];
};

/* The cutscene state. letterbox_fade goes from 0, no bars, to 1, full bars. s_cutscene_overlay_view shows the
   titles and the subtitle in the same bytes. */
struct s_cutscene_globals
{
	real letterbox_fade;
	bool shows_letterbox;
	bool is_playing;
	byte unknown06[2];
	s_unknown_ids ids;
	byte unknown18[0xa];
	bool requires_revert_check;
	byte unknown23;
};

s_cutscene_globals *g_cutscene_globals;

PRIVATE __forceinline void ids_clear(s_unknown_ids *ids)
{
	memset(ids, 0xff, sizeof(*ids));
}

// Allocates the cutscene state in the game state, which is saved with the game, and clears it.
// @retail 0x13bf00
void cutscene_initialize(void)
{
	g_cutscene_globals = (s_cutscene_globals *)game_state_reserve_block("unknown", "unknown", sizeof(s_cutscene_globals));
	memset(g_cutscene_globals, 0, sizeof(*g_cutscene_globals));
}

// Clears the cutscene state and all titles for a new map. In the campaign the letterbox is already
// fully shown.
// @retail 0x13bf60
void cutscene_state_reset(void)
{
	s_cutscene_globals *state = g_cutscene_globals;

	memset(state, 0, sizeof(*state));
	ids_clear(&state->ids);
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

/* A title on the screen: its index in the scenario, or NONE for a free slot, and the ticks it has been shown.
   The ticks are negative while the title waits to appear. */
struct s_title_state
{
	short index;
	short ticks;
};

/* The cutscene state with its titles and subtitle. */
struct s_cutscene_overlay_view
{
	real fade;
	bool fading_in;
	byte unknown05[3];
	s_title_state titles[k_cutscene_title_slot_count];
	long subtitle_string_id;
	real timer;
};

/* Scenario title times are in seconds. */
struct s_title_definition
{
	byte unknown00[0x1c];
	real fade_out_start_time;
	real fade_out_time;
};

struct s_scenario_titles_view
{
	byte unknown000[0x1f0];
	long title_count;
	s_title_definition *titles;
};

// Puts a title of the scenario in a free slot, to appear after the given seconds. With four titles already
// there, the new one is dropped.
// @retail 0x13c1e0
void __stdcall cutscene_title_show(short title_index, real seconds)
{
	s_cutscene_overlay_view *state = (s_cutscene_overlay_view *)g_cutscene_globals;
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
		state->titles[slot_index].ticks = (short)-real_to_long(g_game_time_globals->ticks_per_second * seconds);
	}
}

// Counts down the time of the subtitle and clears the subtitle when it is over.
static inline void timer_update()
{
	s_cutscene_overlay_view *state = (s_cutscene_overlay_view *)g_cutscene_globals;
	if (state->subtitle_string_id)
	{
		state->timer -= g_game_time_globals->seconds_per_tick;
		if (0.0f >= state->timer)
		{
			memset(&state->subtitle_string_id, 0, sizeof(state->subtitle_string_id) + sizeof(state->timer));
		}
	}
}

// Advances the letterbox, the titles and the subtitle by one tick and removes the titles that have faded out.
// The letterbox takes one second to appear or to go.
// @retail 0x13c680
void cutscene_update(void)
{
	s_game_time_globals *game_time = g_game_time_globals;
	timer_update();

	s_cutscene_overlay_view *state = (s_cutscene_overlay_view *)g_cutscene_globals;
	if (state)
	{
		s_scenario_titles_view *scenario = (s_scenario_titles_view *)g_scenario;
		if (state->fading_in || state->fade > 0.0f)
		{
			real fade;
			if (state->fading_in)
			{
				fade = game_time->seconds_per_tick + state->fade;
				state->fade = fade;
				if (fade > 1.0f)
				{
					fade = 1.0f;
				}
			}
			else
			{
				fade = state->fade - game_time->seconds_per_tick;
				state->fade = fade;
				if (!(fade > 0.0f))
				{
					fade = 0.0f;
				}
			}
			state->fade = fade;
		}

		s_title_state *title = state->titles;
		long count = k_cutscene_title_slot_count;
		do
		{
			short index = title->index;
			long pinned = index < 0 ? 0 : (index > scenario->title_count - 1 ? scenario->title_count - 1 : index);
			if (pinned == index)
			{
				s_title_definition *definition = &scenario->titles[index];
				title->ticks++;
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

// Shows a subtitle of the scenario for the given seconds, if its string exists. The 1.5 seconds added to the
// time are those in which it fades out (display_text_get_alpha).
// @retail 0x13cb50
void cutscene_subtitle_show(long string_handle, real seconds)
{
	if (g_scenario)
	{
		word string[k_cutscene_subtitle_text_length];
		string[0] = 0;
		localized_text_copy(g_scenario->subtitle_strings_index, string_handle, string);
		if (string[0])
		{
			s_cutscene_overlay_view *state = (s_cutscene_overlay_view *)g_cutscene_globals;
			state->subtitle_string_id = string_handle;
			state->timer = seconds + k_subtitle_fade_out_seconds;
		}
	}
}

// Returns the part of the screen's height that each letterbox bar covers, at most one eighth. On a widescreen
// display the bars appear only while the main menu is running.
static __forceinline real cutscene_letterbox_get_fraction(void)
{
	real result = 0.0f;
	if ((g_current_game && g_current_game->map_active && g_current_game->active_bsp_index != NONE && g_current_game->game_type == _game_loop_state_main_menu) || !g_video_widescreen_enabled)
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

/* A player profile (s_player_profile_settings in screen_widgets.h) with its subtitle setting: 0 shows
   subtitles only where the language of the map is not the game's, 1 always, 2 never. */
struct s_subtitle_profile_view
{
	byte unknown000[0x151];
	byte subtitles;
	byte unknown152[0x1e0 - 0x152];
};

struct s_subtitle_slot_view
{
	dword flags0 : 4;
	dword signed_in : 1;
	dword : 27;
	byte unknown004[0x18 - 0x4];
	s_subtitle_profile_view profile;
	byte unknown1f8[0xc70 - 0x1f8];
};

struct s_language_globals_view
{
	byte unknown000[0xac];
	long language;
};

static inline s_subtitle_slot_view *subtitle_slot_get(long index)
{
	return index != NONE ? (s_subtitle_slot_view *)&g_player_slots[index] : NULL;
}

// Tells whether any signed in player wants subtitles. The language of the map comes from the globals tag and
// defaults to English if the tag has no valid one. get_current_language is called for its effect: it sets
// g_game_language the first time.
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
		if (globals->language >= 0 && globals->language < k_map_language_count)
		{
			map_language = globals->language;
		}
	}

	for (slot_index = 0; slot_index != NONE; slot_index = player_slot_iterate_next(slot_index))
	{
		if (TEST_FIELD_BIT(g_player_slots[slot_index].signed_in))
		{
			s_subtitle_slot_view *slot = subtitle_slot_get(slot_index);
			s_subtitle_profile_view profile;

			if (slot && (*(byte *)slot & _player_slot_flag_signed_in))
			{
				profile = slot->profile;
			}
			else
			{
				memset(&profile, 0, sizeof(profile));
			}
			if (profile.subtitles == _subtitles_on)
			{
				result = true;
			}
			else if (profile.subtitles == _subtitles_default && g_game_language != map_language)
			{
				result = true;
			}
		}
	}

	return result;
}
