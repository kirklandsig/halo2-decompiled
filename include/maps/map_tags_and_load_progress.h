/* Loads the tags of a map from the map cache, finds tags by group and estimates the progress of a map copy.
   The map cache holds copies of maps on the hard disk. s_cache_header is the header of a map file.
   A tag holds game data such as a weapon definition. Its group identifies the kind of data.
   cache_file_globals describes the loaded map. cache_files_load_map loads its tag index, the table of tags,
   once. A tag_index identifies one tag. Its low 16 bits give the slot in that table.
   A structure BSP is a section of the level, also called a structure or a section here. The game switches
   structure BSPs and their lightmaps, the baked lighting, as the player moves.
   The loading screen counts the map and its shared files when estimating copy progress. */

#ifndef MAP_TAGS_AND_LOAD_PROGRESS_H
#define MAP_TAGS_AND_LOAD_PROGRESS_H

#include "base_definitions.h"
#include <stddef.h>
#include "layout_checks.h"
#include "map_types.h"
#include "cache_file_slots.h"
#include "map_file_path.h"

/* What map_load_get_progress returns. */
enum e_map_load_progress_mode
{
	_map_load_progress_fraction,           /* how much is copied, from 0 to 1 */
	_map_load_progress_work_left           /* Four units of work per estimated second. */
};

enum { k_cache_header_version = 8 };

enum
{
	k_cache_map_short_name_capacity = 32,
	k_cache_build_version_capacity = 0x20,
	k_cache_file_time_size = 8,
	k_cache_location_offset_shift = 32
};

struct s_cache_tag_group;
struct s_cache_tag_instance;

/* The state of a walk through the loaded tags (cache_list_find_next). The walk takes the tags of one group and its
   descendants, or every occupied slot for a group of NONE. */
struct s_tag_iterator
{
	long unknown00;
	long unknown04;
	long datum_index;
	long next_index;
	union
	{
		long group_tag;
		dword unsigned_group_tag;
	};
};
CHECK_SIZE(s_tag_iterator, 0x14);

/* The map cache keeps timestamps and dependency flags here. s_copy_header_view reads the eight-byte
   timestamps as FILETIME. The texture cache reads the offset and size in bytes. */
struct s_cache_map_fields
{
	byte unknown00[4];
	byte copy_time[k_cache_file_time_size];
	byte unknown0c[4];
	dword shared_pixel_data_offset;
	long shared_pixel_data_size;
	byte unknown18[0x2c - 0x18];
	bool dependencies_required[k_map_dependency_count];
	byte unknown2f;
	byte source_time[k_cache_file_time_size];
	byte dependency_times[k_map_dependency_count][k_cache_file_time_size];
};

/* The part of a map header with the map's identifier, times, dependencies and names.
   The game copies the identifier and full map name into the saved game header. */
struct s_current_map
{
	dword map_identifier;
	s_cache_map_fields fields;
	char short_name[k_cache_map_short_name_capacity];
	byte unknown74[4];
	char map_name[k_cache_map_path_capacity];
};

/* The 0x800-byte header starts with 'head' and ends with 'foot'. The copy uses FILETIME
   fields in s_copy_header_view. At startup the string constructors in s_cache_initial_header
   (disc_error_overlay.cpp) empty map_file_path, build_version, name and current_map.map_name in each slot.

   cache_files_load_map reads two blocks into place. Their 32-bit addresses already point into tag memory.
   With B = k_cache_tag_memory_base_address, the starts and lengths in bytes are

       File start                         Memory start                               Length
       tag_data_offset                    B                                          tag_data_size
       tag_data_offset + tag_data_size    B + tag_memory_size - trailing_tag_size    trailing_tag_size

   To read a tag from the file, subtract its block's memory start from the address and add the file start.
   For example, byte 12 of the second block is at tag_data_offset + tag_data_size + 12 (counting from zero).
   Check that the whole record fits in one block and in the file before forming a pointer into your buffer.
   port_data_read in port/runtime/map_pack_maps.c does this lookup. The gap has no bytes in either block.
   cache_files_load_structure_bsp reads a level section separately using s_structure_bsp_reference below. */
struct s_cache_header
{
	long header_signature;
	long version;
	long size;  /* Map file size in bytes. */
	dword unknown0c;
	dword tag_data_offset;  /* Byte offset of the tag index in the file. */
	dword tag_data_size;  /* Bytes read into the low end of tag memory, starting with the tag index. */
	dword trailing_tag_size;  /* Bytes read into the high end of tag memory. */
	long tag_memory_size;  /* Total bytes reserved for both blocks and the space between them. */
	char map_file_path[k_cache_map_path_capacity];  /* Filled when the map is copied to disk. */
	char build_version[k_cache_build_version_capacity];
	short type;                            /* an e_map_type */
	byte unknown142[2];
	union
	{
		s_current_map current_map;
		struct
		{
			dword map_identifier;  /* Same identifier as current_map.map_identifier. */
			s_cache_map_fields map_fields;
			char name[k_cache_map_short_name_capacity];
		};
	};
	byte unknown2bc[0x2d0 - 0x2bc];
	dword checksum;  /* The copy excludes the header from the checksum. */
	byte unknown2d4[0x7fc - 0x2d4];
	long footer_signature;
};

CHECK_SIZE(s_cache_map_fields, 0x50);
CHECK_OFFSET(s_cache_map_fields, copy_time, 4);
CHECK_OFFSET(s_cache_map_fields, dependencies_required, 0x2c);
CHECK_OFFSET(s_cache_map_fields, source_time, 0x30);
CHECK_OFFSET(s_cache_map_fields, dependency_times, 0x38);
CHECK_OFFSET(s_cache_header, checksum, 0x2d0);
CHECK_SIZE(s_current_map, 0x178);
CHECK_OFFSET(s_current_map, map_name, 0x78);
CHECK_SIZE(s_cache_header, 0x800);
CHECK_OFFSET(s_cache_header, current_map, 0x144);
CHECK_OFFSET(s_cache_header, name, 0x198);
CHECK_LAYOUT(offsetof(s_cache_header, map_fields) + offsetof(s_cache_map_fields, shared_pixel_data_offset) == 0x158);
CHECK_LAYOUT(offsetof(s_cache_header, map_fields) + offsetof(s_cache_map_fields, shared_pixel_data_size) == 0x15c);

/* The tag index starts at tag_data_offset in the file. The signature must be 'tags'.
   cache_files_load_map takes the low 16 bits of scenario_index and globals_index as slots in instances.
   For a checked lookup see cache_tag_instance_get. It checks the signed slot against instance_count
   and the full index against datum_index. The scenario address leads to s_loaded_scenario in globals.h. */
struct s_cache_tags_header
{
	s_cache_tag_group *groups;
	long group_count;
	s_cache_tag_instance *instances;
	long scenario_index;  /* NONE leaves both scenario and globals pointers unset. */
	long globals_index;
	dword unknown14;
	long instance_count;
	long signature;
};

/* The start of the block loaded for one structure BSP. Its addresses become the tag addresses on a valid read. */
struct s_structure_bsp_header
{
	dword unknown00;
	void *bsp_address;
	void *lightmap_address;
	long signature;
};

/* The two halves of a packed cache read location. */
struct s_cache_file_location
{
	long file_index;
	dword offset;
};

/* The loaded map's tag memory starts here. s_cache_header::tag_memory_size gives its length. */
#define k_cache_tag_memory_base_address 0x80061000

/* Describes the loaded map: its file header, its tags and its current structure BSP.
   The header is a copy. The tag and BSP pointers refer to data in the map's memory stage.
   A stage is a range of physical memory whose allocations are released together.
   Releasing the stage invalidates pointers into it. */
struct s_cache_file_globals
{
	bool loaded;
	void *tag_memory;
	s_cache_header header;
	s_cache_tags_header *tags;
	s_structure_bsp_header *bsp;
};

CHECK_OFFSET(s_cache_file_globals, header, 8);

/* The scenario keeps the file offset and byte count, load address and tag indices for each structure. */
struct s_structure_bsp_reference
{
	dword offset;
	long size;
	s_structure_bsp_header *address;
	byte unknown0c[8];
	long bsp_tag_index;
	byte unknown18[4];
	long lightmap_tag_index;  /* NONE for a structure without baked lighting. */
	byte unknown20[0x3c - 0x20];
	byte flags;  /* Bit 0 enables the structure's fallback sky for fog. */
	byte unknown3d[3];
	short sky_index;  /* The scenario sky to fall back on, or NONE. */
	byte unknown42[2];
};

CHECK_SIZE(s_structure_bsp_reference, 0x44);
CHECK_OFFSET(s_structure_bsp_reference, flags, 0x3c);
CHECK_OFFSET(s_structure_bsp_reference, sky_index, 0x40);

extern s_cache_file_globals cache_file_globals;

/* Returns a packed read location with the file index in the low 32 bits and the offset in the high 32 bits.
   Map and BSP reads pass NONE for the index. The top two bits of the offset select the file. */
static inline unsigned __int64 cache_file_location_make(long file_index, dword offset)
{
	return ((unsigned __int64)offset << k_cache_location_offset_shift) | (dword)file_index;
}

/* Returns true if both signatures, the format version, map type, size and short name length pass their checks.
   The loader checks build compatibility separately. */
bool __fastcall cache_header_verify(s_cache_header const *header);

/* Loads the tags from an existing cache slot and returns true on success, even if the tag index has no scenario.
   A bad header, incompatible build, allocation failure, failed read or invalid tag index releases the slot
   and returns false. The caller then releases the map's memory stage, including any tag memory.
   A failed read or invalid tag index also causes the next startup to discard all cached maps. */
bool __fastcall cache_files_load_map(char const *map_name);

/* Releases the loaded map's cache slot and clears the cache's tag pointers. Pending reads finish first.
   The caller owns the map's memory stage. */
void __fastcall cache_files_dispose_map(void);

/* Loads the structure and its optional lightmap and returns true on success.
   Reads both together in whole sectors. Returns false if the read fails or the 'sbsp' signature is missing.
   The PC version also returns false if the game's tables have no room for the section.
   Only success replaces the tag addresses. */
bool __fastcall cache_files_load_structure_bsp(s_structure_bsp_reference *bsp);

/* Unloads a structure and its optional lightmap. For each tag, it calls the geometry cache to release the
   streamed blocks before clearing the tag's address. */
void __fastcall cache_files_unload_structure_bsp(s_structure_bsp_reference *bsp);

/* Returns the address of a tag if it belongs to the group, or NULL. The full tag index must match the entry in the
   slot selected by its low 16 bits. The tag's own group and either parent group qualify. */
__declspec(noinline) void *__fastcall cache_tag_get_in_group(long group_tag, long tag_index);

/* Returns the full index of the next tag in the iterator's group, or NONE at the end of the table.
   Set next_index to zero before the first call. It advances once for each slot examined.
   group_tag holds the desired group, which also matches its descendants, or NONE for all occupied slots. */
long __fastcall cache_list_find_next(s_tag_iterator *iterator);

/* Reads into buffer at the packed offset and returns true only if the read delivers exactly size bytes.
   Waits for the read to finish and ignores the file index. */
bool __fastcall cache_file_read_and_wait(unsigned __int64 location, long size, void *buffer);

/* Returns the fraction copied, or the work left to copy, for a map and the shared maps it depends on. mode is an
   e_map_load_progress_mode and picks one of the two. type is the map's e_map_type. Each map counts in proportion to
   its estimated copy time. A dependency that fails three times counts as complete, as does the campaign shared map
   for the introduction. Three failures of the requested map give zero in either mode. */
real __stdcall map_load_get_progress(byte *map_name, long mode, long type);

/* Estimates the time left to copy the map and its dependencies, in milliseconds rounded down to whole seconds. */
long __fastcall map_load_get_remaining_time(long type, char const *map_name);

#endif
