/* Open map files and failed copies on the hard disk. Include this after the local definition of s_cache_file. */

#ifndef CACHE_FILE_TABLE_H
#define CACHE_FILE_TABLE_H

#include "layout_checks.h"
#include "cache_file_slots.h"
#include "map_file_path.h"

#define MAXIMUM_CACHE_FILES k_cache_file_slot_count
#define k_cache_copy_failure_record_count 8

/* Each record counts failed copies of one map. At k_maximum_map_copy_failures the game stops
   retrying until the record is cleared or reused. A full table reuses the oldest record. */
struct s_cache_copy
{
	char path[sizeof(s_map_file_path)]; /* Empty in an unused record. */
	long last_used; /* Time of the most recent failure in milliseconds. */
	long failure_count;
};

/* The loader and the copy worker share this table. The worker must leave the current file alone.
   At startup s_cache_initial_state in disc_error_overlay.cpp gives the strings constructors. */
struct s_cache_file_table
{
	s_cache_file files[MAXIMUM_CACHE_FILES];
	long current; /* Slot used by the loaded map, or NONE. */
	s_cache_copy copies[k_cache_copy_failure_record_count];
};

CHECK_OFFSET(s_cache_file_table, current, 0x3018);
CHECK_SIZE(s_cache_file_table, 0x385c);

extern s_cache_file_table g_cache_file_table;

#endif
