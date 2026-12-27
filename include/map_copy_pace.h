/* The PC version keeps the disc busy between pictures while it copies a map.
   In the menus or before a scenario loads, the main loop can request the next piece
   in the same frame that it processes the last one. The loading loop can advance
   the copy between drawings of the progress screen. Otherwise the disc would sit
   idle from the end of each piece until the next picture. */

#ifndef MAP_COPY_PACE_H
#define MAP_COPY_PACE_H

#if GAME_BUILD

#include <xtl.h>
#include "cache_copy_globals.h"
#include "cache_copy_state_machine.h"
#include "globals.h"
#include "map_copy_signal.h"
#include "map_types.h"

/* Returns whether the copy is in one of the two steps of cache_copy_advance that copy a map's data, a piece at a time. */
inline bool map_copy_is_in_data(void)
{
	return g_cache_copy_globals.state == _cache_copy_state_copy_piece ||
		g_cache_copy_globals.state == _cache_copy_state_piece_copied;
}

/* Advances the map copy for this frame. Call only when g_cache_copy_globals.done is true.
   In the main menu or before a scenario loads, a second step asks for the next piece
   as soon as the last one has come. */
inline void map_copy_advance_for_picture(void)
{
	s_loaded_scenario *scenario = g_scenario;
	bool in_menus = !scenario || scenario->type == _map_type_main_menu;
	bool finished_piece = g_cache_copy_globals.state == _cache_copy_state_piece_copied;

	cache_copy_advance();
	if (in_menus && finished_piece && map_copy_is_in_data())
		cache_copy_advance();
}

/* Draws the progress screen when a picture is due. Between pictures, returns at once if the piece
   is ready so the loading loop can advance the copy. Otherwise it waits for the copy thread to
   signal completion or for the next picture to come due. Without the signal, it sleeps for one
   millisecond and lets the loading loop check again.
   was_in_copy_piece_state tells whether the last step tried to start a piece. If it had no buffer,
   no copy started, so draw at once. Other steps, including retries after a read error, still run
   once per picture. */
inline void loading_progress_draw_when_due(real progress, bool was_in_copy_piece_state,
	void (__fastcall *draw)(real progress))
{
	enum { k_loading_copy_milliseconds = 12 };
	static dword last_picture_time;
	dword const elapsed = GetTickCount() - last_picture_time;

	if (!map_copy_is_in_data() || (was_in_copy_piece_state && !g_cache_copy_globals.buffer) ||
		elapsed >= k_loading_copy_milliseconds)
	{
		draw(progress);
		last_picture_time = GetTickCount();
	}
	else if (!g_cache_copy_globals.done)
	{
		port_copy_wait(&g_cache_copy_globals.done, k_loading_copy_milliseconds - elapsed);
	}
}

#endif

#endif
