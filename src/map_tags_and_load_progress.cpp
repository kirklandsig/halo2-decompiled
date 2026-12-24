// @flags /O2 /arch:SSE /Gr
/* MAP_TAGS_AND_LOAD_PROGRESS.CPP: the map cache file: its header (0x800 bytes between 'head'
   and 'foot'), the tag index read from it, tag lookups by group and the
   structure bsp it loads. */

#include "base_definitions.h"
#include "globals.h"
#include "async.h"
#include "map_tags_and_load_progress.h"
#include <xtl.h>
#include <string.h>
#include "cache_copy_globals.h"

struct s_cache_tag_instance
{
	long group_tag;
	long datum_index;
	void *address;
	long size;
};

struct s_cache_tag_group
{
	long group_tag;
	long parent_group_tags[2];
};

struct s_structure_bsp_reference
{
	dword offset;
	long size;
	s_structure_bsp_header *address;
	byte unknown0c[8];
	long bsp_tag_index;
	byte unknown18[4];
	long lightmap_tag_index;
};

struct s_tag_iterator
{
	long unknown00;
	long unknown04;
	long datum_index;
	long next_index;
	long group_tag;
};

long binary_search_elements(const void *key, const void *base, long count, long element_size, long (__stdcall *compare)(const void *, const void *, const void *), const void *context);
long cache_file_queue_location_read(dword location, long size, void *buffer, dword *bytes_read, bool *done, long category, long priority);
void cache_files_wait_for_reads(void);
long cache_file_get_maximum_size(long type);


s_cache_file_globals cache_file_globals;

#define CACHE_TAG_INSTANCES ((s_cache_tag_instance *)g_tag_instances)

// @retail 0x122870
bool cache_header_verify(s_cache_header const *header)
{
	bool result = false;
	FILETIME time;

	GetSystemTimeAsFileTime(&time);
	if (header->header_signature == 'head' &&
		header->footer_signature == 'foot' &&
		header->size >= 0 && header->size <= 0x20800000 &&
		header->type >= 0 && header->type < 5 &&
		header->size <= cache_file_get_maximum_size(header->type) &&
		strlen(header->name) < sizeof(header->name) &&
		header->version == 8)
	{
		result = true;
	}
	return result;
}

/* the open cache files (0x804 bytes each, disc_error_overlay.cpp): a handle and
   the file's header */
struct s_cache_file
{
	HANDLE handle;
	byte header[0x800];
};

#include "cache_file_table.h"

long cache_file_find(char const *map_name);
bool cache_file_read_and_wait(unsigned __int64 location, long size, void *buffer);
bool __stdcall version_is_compatible(char const *version);

/* set when a map fails to load (the main loop shows the error) */
#if GAME_BUILD // fields of the saved preferences in the whole game
#include "saved_preferences.h"
#else
long g_global_preferences_map_cache_version;
extern bool g_global_preferences_dirty;
#endif

/* the scenario tag of the loaded map */
extern long g_loaded_scenario_datum;

/* takes size bytes, rounded up to whole pages, from the bottom of the
   current physical memory stage; NULL when it is full */
static __forceinline void *physical_memory_malloc_low(long size, dword protect)
{
	void *result = NULL;
	long stage = g_physical_memory_stages.heap_depth;
	long *bottom = &g_physical_memory_stages.stage_bottoms[stage];
	long aligned_size = (size + 0xfff) & 0xfffff000;
	long address = g_physical_memory_stages.stage_bottoms[stage];
	long top = address + aligned_size;

	if (top <= g_physical_memory_stages.stage_tops[stage])
	{
		*bottom = top;
		result = (void *)address;
		if (address)
		{
			result = (void *)(address | 0x80000000);
			if (result)
				XPhysicalProtect(result, aligned_size, protect);
		}
	}
	return result;
}

static inline long cache_file_sector_align(long size)
{
	if (size & 0x1ff)
		size = (size | 0x1ff) + 1;
	return size;
}

/* loads a map's cache file: its header, then its tag data (the tags header
   and the tag instances) into physical memory; points the tag instances, the
   scenario and the globals at what it read */
// @retail 0x1228f0
bool cache_files_load_map(char const *map_name)
{
	long scenario_index = NONE;
	bool result = false;

	g_cache_file_table.current = cache_file_find(map_name);
	s_cache_file *file = &g_cache_file_table.files[g_cache_file_table.current];
	cache_file_globals.header = *(s_cache_header *)file->header;
	if (cache_header_verify(&cache_file_globals.header) && version_is_compatible(cache_file_globals.header.build_version))
	{
		cache_file_globals.tag_memory = physical_memory_malloc_low(cache_file_globals.header.tag_memory_size, PAGE_READWRITE);
		result = cache_file_globals.tag_memory != NULL;
		if (result)
		{
			result = cache_file_read_and_wait(cache_file_location_make(NONE, cache_file_globals.header.tag_data_offset),
				cache_file_sector_align(cache_file_globals.header.tag_data_size), cache_file_globals.tag_memory);
			if (!result)
			{
				g_global_preferences_map_cache_version = 0;
				g_global_preferences_dirty = true;
			}
			else
			{
				result = cache_file_read_and_wait(cache_file_location_make(NONE, cache_file_globals.header.tag_data_offset + cache_file_globals.header.tag_data_size),
					cache_file_sector_align(cache_file_globals.header.trailing_tag_size),
					(byte *)cache_file_globals.tag_memory - cache_file_globals.header.trailing_tag_size + cache_file_globals.header.tag_memory_size);
				if (!result)
				{
					g_global_preferences_map_cache_version = 0;
					g_global_preferences_dirty = true;
				}
				else
				{
					s_cache_tags_header *tags = (s_cache_tags_header *)cache_file_globals.tag_memory;

					if (!tags->instances || tags->instance_count <= 0 || tags->signature != 'tags')
						result = false;
					if (result)
					{
						cache_file_globals.tags = tags;
						g_tag_instances = (s_tag_instance *)tags->instances;
						result = true;
						cache_file_globals.loaded = result;
						scenario_index = tags->scenario_index;
					}
					else
					{
						g_global_preferences_map_cache_version = 0;
						g_global_preferences_dirty = true;
					}
				}
			}
		}
	}
	if (!result)
	{
		if (cache_file_globals.tag_memory)
			cache_file_globals.tag_memory = NULL;
		if (g_cache_file_table.current != NONE)
		{
			cache_files_wait_for_reads();
			g_cache_file_table.current = NONE;
		}
		/* a statement the release build compiles out: retail keeps the
		   close's join as its own block (the instance table is reloaded there) */
		do {} while (false);
	}
	g_loaded_scenario_datum = scenario_index;
	if (scenario_index != NONE)
	{
		g_scenario = (s_palette_source_globals *)CACHE_TAG_INSTANCES[scenario_index & 0xffff].address;
		g_globals_tag = (s_tag_header_globals *)CACHE_TAG_INSTANCES[cache_file_globals.tags->globals_index & 0xffff].address;
		return true;
	}
	return result;
}

// @retail 0x122af0
void cache_files_dispose_map(void)
{
	if (g_cache_file_table.current != NONE)
	{
		cache_files_wait_for_reads();
		g_cache_file_table.current = NONE;
	}
	cache_file_globals.loaded = false;
	cache_file_globals.tag_memory = NULL;
	memset(&cache_file_globals.header, 0, sizeof(cache_file_globals.header));
	g_tag_instances = NULL;
	cache_file_globals.tags = NULL;
	cache_file_globals.bsp = NULL;
}

bool cache_file_read_and_wait(unsigned __int64 location, long size, void *buffer);

// @retail 0x122b40
bool cache_files_load_structure_bsp(s_structure_bsp_reference *bsp)
{
	bool result = false;
	long size = bsp->size;

	if (size & 0x1ff)
		size = (size | 0x1ff) + 1;
	if (cache_file_read_and_wait(cache_file_location_make(NONE, bsp->offset), size, bsp->address) && bsp->address->signature == 'sbsp')
	{
		cache_file_globals.bsp = bsp->address;
		CACHE_TAG_INSTANCES[(short)bsp->bsp_tag_index].address = cache_file_globals.bsp->bsp_address;
		long lightmap_tag_index = bsp->lightmap_tag_index;
		if (lightmap_tag_index != NONE)
			CACHE_TAG_INSTANCES[(short)lightmap_tag_index].address = cache_file_globals.bsp->lightmap_address;
		result = true;
	}
	return result;
}

/* geometry_cache: forgets the streamed blocks of a tag (geometry_cache_blocks.cpp) */
void geometry_cache_unload_tag_blocks(long tag_index);

static inline void cache_files_unload_tag(long const &tag_index)
{
	long index = tag_index;
	s_cache_tag_instance *instance = &CACHE_TAG_INSTANCES[(short)index];

	geometry_cache_unload_tag_blocks(tag_index);
	instance->address = NULL;
}

// @retail 0x122bc0
void cache_files_unload_structure_bsp(s_structure_bsp_reference *bsp)
{
	cache_files_unload_tag(bsp->bsp_tag_index);
	if (bsp->lightmap_tag_index != NONE)
	{
		cache_files_unload_tag(bsp->lightmap_tag_index);
	}
	cache_file_globals.bsp = NULL;
}
s_cache_tag_group *cache_tag_group_get(long group_tag);

s_cache_tag_instance *cache_tag_instance_get(long tag_index);

static inline bool cache_tag_group_is(s_cache_tag_group const *group, long group_tag)
{
	return group->group_tag == group_tag || group->parent_group_tags[0] == group_tag || group->parent_group_tags[1] == group_tag;
}

__declspec(noinline) void *cache_tag_get_in_group(long group_tag, long tag_index);

// Gets the data of a tag, or null when the tag is missing or not of the wanted group.
// @retail 0x122c10
void *cache_tag_get_in_group(long group_tag, long tag_index)
{
	s_cache_tag_instance *instance = NULL;
	if ((short)tag_index >= 0)
	{
		long count = cache_file_globals.tags->instance_count;
		long index = (short)tag_index;
		if (index < count)
		{
			if (tag_index == CACHE_TAG_INSTANCES[index].datum_index)
				instance = &CACHE_TAG_INSTANCES[index];
		}
	}
	void *result = NULL;

	if (instance && cache_tag_group_is(cache_tag_group_get(instance->group_tag), group_tag))
		result = instance->address;
	return result;
}

// Moves to the next tag of the wanted group, or of any group, and returns its index or -1.
// @retail 0x122c70
long cache_list_find_next(s_tag_iterator *iterator)
{

	long local_0 = NONE;
	while (iterator->next_index < cache_file_globals.tags->instance_count)
	{
		s_cache_tag_instance *instance = &CACHE_TAG_INSTANCES[iterator->next_index++];
		if (instance && instance->group_tag != NONE && instance->datum_index != NONE)
		{
			if (iterator->group_tag != NONE)
			{
				s_cache_tag_group *group = cache_tag_group_get(instance->group_tag);
				if (iterator->group_tag != group->group_tag && iterator->group_tag != group->parent_group_tags[0] && iterator->group_tag != group->parent_group_tags[1])
					continue;
			}
			iterator->datum_index = instance->datum_index;
			local_0 = instance->datum_index;
			break;
		}
	}
	return local_0;
}

// @retail 0x122cf0
long __stdcall cache_tag_group_compare(void const *a, void const *b, void const *context)
{
	return *(long const *)a - *(long const *)b;
}

// @retail 0x122d00
s_cache_tag_group *cache_tag_group_get(long group_tag)
{
	s_cache_tag_group *result = NULL;

	if (cache_file_globals.tags)
	{
		s_cache_tag_group key = { group_tag, NONE, NONE };
		long index = binary_search_elements(&key, cache_file_globals.tags->groups, cache_file_globals.tags->group_count, sizeof(s_cache_tag_group), cache_tag_group_compare, NULL);
		if (index != NONE)
			result = &cache_file_globals.tags->groups[index];
	}
	return result;
}

// Reads part of a map file into memory, waits for it, and tells whether all of it was read.
// @retail 0x122d60
bool cache_file_read_and_wait(unsigned __int64 location, long size, void *buffer)
{
	/* the read's completion flag lives in the offset's half once the offset
	   is read */
	s_cache_file_location *parts = (s_cache_file_location *)&location;
	bool *done = (bool *)&parts->offset;
	bool result = false;
	dword bytes_read;
	cache_file_queue_location_read(parts->offset, size, buffer, &bytes_read, done, 2, 6);
	async_wait_until_done(done, false);
	if (bytes_read == size)
		result = true;
	return result;
}

long map_location_get(char const *map_name);
bool map_names_equal(char const *map_name, char const *other_map_name);
bool cache_copy_is_pending(real *progress);
extern char const *g_map_shared_path;
extern char const *g_map_campaign_shared_path;
extern char const *g_map_main_menu_path;
extern char const *g_map_introduction_path;

static __forceinline void cache_map_progress(char const *name, real *output)
{
	*output = 0.0f;
	long location = map_location_get(name);
	if (location == 3)
	{
		*output = 1.0f;
	}
	else if (location == 2)
	{
		if (map_names_equal(g_cache_copy_globals.path, name))
			cache_copy_is_pending(output);
	}
	else
	{
		*output = 0.0f;
	}
}

// Weighs how far a map and the shared maps it needs are copied, as a fraction or as the work left.
// @retail 0x122dd0
real __stdcall map_load_get_progress(byte *map_name, long mode, long type)
{
	real map_weight = 100.0f;
	real progress = 0.0f;
	long location = map_location_get((char const *)map_name);
	real map_progress;
	cache_map_progress((char const *)map_name, &map_progress);
	real menu_query;
	cache_map_progress(g_map_main_menu_path, &menu_query);
	real menu_progress = menu_query;
	real shared_query;
	cache_map_progress(g_map_shared_path, &shared_query);
	real shared_progress = shared_query;
	real campaign_query;
	cache_map_progress(g_map_campaign_shared_path, &campaign_query);
	real campaign_progress = campaign_query;
	if (!strcmp((char const *)map_name, g_map_introduction_path))
		map_weight = 90.0f;
	else if (type == 0)
		map_weight = 280.0f;
	else if (type == 1)
		map_weight = 100.0f;
	long menu_state = map_location_get(g_map_main_menu_path);
	long shared_state = map_location_get(g_map_shared_path);
	long campaign_state = map_location_get(g_map_campaign_shared_path);
	if (menu_state == 4) menu_progress = 1.0f;
	if (shared_state == 4) shared_progress = 1.0f;
	if (campaign_state == 4) campaign_progress = 1.0f;
	if (!strcmp((char const *)map_name, g_map_introduction_path)) campaign_progress = 1.0f;
	real weight = 0.0f;
	switch (type)
	{
	case 0:
		weight = 500.0f;
		progress = campaign_progress * weight;
	case 1:
	case 4:
		progress = shared_progress * 200.0f + progress;
		weight += 200.0f;
	case 3:
		progress = menu_progress * 80.0f + progress;
		weight += 80.0f;
	case 2:
		progress = map_progress * map_weight + progress;
		weight += map_weight;
	}
	if (weight >= 0.0f)
	{
		switch (mode)
		{
		case 0:
			progress /= weight;
			if (progress < 0.0f) progress = 0.0f;
			else if (progress > 1.0f) progress = 1.0f;
			break;
		case 1:
			progress = weight - progress;
			break;
		default:
			__assume(0);
		}
	}
	else
	{
		progress = 1.0f;
	}
	if (location == 4) progress = 0.0f;
	return progress;
}

// Estimates how many milliseconds it still takes until a map and the maps it needs are copied.
// @retail 0x122db0
long map_load_get_remaining_time(long type, char const *map_name)
{
	return ((long)map_load_get_progress((byte *)map_name, 1, type) / 4) * 1000;
}
