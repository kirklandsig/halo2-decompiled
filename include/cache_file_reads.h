/* Reads map data from the current cache file or a shared map, checks headers and opens the disk slots. */

#ifndef CACHE_FILE_READS_H
#define CACHE_FILE_READS_H

#include "base_definitions.h"

enum { k_cache_file_sector_size = 0x200 };  /* reads from the map files are whole sectors */

struct s_cache_header;

/* The top two bits of location select the current map, main menu, shared or campaign shared map in that
   order. The low bits are a byte offset. Queues size bytes in the given async category and returns the task
   number. The running count in bytes_read is optional. Keep the buffer and outputs alive until done. */
long __fastcall cache_file_queue_location_read(
	dword location, long size, void *buffer, dword *bytes_read, bool *done, long category, long priority);

/* Opens the map by name. Returns true only for a complete header that passes cache_header_verify. */
bool __fastcall cache_file_read_map_header(char const *map_name, s_cache_header *header);

/* Deletes obsolete slots and opens or resizes the rest. The first size mismatch also removes later files.
   Invalid slots get empty headers in memory. */
void __fastcall cache_files_open_slots(void);

#endif
