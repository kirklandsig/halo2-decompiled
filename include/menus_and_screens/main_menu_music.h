/* The looping music of the main menu and the silence that follows it. The window manager tracks whether the
   focused screen wants music and whether it plays. It calls main_menu_music_update each frame.
   The idle timer can request silence before the attract movie is due. The movie can start before the music stops.
   The campaign loading screen uses the time since the stop request to measure progress. */

#ifndef MAIN_MENU_MUSIC_H
#define MAIN_MENU_MUSIC_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "window_channels.h"

/* The interface globals tag supplies the looping sound and the silence interval in milliseconds. */
CHECK_OFFSET(s_ui_globals_definition, main_menu_music.tag_index, 0x1bc);
CHECK_OFFSET(s_ui_globals_definition, main_menu_music_silence_time, 0x1c0);

/* Tracks what music the screen wants, what was last applied, the loop and the time of the last stop request.
   It starts at g_window_manager.main_menu_music. That field is an s_window_manager_music, which ends before the
   stop tick, so callers cast its address to this record. */
struct s_main_menu_music
{
	/* For applied_request, wanted and enabled, 1 means music and 0 means silence.
	   The last request applied can lag behind wanted. A failed start still counts. */
	long applied_request;
	long wanted;  /* A copy of enabled unless the attract timer requests silence. */
	/* The focused screen sets this preference. */
	long enabled;
	/* Time of the last applied request on the window manager's clock, even if playback failed
	   to start. Zero allows an immediate change. */
	dword last_change_time_ms;
	/* Index in g_object_looping_sounds, or NONE. A stop request clears it immediately. */
	long sound_index;
	/* Silence starts at the system tick count when the menu requests a stop. */
	dword stop_tick;
};
CHECK_SIZE(s_main_menu_music, 0x18);
CHECK_OFFSET(s_main_menu_music, sound_index, 0x10);

/* Returns the tag index of the menu's looping sound, or NONE without the interface globals. */
long main_menu_music_tag_index();

/* Returns the silence interval in milliseconds, or zero without interface globals. */
dword main_menu_music_silence_time();

/* Creates the menu loop if the interface supplies a music tag. */
void main_menu_music_start(s_main_menu_music *music);

/* Requests a stop and starts the silence timer. Does nothing if sound_index is NONE. */
void main_menu_music_stop(s_main_menu_music *music);

/* Starts or stops the menu loop if the request has changed. Applies a change immediately if the last timestamp
   is zero. Otherwise waits until more than six seconds have passed since the last change. */
void main_menu_music_update_playing(s_main_menu_music *music);

/* Sets the campaign loading screen's music preference from the selected map's copy status.
   A ready map disables music. A pending copy disables it if the estimated time left is at most one
   silence interval. A longer estimate keeps the previous choice. A missing or failed copy or no
   selected map enables music. */
void main_menu_music_check_campaign(s_main_menu_music *music);

/* Sets the music preference from the focused screen. Press Start and the main menu enable music.
   The browser, lobby and Xbox Live menu disable it. Campaign loading checks the map.
   Other menu screens keep the previous choice. Leaving the menu map disables music. */
void main_menu_music_check_screen(s_main_menu_music *music);

/* Updates the menu music each frame from the focused screen's request, which the attract timer can override. */
void main_menu_music_update(s_main_menu_music *music);

/* True when the screen has disabled music, sound_index is NONE and more than the required interval
   has passed since stop_tick. */
bool main_menu_music_silence_done(s_main_menu_music *music);

/* Returns elapsed silence as a fraction from 0 to 1 for the campaign loading bar. Returns zero while music is
   enabled, while the loop exists or for intervals of one millisecond or less. */
real main_menu_music_silence_fraction(s_main_menu_music const *music);

#endif
