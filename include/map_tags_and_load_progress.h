/* The cache header tells the loader where to read a map's tags. The tag index stays in memory
   while the game switches between sections of the map, each with its own structure BSP. */

#ifndef MAP_TAGS_AND_LOAD_PROGRESS_H
#define MAP_TAGS_AND_LOAD_PROGRESS_H

#include "base_definitions.h"
#include <stddef.h>

struct s_cache_tag_group;
struct s_cache_tag_instance;

/* Both header views share these fields before the short map name. */
struct s_cache_map_fields
{
	byte unknown04[0x10];
	dword shared_pixel_data_offset;
	long shared_pixel_data_size;
	byte unknown1c[0x54 - 0x1c];
};

/* The game copies the identifier and full map name into the saved game header. */
struct s_current_map
{
	dword map_identifier;
	s_cache_map_fields fields;
	char short_name[32];
	byte unknown74[4];
	char map_name[0x100];
};

/* The 0x800-byte header starts with 'head' and ends with 'foot'. The map types, in order from
   zero, are campaign, multiplayer, main menu, shared and campaign shared. */
struct s_cache_header
{
	long header_signature;
	long version;
	long size;
	dword unknown0c;
	dword tag_data_offset;
	dword tag_data_size;
	dword trailing_tag_size;
	long tag_memory_size;
	byte unknown20[0x100];
	char build_version[0x20];
	short type;
	byte unknown142[2];
	union
	{
		s_current_map current_map;
		struct
		{
			dword map_value;
			s_cache_map_fields map_fields;
			char name[32];
		};
	};
	byte unknown2bc[0x7fc - 0x2bc];
	long footer_signature;
};

typedef char assert_current_map_size[(sizeof(s_current_map) == 0x178) ? 1 : -1];
typedef char assert_current_map_map_name[(offsetof(s_current_map, map_name) == 0x78) ? 1 : -1];
typedef char assert_loaded_header_size[(sizeof(s_cache_header) == 0x800) ? 1 : -1];
typedef char assert_loaded_header_map[(offsetof(s_cache_header, current_map) == 0x144) ? 1 : -1];
typedef char assert_loaded_header_short_name[(offsetof(s_cache_header, name) == 0x198) ? 1 : -1];
typedef char assert_loaded_header_pixel_offset[(offsetof(s_cache_header, map_fields) + offsetof(s_cache_map_fields, shared_pixel_data_offset) == 0x158) ? 1 : -1];
typedef char assert_loaded_header_pixel_size[(offsetof(s_cache_header, map_fields) + offsetof(s_cache_map_fields, shared_pixel_data_size) == 0x15c) ? 1 : -1];

struct s_cache_tags_header
{
	s_cache_tag_group *groups;
	long group_count;
	s_cache_tag_instance *instances;
	long scenario_index;
	long globals_index;
	dword unknown14;
	long instance_count;
	long signature;
};

struct s_structure_bsp_header
{
	dword unknown00;
	void *bsp_address;
	void *lightmap_address;
	long signature;
};

struct s_cache_file_location
{
	long file_index;
	dword offset;
};

/* A location packs the file index into the low 32 bits and the offset into the high 32 bits.
   Map and BSP reads pass NONE for the index. The top two bits of the offset select the file. */
static inline unsigned __int64 cache_file_location_make(long file_index, dword offset)
{
	return ((unsigned __int64)offset << 32) | (dword)file_index;
}

/* The header is a copy. The tag and BSP pointers refer to data in the map's memory stage. */
struct s_cache_file_globals
{
	bool loaded;
	void *tag_memory;
	s_cache_header header;
	s_cache_tags_header *tags;
	s_structure_bsp_header *bsp;
};

typedef char assert_loaded_header_offset[(offsetof(s_cache_file_globals, header) == 8) ? 1 : -1];

extern s_cache_file_globals cache_file_globals;

struct s_structure_bsp_reference;
struct s_tag_iterator;

/* The cache accepts format version 8. The loader checks the build version separately before reading tags. */
bool __fastcall cache_header_verify(s_cache_header const *header);

/* The map must already have a cache slot. */
bool __fastcall cache_files_load_map(char const *map_name);

/* Pending reads finish before the slot becomes available again. The caller owns the map's memory stage. */
void __fastcall cache_files_dispose_map(void);

/* The BSP and its optional lightmap share one read, rounded up to 512-byte sectors. Once the 'sbsp'
   signature checks out, their tag entries point into the new block. */
bool __fastcall cache_files_load_structure_bsp(s_structure_bsp_reference *bsp);

/* The geometry cache must release each tag's streamed blocks before its address is cleared. */
void __fastcall cache_files_unload_structure_bsp(s_structure_bsp_reference *bsp);

/* The full tag index must match the entry in the slot selected by its low 16 bits. The tag's own group and
   either parent group qualify. A failed lookup returns NULL. */
__declspec(noinline) void *__fastcall cache_tag_get_in_group(long group_tag, long tag_index);

/* A group of NONE accepts every occupied slot. A specific group also matches its descendants. The iterator
   returns the full tag index on a match and NONE at the end of the table. */
long __fastcall cache_list_find_next(s_tag_iterator *iterator);

/* The read queue uses only the offset half of the location. A short read counts as failure. */
bool __fastcall cache_file_read_and_wait(unsigned __int64 location, long size, void *buffer);

/* Mode 0 reports the fraction copied from 0 to 1. Mode 1 reports the weighted work left. A dependency that
   fails three times counts as complete. If the requested map fails three times, both modes return zero. */
real __stdcall map_load_get_progress(byte *map_name, long mode, long type);

/* The estimate allows four units of work per second and returns whole seconds in milliseconds. */
long __fastcall map_load_get_remaining_time(long type, char const *map_name);

#endif
