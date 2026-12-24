// @flags /O2 /arch:SSE /Gr
/* CUTSCENE_STATE.CPP: the lifecycle callbacks of entry 53 */

#include "base_definitions.h"
#include "x87_round.h"
#include "camera_storage.h"
#include "game_state_memory.h"
#include "globals.h"
#include "render_view_records.h"
#include "language.h"
#include <string.h>

struct s_unknown_ids
{
	long values[4];
};

struct s_cutscene_globals
{
	real unknown0;
	bool flag4;
	bool flag5;
	byte unknown06[2];
	s_unknown_ids ids;
	byte unknown18[0xa];
	bool flag22;
	byte unknown23;
};

s_cutscene_globals *g_510c50;

PRIVATE __forceinline void ids_clear(s_unknown_ids *ids)
{
	memset(ids, 0xff, sizeof(*ids));
}

// Allocates the cutscene state in the saved game state and clears it.
// @retail 0x13bf00
void cutscene_initialize(void)
{
	g_510c50 = (s_cutscene_globals *)game_state_reserve_block("unknown", "unknown", sizeof(s_cutscene_globals));
	memset(g_510c50, 0, sizeof(*g_510c50));
}

// Clears the cutscene state and all titles, with the letterbox already shown in the campaign.
// @retail 0x13bf60
void cutscene_state_reset(void)
{
	s_cutscene_globals *data = g_510c50;

	memset(data, 0, sizeof(*data));
	ids_clear(&data->ids);
	if (g_4e6948->state == 1)
	{
		data->flag4 = true;
		data->unknown0 = 1.0f;
	}
}

// Marks that no cutscene is playing, and hides the letterbox outside the campaign.
// @retail 0x13bfc0
void cutscene_state_stop(void)
{
	if (g_4e6948->state != 1)
	{
		g_510c50->flag4 = false;
	}
	g_510c50->flag5 = false;
	g_510c50->flag22 = false;
}

/* the titles showing: a title index and the ticks it has shown */
struct s_title_state
{
	short index;
	short ticks;
};

struct s_cutscene_overlay_view
{
	real fade;
	bool fading_in;
	byte unknown05[3];
	s_title_state titles[4];
	long timer_index;
	real timer;
};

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

// Puts a title of the scenario in a free slot, to appear after the given seconds.
// @retail 0x13c1e0
void __stdcall cutscene_title_show(short title_index, real seconds)
{
	s_cutscene_overlay_view *data = (s_cutscene_overlay_view *)g_510c50;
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
		data->titles[i].ticks = (short)-real_to_long(g_510c54->field_2_3 * seconds);
	}
}

static inline void timer_update()
{
	s_cutscene_overlay_view *data = (s_cutscene_overlay_view *)g_510c50;
	if (data->timer_index)
	{
		data->timer -= g_510c54->rate;
		if (0.0f >= data->timer)
		{
			memset(&data->timer_index, 0, 8);
		}
	}
}

// Advances the letterbox, the times of the titles and the subtitle by one tick, and ends old ones.
// @retail 0x13c680
void cutscene_update(void)
{
	s_game_time_globals *game_time = g_510c54;
	timer_update();

	s_cutscene_overlay_view *data = (s_cutscene_overlay_view *)g_510c50;
	if (data)
	{
		s_scenario_titles_view *globals = (s_scenario_titles_view *)g_4e0350;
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
	if (g_510c50)
	{
		result = g_510c50->flag5;
	}
	return result;
}

void localized_text_copy(long tag_index, long string_handle, word *buffer);

struct s_scenario_subtitles_view
{
	byte unknown000[0x35c];
	long strings_tag_index;
};

// Shows a subtitle of the scenario for the given seconds, if its string exists.
// @retail 0x13cb50
void cutscene_subtitle_show(long string_handle, real seconds)
{
	if (g_4e0350)
	{
		word string[256];
		string[0] = 0;
		localized_text_copy(((s_scenario_subtitles_view *)g_4e0350)->strings_tag_index, string_handle, string);
		if (string[0])
		{
			s_cutscene_overlay_view *data = (s_cutscene_overlay_view *)g_510c50;
			data->timer_index = string_handle;
			data->timer = seconds + 1.5f;
		}
	}
}

/* the window bounds (radar_blips.cpp, new_hud_state_and_layouts.cpp) */

/* defined with its other readers in src/shader_pass_parameters.cpp: one flag at 0x485ac2 */
extern byte g_485ac2;

static __forceinline real cutscene_letterbox_get_fraction(void)
{
	real result = 0.0f;
	if ((g_4e6948 && g_4e6948->flag && g_4e6948->index != NONE && g_4e6948->state == 3) || !g_485ac2)
	{
		result = g_510c50->unknown0 * 0.125f;
	}
	return result;
}

/* the screen between the letterbox bars, and the two bars */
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

/* a player profile's subtitle setting (0x1e0 bytes; s_player_profile_settings
   in screen_widgets.h) */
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
	return index != NONE ? (s_subtitle_slot_view *)&g_54e8e0[index] : NULL;
}

/* the slot after this one (player_slot_iterator.cpp) */
long player_slot_iterate_next(long index);

/* whether a signed in player wants subtitles: always, or when the map's
   language isn't the game's */
// @retail 0x13cbf0
bool cutscene_subtitles_are_wanted(void)
{
	long map_language;
	long index;

	bool result = false;
	get_current_language();
	map_language = 0;
	if (g_4e0350)
	{
		s_language_globals_view *globals = (s_language_globals_view *)g_4e034c;
		if (globals->language >= 0 && globals->language < 9)
		{
			map_language = globals->language;
		}
	}

	for (index = 0; index != NONE; index = player_slot_iterate_next(index))
	{
		if (TEST_FIELD_BIT(g_54e8e0[index].flag4))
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
			else if (profile.subtitles == 0 && g_47ff38 != map_language)
			{
				result = true;
			}
		}
	}

	return result;
}
