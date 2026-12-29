/* Opens the six slots for copies of maps on the hard disk, reads from those copies and checks map headers. */

#ifndef CACHE_FILE_READS_H
#define CACHE_FILE_READS_H

#include "base_definitions.h"

enum { k_cache_file_sector_size = 0x200 };  /* reads from the map files are whole sectors */

struct s_cache_header;

/* Queues a read from a cache file into the caller's buffer and returns the number of the task.
   The top two bits of location select the current map, main menu, shared or campaign shared map in that
   order. The low bits are a byte offset. The caller rounds size up to whole sectors.
   category is an e_async_task_purpose (async.h). Higher priorities run first.
   The worker writes directly to the caller's buffer and outputs, so they must remain valid until done.
   A short read also sets done. The optional bytes_read receives the running total and is untouched if
   the first seek fails. */
long __fastcall cache_file_queue_location_read(
	dword location, long size, void *buffer, dword *bytes_read, bool *done, long category, long priority);

/* Reads the header of a map's source file, not of its cached copy, into header. Returns true only for a
   complete header that passes cache_header_verify. map_name is a name or a path (s_map_name in map_file_path.h).
   Closes the file before returning. */
bool __fastcall cache_file_read_map_header(char const *map_name, s_cache_header *header);

/* Deletes the files of slots 6 through 19, then opens slots 0 through 5. If a file's size differs from
   its slot's capacity, the game tries to resize it and write a header with only its four strings initialized.
   It closes the slot if either step fails. The first such mismatch also deletes the files of all later slots
   before resizing begins.
   The campaign shared map must also match the map_identifier in its source file. Invalid maps lose
   their headers in memory, but their slots can stay open for another copy. */
void __fastcall cache_files_open_slots(void);

#endif
