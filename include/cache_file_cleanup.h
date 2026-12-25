/* Waits for reads from the cache files, the copies of maps on the hard disk, and deletes such files. */

#ifndef CACHE_FILE_CLEANUP_H
#define CACHE_FILE_CLEANUP_H

/* Waits for map read categories 2 through 6 to empty in turn. Earlier categories are not checked again. */
void __fastcall cache_files_wait_for_reads(void);

/* Deletes the cache files of the slots from first up to but not including last. Each slot is tried on both
   drives that hold cache files. The last error is cleared unconditionally after the loop. */
void __stdcall cache_files_delete_range(long first, long last);

#endif
