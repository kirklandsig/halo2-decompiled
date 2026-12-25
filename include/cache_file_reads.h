#ifndef CACHE_FILE_READS_H
#define CACHE_FILE_READS_H

#include "base_definitions.h"

struct s_cache_header;

/* Queues a read from the cache file that the top two bits of the location name. The other 30 bits are the
   offset in that file. type is the category of the task, and the result is its number. */
long __fastcall cache_file_queue_location_read(
	dword location, long size, void *buffer, dword *bytes_read, bool *done, long type, long priority);

bool __fastcall cache_file_read_map_header(char const *map_name, s_cache_header *header);

/* Opens six cache slots and deletes slots 6 through 19. */
void __fastcall cache_files_open_slots(void);

#endif
