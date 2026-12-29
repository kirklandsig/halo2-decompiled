/* Each disk slot keeps an open file and a copy of its map header. */

#ifndef CACHE_FILE_RECORD_H
#define CACHE_FILE_RECORD_H

#include "base_definitions.h"
#include <xtl.h>

#include "map_tags_and_load_progress.h"

/* The loader reads these bytes as an s_cache_header. The copy worker has its own definition of
   s_cache_file in cache_copy_state_machine.cpp and reads the same bytes as an s_copy_header_view.
   At startup s_cache_initial_file in disc_error_overlay.cpp constructs the header strings. */
struct s_cache_file
{
	HANDLE handle; /* INVALID_HANDLE_VALUE if the file could not be opened. */
	byte header[sizeof(s_cache_header)]; /* Cleared when the slot has no valid map. */
};

/* The table needs the complete file record. */
#include "cache_file_table.h"

#endif
