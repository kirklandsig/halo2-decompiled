// @flags /O1 /Ob1 /arch:SSE /Gr
/* USER_INTERFACE_ATTRACT_MODE.CPP: the attract, intro and credits movies,
   and the main menu's countdown to the attract movie (named to link after
   unknown_*.cpp, which keeps 0x73360 matching) */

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
#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
extern dword g_window_manager_time_ms;
#endif

bool game_loop_running();
bool map_copy_is_idle(void);
bool network_session_manager_session_unready(void);
long window_manager_focused_screen_id();
dword main_menu_music_silence_time(void);

/* whether the main menu may count down to the attract movie (main menu
   music reads it), and how long it waits (in milliseconds) */
bool g_attract_mode_music_allowed = true;
dword g_attract_mode_delay = 75000;

/* whether the attract movie should start: the main menu has been idle for
   long enough */
// @retail 0x223976
bool attract_movie_due(void)
{
	bool result = false;

	if (game_loop_running() && g_current_game_options->state == 3 && map_copy_is_idle() && !network_session_manager_session_unready() &&
		!bink_playback_has_open_movie())
	{
		dword idle_time = g_window_manager_time_ms - (g_attract_mode_idle_start_time > g_window_manager_last_input_time ? g_attract_mode_idle_start_time : g_window_manager_last_input_time);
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

/* the path of a movie, which is looked up on the disc */
// @retail 0x223aa8
bool attract_mode_movie_path(char *path, char const *name)
{
	s_file_path_record file;

	csprintf_256(path, "d:\\bink\\%s_%d.bik", name, 60);
	file_ref_exists(file_ref_create(&file, false, path));
	return true;
}

/* the path of the attract (0), intro (1) or credits movie */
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

/* plays the attract movie */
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
