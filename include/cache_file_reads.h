#ifndef CACHE_FILE_READS_H
#define CACHE_FILE_READS_H

#include "base_definitions.h"

struct s_cache_header;

enum { k_cache_file_sector_size = 0x200 };  /* reads from the map files are whole sectors */

/* Queues a read from the cache file that the top two bits of the location name. category is an
   e_async_task_purpose, and the result is the number of the task. */
long __fastcall cache_file_queue_location_read(
	dword location, long size, void *buffer, dword *bytes_read, bool *done, long category, long priority);

bool __fastcall cache_file_read_map_header(char const *map_name, s_cache_header *header);

/* Opens the cache files of all slots and deletes those of slots that the game does not have. */
void __fastcall cache_files_open_slots(void);

#endif
