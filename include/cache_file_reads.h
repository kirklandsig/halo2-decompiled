/* Reads map data from the current cache file or a shared map, checks headers and opens the disk slots. */

#ifndef CACHE_FILE_READS_H
#define CACHE_FILE_READS_H

#include "base_definitions.h"

enum { k_cache_file_sector_size = 0x200 };  /* reads from the map files are whole sectors */

struct s_cache_header;

/* Queues a read from a cache file into the caller's buffer and returns the number of the task.
   The top two bits of location select the current map, main menu, shared or campaign shared map in that
   order. The low bits are a byte offset. The caller rounds size up to whole sectors.
   The worker writes directly to the caller's buffer and outputs, so they must remain valid until done.
   A short read also sets done. The optional bytes_read receives the running total and is untouched if
   the first seek fails. */
long __fastcall cache_file_queue_location_read(
	dword location, long size, void *buffer, dword *bytes_read, bool *done, long category, long priority);

/* Reads the header of a map's source file, not of its cached copy, into header. Returns true only for a
   complete header that passes cache_header_verify. map_name is a name or a path (s_map_name in map_file_path.h).
   Closes the file before returning. */
bool __fastcall cache_file_read_map_header(char const *map_name, s_cache_header *header);

/* Deletes obsolete slots and opens or resizes the rest. The first size mismatch also removes later files.
   The campaign shared map must also match the map_identifier in its source file. Invalid maps lose
   their headers in memory, but their slots can stay open for another copy. */
void __fastcall cache_files_open_slots(void);

#endif
