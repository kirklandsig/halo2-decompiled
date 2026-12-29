/* Releases a level that the game cannot start, once its data is read. Only the PC version has this check
   (level_limits.h). */

#ifndef LEVEL_DATA_FIT_H
#define LEVEL_DATA_FIT_H

#include "port_differences.h"

#if GAME_BUILD

#include "level_limits.h"
#include "map_tags_and_load_progress.h"

/* Returns true if port_level_data_fits (level_limits.h) accepts the level that was read. Otherwise releases the level
   with cache_files_dispose_map, sets *scenario_index to NONE and returns false. */
inline bool level_data_fits_or_dispose(long *scenario_index)
{
	if (port_level_data_fits(cache_file_globals.tags, cache_file_globals.tag_memory, cache_file_globals.header.tag_memory_size))
		return true;
	cache_files_dispose_map();
	*scenario_index = NONE;
	return false;
}

#endif

#endif
