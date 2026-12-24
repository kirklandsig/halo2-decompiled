// @flags /O1 /Ob1 /arch:SSE /Gr
/* The attract movie, which plays when nobody has touched the main menu for a while, and the paths of the
   attract, intro and credits movies. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "window_channels.h"
#include "files.h"

s_file_path_record *file_ref_create(s_file_path_record *file, bool replace, const char *name);
bool file_ref_exists(s_file_path_record *file);
char *csprintf_256(char *buffer, const char *format, ...);
void bink_playback_open_movie(char const *name, dword flags);
bool bink_playback_has_open_movie(void);

extern dword g_attract_mode_idle_start_time;
#if !GAME_BUILD // The PC version keeps this in the window manager (globals.h).
extern dword g_window_manager_time_ms;
#endif

bool game_loop_running();
bool map_copy_is_idle(void);
bool network_session_manager_session_unready(void);
long window_manager_focused_screen_id();
dword main_menu_music_silence_time(void);

/* Whether the main menu's music may play. It stops a while before the attract movie starts, so that the movie
   follows a silence. The delay is how long the menu waits for the movie, in milliseconds. */
bool g_attract_mode_music_allowed = true;
dword g_attract_mode_delay = 75000;

/* Tells whether to start the attract movie: the main menu (screen 6) or the Press Start screen (9) has the
   focus, and the delay has passed since the last input or the last start of the idle time. Nothing starts
   while a map is copied, a party session exists or another movie is open. State 3 is the main menu. */
// @retail 0x223976
bool attract_movie_due(void)
{
	bool result = false;

	if (game_loop_running() && g_current_game_options->state == 3 && map_copy_is_idle() && !network_session_manager_session_unready() &&
		!bink_playback_has_open_movie())
	{
		dword idle_time = g_window_manager_time_ms - (g_attract_mode_idle_start_time > g_window_manager.last_input_time ? g_attract_mode_idle_start_time : g_window_manager.last_input_time);
		bool idle_screen = window_manager_focused_screen_id() == 9 || window_manager_focused_screen_id() == 6;
		dword delay = main_menu_music_silence_time();

		g_attract_mode_music_allowed = !(idle_time >= g_attract_mode_delay - delay && idle_screen);
		if (idle_time >= g_attract_mode_delay && idle_screen)
		{
			result = true;
		}
	}
	return result;
}

/* Writes the path of a movie on the disc into path, which has room for 256 characters. The file is looked
   for, but the answer is ignored: the result is always true. */
// @retail 0x223aa8
bool attract_mode_movie_path(char *path, char const *name)
{
	s_file_path_record file;

	csprintf_256(path, "d:\\bink\\%s_%d.bik", name, 60);
	file_ref_exists(file_ref_create(&file, false, path));
	return true;
}

/* Writes the path of the attract (0) or intro movie (1), or for any other type of the credits movie. */
// @retail 0x223a7d
bool attract_mode_movie_path_by_type(long type, char *path)
{
	switch (type)
	{
	case 0:
		return attract_mode_movie_path(path, "attract");
	case 1:
		return attract_mode_movie_path(path, "intro");
	default:
		return attract_mode_movie_path(path, "credits");
	}
}

/* Plays the attract movie. The random type has a range of only one value, so it is always 0. If the movie
   does not open, the idle time starts again. */
// @retail 0x223a21
void attract_mode_play_movie(void)
{
	char path[256];
	long type = random_index(&g_random_seeds->seed, 1);

	path[0] = 0;
	if (attract_mode_movie_path_by_type(type, path))
	{
		bink_playback_open_movie(path, 14);
	}
	if (!bink_playback_has_open_movie())
	{
		g_attract_mode_idle_start_time = g_window_manager_time_ms;
	}
}
