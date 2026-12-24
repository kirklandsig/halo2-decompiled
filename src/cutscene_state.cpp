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
#include <string.h>

/* Clearing these four words sets both fields of every title slot in s_cutscene_overlay_view to NONE. */
struct s_unknown_ids
{
	long values[4];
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

// Clears the cutscene state and all titles for a new map. In the campaign (state 1) the letterbox is already
// fully shown.
// @retail 0x13bf60
void cutscene_state_reset(void)
{
	s_cutscene_globals *data = g_cutscene_globals;

	memset(data, 0, sizeof(*data));
	ids_clear(&data->ids);
	if (g_current_game_options->state == 1)
	{
		data->shows_letterbox = true;
		data->letterbox_fade = 1.0f;
	}
}

// Marks the cutscene as stopped at map end. Outside the campaign it also clears the letterbox request.
// @retail 0x13bfc0
void cutscene_state_stop(void)
{
	if (g_current_game_options->state != 1)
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

/* The cutscene state (s_cutscene_globals) with its titles and its subtitle. timer_index is the string
   handle of the subtitle, 0 for none, and timer the seconds it has left. */
struct s_cutscene_overlay_view
{
	real fade;
	bool fading_in;
	byte unknown05[3];
	s_title_state titles[4];
	long timer_index;
	real timer;
};

/* The times of a scenario title, in seconds. fade_in_time is the moment the fade out starts and up_time the
   length of the fade out (fade_out_start_time and fade_out_time in cutscene_draw.cpp). */
struct s_title_definition
{
	byte unknown00[0x1c];
	real fade_in_time;
	real up_time;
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
	s_cutscene_overlay_view *data = (s_cutscene_overlay_view *)g_cutscene_globals;
	short i;
	for (i = 0; i < 4; i++)
	{
		if (data->titles[i].index == NONE)
		{
			break;
		}
	}
	if (i < 4)
	{
		data->titles[i].index = title_index;
		data->titles[i].ticks = (short)-real_to_long(g_game_time_globals->ticks_per_second * seconds);
	}
}

// Counts down the time of the subtitle and clears the subtitle when it is over.
static inline void timer_update()
{
	s_cutscene_overlay_view *data = (s_cutscene_overlay_view *)g_cutscene_globals;
	if (data->timer_index)
	{
		data->timer -= g_game_time_globals->rate;
		if (0.0f >= data->timer)
		{
			memset(&data->timer_index, 0, 8);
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

	s_cutscene_overlay_view *data = (s_cutscene_overlay_view *)g_cutscene_globals;
	if (data)
	{
		s_scenario_titles_view *globals = (s_scenario_titles_view *)g_scenario;
		if (data->fading_in || data->fade > 0.0f)
		{
			real fade;
			if (data->fading_in)
			{
				fade = game_time->rate + data->fade;
				data->fade = fade;
				if (fade > 1.0f)
				{
					fade = 1.0f;
				}
			}
			else
			{
				fade = data->fade - game_time->rate;
				data->fade = fade;
				if (!(fade > 0.0f))
				{
					fade = 0.0f;
				}
			}
			data->fade = fade;
		}

		s_title_state *title = data->titles;
		long count = 4;
		do
		{
			short index = title->index;
			long pinned = index < 0 ? 0 : (index > globals->title_count - 1 ? globals->title_count - 1 : index);
			if (pinned == index)
			{
				s_title_definition *definition = &globals->titles[index];
				title->ticks++;
				real duration = definition->up_time + definition->fade_in_time;
				if (title->ticks * game_time->rate >= duration)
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

void localized_text_copy(long tag_index, long string_handle, word *buffer);

struct s_scenario_subtitles_view
{
	byte unknown000[0x35c];
	long strings_tag_index;
};

// Shows a subtitle of the scenario for the given seconds, if its string exists. The 1.5 seconds added to the
// time are those in which it fades out (display_text_get_alpha).
// @retail 0x13cb50
void cutscene_subtitle_show(long string_handle, real seconds)
{
	if (g_scenario)
	{
		word string[256];
		string[0] = 0;
		localized_text_copy(((s_scenario_subtitles_view *)g_scenario)->strings_tag_index, string_handle, string);
		if (string[0])
		{
			s_cutscene_overlay_view *data = (s_cutscene_overlay_view *)g_cutscene_globals;
			data->timer_index = string_handle;
			data->timer = seconds + 1.5f;
		}
	}
}

extern byte g_video_widescreen_enabled;

// Returns the part of the screen's height that each letterbox bar covers, at most one eighth. On a widescreen
// display the bars appear only while the main menu is running (state 3).
static __forceinline real cutscene_letterbox_get_fraction(void)
{
	real result = 0.0f;
	if ((g_current_game_options && g_current_game_options->flag && g_current_game_options->index != NONE && g_current_game_options->state == 3) || !g_video_widescreen_enabled)
	{
		result = g_cutscene_globals->letterbox_fade * 0.125f;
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

long player_slot_iterate_next(long index);

// Tells whether any signed in player wants subtitles. The language of the map comes from the globals tag and
// is 0, English, if the tag has no valid one. get_current_language is called for its effect: it sets
// g_game_language the first time.
// @retail 0x13cbf0
bool cutscene_subtitles_are_wanted(void)
{
	long map_language;
	long index;

	bool result = false;
	get_current_language();
	map_language = 0;
	if (g_scenario)
	{
		s_language_globals_view *globals = (s_language_globals_view *)g_globals_tag;
		if (globals->language >= 0 && globals->language < 9)
		{
			map_language = globals->language;
		}
	}

	for (index = 0; index != NONE; index = player_slot_iterate_next(index))
	{
		if (TEST_FIELD_BIT(g_player_slots[index].signed_in))
		{
			s_subtitle_slot_view *slot = subtitle_slot_get(index);
			s_subtitle_profile_view profile;

			if (slot && (*(byte *)slot & 0x10))
			{
				profile = slot->profile;
			}
			else
			{
				memset(&profile, 0, sizeof(profile));
			}
			if (profile.subtitles == 1)
			{
				result = true;
			}
			else if (profile.subtitles == 0 && g_game_language != map_language)
			{
				result = true;
			}
		}
	}

	return result;
}
