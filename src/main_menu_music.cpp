// @flags /O1 /arch:SSE /Gr
/* The focused screen controls the main menu's looping music. The menu allows time for silence
   before a campaign map starts or the attract movie plays, which follows when the menu is left idle. */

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
#include "screen_ids.h"
#include "window_manager_variables.h"

enum
{
	_menu_music_off = 0,
	_menu_music_on = 1,
	k_music_change_milliseconds = 6000
};

/* The idle timer clears this flag one silence interval before the attract movie is due. */
extern bool g_attract_mode_music_allowed;

/* Returns the tag index of the menu's looping sound, or NONE without the interface globals. */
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

/* Returns the silence interval in milliseconds, or zero without the interface globals. */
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

/* Creates the menu's looping sound if the interface globals name one. */
// @retail 0x235b5d
void main_menu_music_start(s_main_menu_music *music)
{
	long tag_index = main_menu_music_tag_index();

	if (tag_index != NONE)
	{
		music->sound_index = looping_sound_create(tag_index, NONE, 1.0f);
	}
}

/* Asks the menu's looping sound to stop and starts the silence timer. A second stop leaves that time intact. */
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

/* Creates the menu's looping sound or requests that it stop, allowing time between changes.
   Brief visits to other screens can leave music playing. A failed start still counts as a change. */
// @retail 0x235b9c
void main_menu_music_update_playing(s_main_menu_music *music)
{
	if (music->applied_request != music->wanted)
	{
		dword change_time = g_window_manager_time_ms;

		if (!music->last_change_time_ms ||
			(long)(g_window_manager_time_ms - music->last_change_time_ms) > k_music_change_milliseconds)
		{
			if (music->wanted == _menu_music_on)
			{
				main_menu_music_start(music);
			}
			else
			{
				main_menu_music_stop(music);
			}
			music->applied_request = music->wanted;
			music->last_change_time_ms = change_time;
		}
	}
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

/* Sets the campaign screen's music preference from the map's copy status.
   A missing or failed copy or no selected map enables music. A cached map or a copy
   with no more than the silence interval left disables it. A longer copy leaves
   the previous choice intact. */
// @retail 0x235c4a
void main_menu_music_check_campaign(s_main_menu_music *music)
{
	s_campaign_path_entry *campaign_map = window_manager_get_campaign_map();
	char const *map_name = NULL;
	long copy_state = _map_copy_failed;

	if (campaign_map)
	{
		map_name = campaign_map->map_path;
		if (map_name)
		{
			copy_state = map_location_progress_get(map_name);
		}
	}
	switch (copy_state)
	{
	/* Music stays available before a copy is queued, after three failures or with no map selected. */
	case _map_copy_missing:
	case _map_copy_failed:
		music->enabled = _menu_music_on;
		break;
	case _map_copy_pending:
	{
		long volatile silence_time = main_menu_music_silence_time();
		long remaining_time = map_load_get_remaining_time(_map_type_campaign, map_name);
		long silence_threshold = silence_time;
		/* The barrier preserves the order of the reads to match the original's code. */
		_ReadWriteBarrier();
		if (remaining_time <= silence_threshold)
		{
			music->enabled = _menu_music_off;
		}
		break;
	}
	case _map_copy_ready:
		music->enabled = _menu_music_off;
		break;
	}
}

/* Sets the music preference from the focused screen. On the menu map, the main menu
   and Press Start enable music. The game browser, lobby and Xbox Live menu disable it.
   The campaign screen checks its map. Other screens keep the previous choice.
   Leaving the menu map disables music. */
// @retail 0x235bfa
void main_menu_music_check_screen(s_main_menu_music *music)
{
	s_loaded_scenario *scenario = g_scenario;

	if (scenario && scenario->type == _map_type_main_menu)
	{
		switch (window_manager_focused_screen_id())
		{
		case _screen_top_menu:
		case _screen_title:
			music->enabled = _menu_music_on;
			return;
		case _screen_find_party:
		case _screen_lobby:
		case _screen_xbox_live_menu:
			break;
		case _screen_campaign_loading:
			main_menu_music_check_campaign(music);
			return;
		default:
			return;
		}
	}
	music->enabled = _menu_music_off;
}

/* Updates the menu music request each frame and applies it when the delay between changes allows.
   Before the attract movie the idle timer asks for silence instead. This leaves the screen's
   preference unchanged. */
// @retail 0x235bdb
void main_menu_music_update(s_main_menu_music *music)
{
	main_menu_music_check_screen(music);
	long wanted = music->enabled;

	if (!g_attract_mode_music_allowed)
	{
		wanted = _menu_music_off;
	}
	music->wanted = wanted;
	main_menu_music_update_playing(music);
}

/* Returns true when the screen has disabled music, the loop's sound index is NONE and more than
   the silence interval has passed since the stop request. The campaign waits for this result.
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

/* Returns the fraction of the silence interval that has passed, from 0 to 1.
   It accounts for 30 percent of the campaign loading bar. The result is zero
   while music is enabled, while the loop exists or if the interval is one
   millisecond or less. */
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
