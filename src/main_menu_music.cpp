// @flags /O1 /arch:SSE /Gr
/* The focused screen controls the main menu's looping music. The menu allows time
   for silence before the attract movie or a campaign map starts. */

#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "main_menu_music.h"
#include "ui_definition.h"
#include "level_catalog.h"
#include "window_manager.h"
#include "object_looping_sound_playback.h"
#include "loading.h"
#include "map_tags_and_load_progress.h"
#include "record_pool.h"

/* The idle timer clears this flag one silence interval before the attract movie is due. */
extern bool g_attract_mode_music_allowed;

#if !GAME_BUILD // The PC version keeps the interface clock in the window manager.
extern dword g_window_manager_time_ms;
#endif

/* Without the interface globals, the menu has no music tag and the silence interval is zero. */
// @retail 0x235b46
long main_menu_music_tag_index()
{
	long result = NONE;
	s_ui_globals_definition *ui_globals = ui_definition_get();

	if (ui_globals)
	{
		result = ui_globals->main_menu_music.tag_index;
	}
	return result;
}

// @retail 0x235ca9
dword main_menu_music_silence_time()
{
	dword result = 0;
	s_ui_globals_definition *ui_globals = ui_definition_get();

	if (ui_globals)
	{
		result = ui_globals->main_menu_music_silence_time;
	}
	return result;
}

// @retail 0x235b5d
void main_menu_music_start(s_main_menu_music *music)
{
	long tag_index = main_menu_music_tag_index();

	if (tag_index != NONE)
	{
		music->sound_index = looping_sound_create(tag_index, NONE, 1.0f);
	}
}

/* The silence timer starts when the stop is requested. A second stop leaves that time intact. */
// @retail 0x235b82
void main_menu_music_stop(s_main_menu_music *music)
{
	if (music->sound_index != NONE)
	{
		object_looping_sound_request_stop(music->sound_index);
		music->sound_index = NONE;
		music->stop_tick = GetTickCount();
	}
}

/* The least time between two changes of the music. */
enum { k_music_change_milliseconds = 6000 };

/* Once a change has a nonzero timestamp, the menu waits a while before the next change. Brief visits to other screens
   can leave music playing. */
// @retail 0x235b9c
void main_menu_music_update_playing(s_main_menu_music *music)
{
	if (music->playing != music->wanted)
	{
		dword time = g_window_manager_time_ms;

		if (!music->time || (long)(g_window_manager_time_ms - music->time) > k_music_change_milliseconds)
		{
			if (music->wanted == 1)
			{
				main_menu_music_start(music);
			}
			else
			{
				main_menu_music_stop(music);
			}
			music->playing = music->wanted;
			music->time = time;
		}
	}
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

/* The campaign screen requests silence when the remaining copy time falls within
   the silence interval or the map is cached. A longer copy leaves the previous choice intact. */
// @retail 0x235c4a
void main_menu_music_check_campaign(s_main_menu_music *music)
{
	s_campaign_path_entry *campaign_map = window_manager_get_campaign_map();
	char const *map_name = 0;
	long progress = _map_copy_failed;

	if (campaign_map)
	{
		map_name = campaign_map->map_path;
		if (map_name)
		{
			progress = map_location_progress_get(map_name);
		}
	}
	switch (progress)
	{
	/* Music stays available before a copy starts, after three failures or with no map selected. */
	case _map_copy_missing:
	case _map_copy_failed:
		music->enabled = 1;
		break;
	/* A queued or active copy reports its remaining time in milliseconds. */
	case _map_copy_pending:
	{
		long volatile silence_time = main_menu_music_silence_time();
		long remaining_time = map_load_get_remaining_time(0, map_name);
		long threshold = silence_time;
		/* The barrier preserves the order of the reads to match the original's code. */
		_ReadWriteBarrier();
		if (remaining_time <= threshold)
		{
			music->enabled = 0;
		}
		break;
	}
	/* The map is already in the cache. */
	case _map_copy_ready:
		music->enabled = 0;
		break;
	}
}

/* In the menu scenario, the main menu and Press Start enable music. The game browser,
   lobby and Xbox Live menu disable it. The campaign screen checks its map, and other
   screens inherit the previous choice. Leaving the menu scenario disables music. */
// @retail 0x235bfa
void main_menu_music_check_screen(s_main_menu_music *music)
{
	s_scenario_shell_mode_view *scenario = (s_scenario_shell_mode_view *)g_scenario;

	if (scenario && scenario->shell_mode == _shell_mode_main_menu)
	{
		switch (window_manager_focused_screen_id())
		{
		case 6: /* the main menu */
		case 9: /* Press Start */
			music->enabled = 1;
			return;
		case 13: /* the game browser */
		case 14: /* the lobby */
		case 0xba: /* the Xbox Live menu */
			break;
		case 0xd1: /* the loading screen of the campaign */
			main_menu_music_check_campaign(music);
			return;
		default:
			return;
		}
	}
	music->enabled = 0;
}

/* Each frame the attract timer can override the screen's request without changing it. */
// @retail 0x235bdb
void main_menu_music_update(s_main_menu_music *music)
{
	main_menu_music_check_screen(music);
	long wanted = music->enabled;

	if (!g_attract_mode_music_allowed)
	{
		wanted = 0;
	}
	music->wanted = wanted;
	main_menu_music_update_playing(music);
}

/* The campaign waits until the screen disables music and the silence interval expires.
   Stopping the loop for the attract movie alone leaves the screen's music enabled. */
// @retail 0x235cbf
bool main_menu_music_silence_done(s_main_menu_music *music)
{
	if (!music->enabled && music->sound_index == NONE)
	{
		dword silence_time = main_menu_music_silence_time();

		return silence_time < GetTickCount() - music->stop_tick;
	}
	return false;
}

/* The fraction of the silence interval runs from 0 to 1 and accounts for 30 percent
   of the campaign loading bar. Intervals of one millisecond or less contribute zero. */
// @retail 0x235ce6
real main_menu_music_silence_fraction(s_main_menu_music const *music)
{
	real result = 0.0f;

	if (!music->enabled && music->sound_index == NONE)
	{
		real silence_time = (real)(long)main_menu_music_silence_time();
		real elapsed = (real)(GetTickCount() - music->stop_tick);

		if (silence_time > 1.0f)
		{
			result = elapsed / silence_time;
			if (result < 0.0f)
			{
				result = 0.0f;
			}
			else if (result > 1.0f)
			{
				result = 1.0f;
			}
		}
	}
	return result;
}
