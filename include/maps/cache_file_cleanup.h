/* Waits for file operations when closing a map and removes cached maps from disk. */

#ifndef CACHE_FILE_CLEANUP_H
#define CACHE_FILE_CLEANUP_H

/* Waits for all tasks in the tag, texture, geometry, sound and animation categories in order.
   The tag category includes writes to the recent players file. Earlier categories are not checked again. */
void __fastcall cache_files_wait_for_reads(void);

/* Deletes the cache files of the slots from first up to but not including last. Each slot is tried on both
   drives that hold cache files. The last error is cleared unconditionally after the loop. */
void __stdcall cache_files_delete_range(long first, long last);

#endif
