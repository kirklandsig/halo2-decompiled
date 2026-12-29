/* Keeps the copy of a map going between two pictures (frames) of the PC version.
   The original main loop takes at most one step of cache_copy_advance per picture. After it checks a piece,
   it leaves the next request for another picture. In the main menu, or with no scenario loaded, this loop can check one
   piece and ask for the next in the same picture. The loading loop draws only when a picture is due and takes steps
   of the copy in between.
   The next piece can still be late or stay away. The texture cache may have no buffer to lend, the last transfer may
   have failed, or the map may be complete (cache_copy_state_machine.cpp). */

#ifndef MAP_COPY_PACE_H
#define MAP_COPY_PACE_H

#if GAME_BUILD

#include <xtl.h>
#include "cache_copy_globals.h"
#include "cache_copy_state_machine.h"
#include "globals.h"
#include "map_copy_signal.h"
#include "map_types.h"

/* Returns whether the copy is at one of the two steps that copy a map's data piece by piece. One asks for a piece, the
   other checks the piece that has come. */
inline bool map_copy_is_in_data(void)
{
	return g_cache_copy_globals.state == _cache_copy_state_copy_piece ||
		g_cache_copy_globals.state == _cache_copy_state_piece_copied;
}

/* Takes the map copy's step for this picture. Call only when g_cache_copy_globals.done is true.
   In the main menu or with no scenario loaded, a second step follows if the first has checked a piece and more data
   is to come. It asks for the next piece at once. Without a buffer it starts nothing, and the next picture tries
   again. */
inline void map_copy_advance_for_picture(void)
{
	s_loaded_scenario *scenario = g_scenario;
	bool in_menus = !scenario || scenario->type == _map_type_main_menu;
	bool finished_piece = g_cache_copy_globals.state == _cache_copy_state_piece_copied;

	cache_copy_advance();
	if (in_menus && finished_piece && map_copy_is_in_data())
		cache_copy_advance();
}

/* Draws the loading screen if a picture is due. Otherwise it waits only if the file task is unfinished.
   It then returns so the loading loop can take the next step of the copy. progress goes from 0 to 1.
   A picture is due 12 milliseconds after the last one. It is drawn at once where waiting would not help the copy:
   outside the two data steps, or if the copy has tried to ask for a piece and has no buffer.
   was_in_copy_piece_state tells whether the copy stood at that step before the loop looked at done. The loop takes a
   step only if done was true, so the parameter alone does not prove that one was taken.
   The wait ends when the next picture is due or when the file thread has finished a task of a map copy. That need not
   be the awaited one, so the loop looks at done again. A program without the port's signal sleeps for one millisecond
   instead (map_copy_signal.h). */
inline void loading_progress_draw_when_due(real progress, bool was_in_copy_piece_state,
	void (__fastcall *draw)(real progress))
{
	enum { k_loading_picture_interval_milliseconds = 12 };
	static dword last_picture_time;
	dword const elapsed = GetTickCount() - last_picture_time;

	if (!map_copy_is_in_data() || (was_in_copy_piece_state && !g_cache_copy_globals.buffer) ||
		elapsed >= k_loading_picture_interval_milliseconds)
	{
		draw(progress);
		last_picture_time = GetTickCount();
	}
	else if (!g_cache_copy_globals.done)
	{
		port_copy_wait(&g_cache_copy_globals.done, k_loading_picture_interval_milliseconds - elapsed);
	}
}

#endif

#endif
