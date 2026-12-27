// @flags /O1 /Ob1 /arch:SSE /Gr
/* The attract movie, which plays when nobody has touched the main menu for a while, and the paths of the
   attract, intro and credits movies. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "window_channels.h"
#include "files.h"
#include "user_interface_attract_mode.h"
#include "http_connection.h"
#include "movie_player.h"
#include "game_loop_status.h"
#include "loading.h"
#include "party_and_match_sessions.h"
#include "window_manager.h"
#include "main_menu_music.h"
#include "record_pool.h"
#include "game_loop.h"
#include "screen_ids.h"

enum { k_disc_movie_suffix = 60 };

/* The movies on the disc. Any other number means the credits. */
enum e_disc_movie
{
	_disc_movie_attract = 0,
	_disc_movie_intro
};

#if !GAME_BUILD // The PC version keeps this in the window manager (globals.h).
extern dword g_window_manager_time_ms;
#endif

/* The idle timer requests silence before the attract movie is due. The music player decides
   when to stop the loop. The delay is the total idle time before the movie, in milliseconds. */
bool g_attract_mode_music_allowed = true;
dword g_attract_mode_delay = 75000;

/* Tells whether the movie should start and controls whether menu music is allowed.
   The main menu or Press Start must have the focus.
   The delay runs from the later of the last input and the last idle timer reset. Map copying
   and open movies block playback. A party session blocks it until this machine starts leaving. */
// @retail 0x223976
bool attract_movie_due(void)
{
	bool result = false;

	if (game_loop_running() && g_current_game->game_type == _game_loop_state_main_menu && map_copy_is_idle() &&
		!network_session_manager_has_active_party() &&
		!bink_playback_has_open_movie())
	{
		dword idle_time =
			g_window_manager_time_ms - (g_attract_mode_idle_start_time > g_window_manager.last_input_time ?
			g_attract_mode_idle_start_time : g_window_manager.last_input_time);
		bool idle_screen = window_manager_focused_screen_id() == _screen_title ||
			window_manager_focused_screen_id() == _screen_top_menu;
		dword silence_ms = main_menu_music_silence_time();

		g_attract_mode_music_allowed = !(idle_time >= g_attract_mode_delay - silence_ms && idle_screen);
		if (idle_time >= g_attract_mode_delay && idle_screen)
		{
			result = true;
		}
	}
	return result;
}

/* Writes the disc movie path and always returns true. The caller supplies room for
   k_movie_path_length characters. The function checks whether the file exists but ignores the answer. */
// @retail 0x223aa8
bool attract_mode_movie_path(char *path, char const *name)
{
	s_file_location file;

	csprintf_256(path, "d:\\bink\\%s_%d.bik", name, k_disc_movie_suffix);
	file_ref_exists(file_ref_create(&file, false, path));
	return true;
}

/* Writes the movie path for the given type and returns true even if the file is missing.
   Types other than attract and intro select the credits. */
// @retail 0x223a7d
bool attract_mode_movie_path_by_type(long type, char *path)
{
	switch (type)
	{
	case _disc_movie_attract:
		return attract_mode_movie_path(path, "attract");
	case _disc_movie_intro:
		return attract_mode_movie_path(path, "intro");
	default:
		return attract_mode_movie_path(path, "credits");
	}
}

/* Starts the attract movie. The random draw advances the seed even though it always selects _disc_movie_attract.
   If the movie does not open, the idle time starts again. */
// @retail 0x223a21
void attract_mode_play_movie(void)
{
	char path[k_movie_path_length];
	long type = random_index(&g_random_seeds->seed, 1);

	path[0] = 0;
	if (attract_mode_movie_path_by_type(type, path))
	{
		bink_playback_open_movie(path, k_attract_movie_flags);
	}
	if (!bink_playback_has_open_movie())
	{
		g_attract_mode_idle_start_time = g_window_manager_time_ms;
	}
}
