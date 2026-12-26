/* Each disk slot keeps an open file and a copy of its map header. */

#ifndef CACHE_FILE_RECORD_H
#define CACHE_FILE_RECORD_H

#include "base_definitions.h"
#include <xtl.h>

#include "map_tags_and_load_progress.h"

/* The slot table keeps the header as bytes. The map loader and copy worker read different fields. */
struct s_cache_file
{
	HANDLE handle; /* INVALID_HANDLE_VALUE if the file could not be opened. */
	byte header[sizeof(s_cache_header)]; /* Cleared when the slot has no valid map. */
};

/* The table needs the complete file record. */
#include "cache_file_table.h"

#endif
