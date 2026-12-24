// @flags /O2 /arch:SSE /Gr
/* The map loader reads the tag index from the cache and uses it to find tags by group and to
   load each structure BSP and its lightmap. Copy progress includes the shared maps a level needs. */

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

// The cache accepts format version 8. The loader checks the build version separately before reading tags.
// @retail 0x122870
bool cache_header_verify(s_cache_header const *header)
{
	bool result = false;
	FILETIME time;

	// The original reads the clock even though the checks never use the time.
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

/* Each 0x804-byte slot keeps the header in memory as long as the cache file is open. */
struct s_cache_file
{
	HANDLE handle;
	byte header[0x800];
};

#include "cache_file_table.h"

long cache_file_find(char const *map_name);
bool cache_file_read_and_wait(unsigned __int64 location, long size, void *buffer);
bool __stdcall version_is_compatible(char const *version);


/* The PC build updates the cache version in the saved preferences so the change survives a restart. */
#include "saved_preferences.h"

extern long g_loaded_scenario_datum;

/* Allocations grow from the bottom of the current memory stage in 4 KB pages.
   The allocation fails with NULL if the rounded size would cross the top of the stage. */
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

/* The map must already have a cache slot. The loader reads the tags into physical memory and
   locates the scenario and globals in the tag index. A failed read or an invalid tag index resets
   the saved cache version so cache_files_reset_and_open discards the files on the next startup. */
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
				global_preferences_globals.current.map_cache_version = 0;
				global_preferences_globals.dirty = true;
			}
			else
			{
				/* Adjacent blocks on disk go to opposite ends of tag memory. */
				result = cache_file_read_and_wait(cache_file_location_make(NONE, cache_file_globals.header.tag_data_offset + cache_file_globals.header.tag_data_size),
					cache_file_sector_align(cache_file_globals.header.trailing_tag_size),
					(byte *)cache_file_globals.tag_memory - cache_file_globals.header.trailing_tag_size + cache_file_globals.header.tag_memory_size);
				if (!result)
				{
					global_preferences_globals.current.map_cache_version = 0;
					global_preferences_globals.dirty = true;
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
						global_preferences_globals.current.map_cache_version = 0;
						global_preferences_globals.dirty = true;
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
		/* The empty loop matches the original code. */
		do {} while (false);
	}
	/* A valid tag index can lack a scenario. The load then succeeds without setting either pointer. */
	g_loaded_scenario_datum = scenario_index;
	if (scenario_index != NONE)
	{
		g_scenario = (s_palette_source_globals *)CACHE_TAG_INSTANCES[scenario_index & 0xffff].address;
		g_globals_tag = (s_tag_header_globals *)CACHE_TAG_INSTANCES[cache_file_globals.tags->globals_index & 0xffff].address;
		return true;
	}
	return result;
}

// Pending reads finish before the slot becomes available again. The caller owns the map's memory stage.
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

// The BSP and its optional lightmap share one read, rounded up to 512-byte sectors.
// Once the 'sbsp' signature checks out, their tag entries point into the new block.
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

void geometry_cache_unload_tag_blocks(long tag_index);

static inline void cache_files_unload_tag(long const &tag_index)
{
	long index = tag_index;
	s_cache_tag_instance *instance = &CACHE_TAG_INSTANCES[(short)index];

	geometry_cache_unload_tag_blocks(tag_index);
	instance->address = NULL;
}

// The geometry cache must release each tag's streamed blocks before its address is cleared.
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

// The full tag index must match the entry in the slot selected by its low 16 bits.
// The tag's own group and either parent group qualify. A failed lookup returns NULL.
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

// A group of NONE accepts every occupied slot. A specific group also matches its descendants.
// The iterator returns the full tag index on a match and NONE at the end of the table.
// @retail 0x122c70
long cache_list_find_next(s_tag_iterator *iterator)
{
	long tag_index = NONE;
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
			tag_index = instance->datum_index;
			break;
		}
	}
	return tag_index;
}

// @retail 0x122cf0
long __stdcall cache_tag_group_compare(void const *a, void const *b, void const *context)
{
	return *(long const *)a - *(long const *)b;
}

// The cache stores groups in order by group tag so lookups can use a binary search.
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

// The read queue uses only the offset half of the location. A short read counts as failure.
// @retail 0x122d60
bool cache_file_read_and_wait(unsigned __int64 location, long size, void *buffer)
{
	/* The completion flag reuses the offset's storage to match the original code. */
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

// Mode 0 reports the fraction copied from 0 to 1. Mode 1 reports the weighted work left.
// A dependency that fails three times counts as complete. If the requested map fails three times,
// both modes return zero.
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
	// For the introduction, the campaign shared map always counts as complete.
	if (!strcmp((char const *)map_name, g_map_introduction_path)) campaign_progress = 1.0f;
	real weight = 0.0f;
	// The cases fall through to include each dependency once. Campaign levels count all three.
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

// The estimate allows four units of work per second and returns whole seconds in milliseconds.
// @retail 0x122db0
long map_load_get_remaining_time(long type, char const *map_name)
{
	return ((long)map_load_get_progress((byte *)map_name, 1, type) / 4) * 1000;
}
