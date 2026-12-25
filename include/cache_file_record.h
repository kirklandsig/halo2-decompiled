#ifndef CACHE_FILE_RECORD_H
#define CACHE_FILE_RECORD_H

#include "base_definitions.h"
#include <xtl.h>

/* A cache file (0x804 bytes): its handle and the header of the map in it. */
struct s_cache_file
{
	HANDLE handle;
	byte header[0x800];
};

#include <stddef.h>
#include "cache_file_table.h"

#endif
