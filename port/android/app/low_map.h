/* What lies in the first 4 GB of this process, where the game needs its memory: read from the system's list of
   mappings, for the loan of the game's addresses (heap_loan.c) and for the report of the last run. */
#ifndef PORT_LOW_MAP_H
#define PORT_LOW_MAP_H
#include <stddef.h>
#include <stdint.h>

/* One mapping below 4 GB, with a short name for the report: Android's own word without "dalvik-", or a file's name without
   its folders. A file that could be the player's is "a file", and a mapping without a name "memory without a name". */
struct low_mapping
{
	uintptr_t start, end;
	char rights[5];   /* as the system writes them: rw-p */
	int java;         /* whether the name is that of a part of the Java runtime */
	char name[56];
};

struct low_map
{
	struct low_mapping *mappings;
	size_t count;
};

/* Reads the mappings below 4 GB, in the order of their addresses. The map is empty if there are none, if the system's list
   could not be opened, or without memory for them. If the list breaks off, the map has what was read until then. */
struct low_map low_map_read(void);
void low_map_free(struct low_map *map);

/* Returns a line with all ranges in use below 4 GB, which the caller frees, or NULL without memory for it.
   Neighbors count as one range. A Java mapping of at least 16 MB joins only Java neighbors with the same name.
   Each range carries the name of its last Java mapping of at least 16 MB, if any. */
char *low_map_line(const struct low_map *map);
#endif
