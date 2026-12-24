/* The table of the cache files that maps are copied to (g_cache_file_table, 0x385c bytes): the open files,
   the slot of the one the game reads now, and the maps whose copy has failed. Include this header after the
   source's own view of a cache file (s_cache_file, 0x804 bytes). */
#ifndef CACHE_FILE_TABLE_H
#define CACHE_FILE_TABLE_H

#define MAXIMUM_CACHE_FILES 6
#define MAXIMUM_CACHE_COPIES 8

/* Each failure record occupies 0x108 bytes. Three failures in state block further copies while the
   record remains in the table. The last_used time is in milliseconds and helps choose a record to reuse. */
struct s_cache_copy
{
	char path[256];
	long last_used;
	long state;
};

struct s_cache_file_table
{
	s_cache_file files[MAXIMUM_CACHE_FILES];
	long current;
	s_cache_copy copies[MAXIMUM_CACHE_COPIES];
};

typedef char assert_cache_file_table_current[offsetof(s_cache_file_table, current) == 0x3018 ? 1 : -1];
typedef char assert_cache_file_table_size[sizeof(s_cache_file_table) == 0x385c ? 1 : -1];

extern s_cache_file_table g_cache_file_table;

#endif
