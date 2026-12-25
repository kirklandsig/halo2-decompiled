/* The window manager tracks whether the focused screen wants music and whether it plays.
   The campaign loading screen uses the time since the stop request to measure progress. */

#ifndef MAIN_MENU_MUSIC_H
#define MAIN_MENU_MUSIC_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "window_channels.h"

/* The interface globals tag supplies the looping sound and the silence interval in milliseconds. */
CHECK_OFFSET(s_ui_globals_definition, main_menu_music.tag_index, 0x1bc);
CHECK_OFFSET(s_ui_globals_definition, main_menu_music_silence_time, 0x1c0);

/* This state starts at offset 0x1248 in g_window_manager. */
struct s_main_menu_music
{
	/* The last playback change can lag behind the current request. */
	long playing;
	long wanted;
	/* The screen sets this before the attract timer can suppress the request. */
	long enabled;
	/* Playback changes use the window manager's clock in milliseconds. */
	dword time;
	/* This is NONE when the menu has no looping sound. */
	long sound_index;
	/* Silence starts at the system tick count when the menu requests a stop. */
	dword stop_tick;
};
CHECK_SIZE(s_main_menu_music, 0x18);
CHECK_OFFSET(s_main_menu_music, sound_index, 0x10);

long main_menu_music_tag_index();
dword main_menu_music_silence_time();
void main_menu_music_start(s_main_menu_music *music);
void main_menu_music_stop(s_main_menu_music *music);
void main_menu_music_update_playing(s_main_menu_music *music);
void main_menu_music_check_campaign(s_main_menu_music *music);
void main_menu_music_check_screen(s_main_menu_music *music);
void main_menu_music_update(s_main_menu_music *music);
bool main_menu_music_silence_done(s_main_menu_music *music);
real main_menu_music_silence_fraction(s_main_menu_music const *music);

#endif
