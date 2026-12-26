/* Open map files and failed copies on the hard disk. Include this after the local definition of s_cache_file. */

#ifndef CACHE_FILE_TABLE_H
#define CACHE_FILE_TABLE_H

#include "layout_checks.h"
#include "cache_file_slots.h"
#include "map_file_path.h"

#define MAXIMUM_CACHE_FILES k_cache_file_slot_count
#define MAXIMUM_CACHE_COPIES 8

/* Each failure record occupies 0x108 bytes. Three failures block further copies while the
   record remains in the table. The last_used time is in milliseconds and helps choose a record to reuse. */
struct s_cache_copy
{
	char path[sizeof(s_map_file_path)]; /* Empty in an unused record. */
	long last_used;
	long failure_count;
};

/* The loader and the copy worker share this table. The worker must leave the current file alone. */
struct s_cache_file_table
{
	s_cache_file files[MAXIMUM_CACHE_FILES];
	long current; /* Slot used by the loaded map, or NONE. */
	s_cache_copy copies[MAXIMUM_CACHE_COPIES];
};

CHECK_OFFSET(s_cache_file_table, current, 0x3018);
CHECK_SIZE(s_cache_file_table, 0x385c);

extern s_cache_file_table g_cache_file_table;

#endif
