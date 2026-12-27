// @flags /O2 /arch:SSE /Gr
/* The map loader reads the tag index from the cache and uses it to find tags by group.
   It updates the index when it loads a structure BSP, a section of the level, and its optional lightmap.
   Copy progress includes the shared maps a level needs.
   Start at cache_files_load_map for tags or map_load_get_progress near the end for copy progress. */

#include "base_definitions.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "async.h"
#include "map_tags_and_load_progress.h"
#include <xtl.h>
#include <string.h>
#include "cache_copy_globals.h"
#include "cache_file_reads.h"
#include "cache_file_cleanup.h"
#include "cache_file_size_limits.h"
#include "cache_copy_requests.h"
#include "version_compatibility.h"
#include "geometry_cache_blocks.h"
#include "map_transfer_status.h"
#include "loading.h"
#include "cache_file_record.h"
#include "saved_preferences.h"
#if GAME_BUILD
#include "game_notes.h"
#include "sound_portal_paths.h"
#include "structure_geometry.h"
#endif

#define k_physical_address_high_bit_mask 0x80000000

enum
{
	k_cache_parent_group_count = 2,
	k_invalid_map_cache_version = 0,
	k_physical_page_size = 0x1000,
	k_milliseconds_per_second = 1000
};

/* A kind of tag, such as weapons, with the kinds it belongs to in turn, such as items and objects.
   All three are four-character codes (e_tag_code). NONE stands for a missing parent. */
struct s_cache_tag_group
{
	long group_tag;
	long parent_group_tags[k_cache_parent_group_count];
};

long binary_search_elements(const void *key, const void *base, long count, long element_size,
	long (__stdcall *compare)(const void *, const void *, const void *), const void *context);

s_cache_file_globals cache_file_globals;

/* The table of the loaded tags with the fields that the cache itself needs. s_tag_instance in globals.h gives the
   same entries typed pointers for the readers of the tags. */
#define CACHE_TAG_INSTANCES ((s_cache_tag_instance *)g_tag_instances)

// Returns true if the map header passes all checks on its signatures, size, type, name and format version.
// The loader checks the build version separately before reading tags.
// @retail 0x122870
bool cache_header_verify(s_cache_header const *header)
{
	bool result = false;
	FILETIME time;

	// The original reads the clock even though the checks never use the time.
	GetSystemTimeAsFileTime(&time);
	if (header->header_signature == 'head' &&
		header->footer_signature == 'foot' &&
		header->size >= 0 && header->size <= k_maximum_campaign_shared_map_size &&
		header->type >= 0 && header->type < k_map_type_count &&
		header->size <= cache_file_get_maximum_size(header->type) &&
		strlen(header->name) < sizeof(header->name) &&
		header->version == k_cache_header_version)
	{
		result = true;
	}
	return result;
}

extern long g_loaded_scenario_datum;

/* Allocates whole pages at the bottom of the current memory stage. A stage is a nested range of physical memory
   whose allocations are all released together. Returns NULL if the rounded size would cross the top of the stage. */
static __forceinline void *physical_memory_malloc_low(long size, dword protect)
{
	void *result = NULL;
	long stage = g_physical_memory_stages.heap_depth;
	long *bottom = &g_physical_memory_stages.stage_bottoms[stage];
	long aligned_size = (size + k_physical_page_size - 1) & ~(dword)(k_physical_page_size - 1);
	long address = g_physical_memory_stages.stage_bottoms[stage];
	long top = address + aligned_size;

	if (top <= g_physical_memory_stages.stage_tops[stage])
	{
		*bottom = top;
		result = (void *)address;
		if (address)
		{
			result = (void *)(address | k_physical_address_high_bit_mask);
			if (result)
				XPhysicalProtect(result, aligned_size, protect);
		}
	}
	return result;
}

/* Rounds a byte count up to whole disk sectors. */
static inline long cache_file_sector_align(long size)
{
	if (size & (k_cache_file_sector_size - 1))
		size = (size | (k_cache_file_sector_size - 1)) + 1;
	return size;
}

/* Loads the tags of a map that already has a cache slot and returns true on success. The tags go into physical
   memory, and the tag index gives the places of the scenario and globals. A failed read or an invalid tag index
   resets the saved cache version so cache_files_reset_and_open discards the files on the next startup. */
// @retail 0x1228f0
bool cache_files_load_map(char const *map_name)
{
	long scenario_index = NONE;
	bool result = false;

	// Check the cached header and build before reserving the map memory.
	g_cache_file_table.current = cache_file_find(map_name);
	s_cache_file *file = &g_cache_file_table.files[g_cache_file_table.current];
	cache_file_globals.header = *(s_cache_header *)file->header;
	if (cache_header_verify(&cache_file_globals.header) && version_is_compatible(cache_file_globals.header.build_version))
	{
		cache_file_globals.tag_memory = physical_memory_malloc_low(cache_file_globals.header.tag_memory_size, PAGE_READWRITE);
		result = cache_file_globals.tag_memory != NULL;
		if (result)
		{
			// Read the tag index first. A failed read invalidates the cache for the next startup.
			result = cache_file_read_and_wait(cache_file_location_make(NONE, cache_file_globals.header.tag_data_offset),
				cache_file_sector_align(cache_file_globals.header.tag_data_size), cache_file_globals.tag_memory);
			if (!result)
			{
				global_preferences_globals.current.map_cache_version = k_invalid_map_cache_version;
				global_preferences_globals.dirty = true;
			}
			else
			{
				/* Adjacent blocks on disk go to opposite ends of tag memory. */
				result = cache_file_read_and_wait(cache_file_location_make(NONE,
					cache_file_globals.header.tag_data_offset + cache_file_globals.header.tag_data_size),
					cache_file_sector_align(cache_file_globals.header.trailing_tag_size),
					(byte *)cache_file_globals.tag_memory - cache_file_globals.header.trailing_tag_size + cache_file_globals.header.tag_memory_size);
				if (!result)
				{
					global_preferences_globals.current.map_cache_version = k_invalid_map_cache_version;
					global_preferences_globals.dirty = true;
				}
				else
				{
					// Publish the tag table only after both blocks have arrived and its header checks out.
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
						global_preferences_globals.current.map_cache_version = k_invalid_map_cache_version;
						global_preferences_globals.dirty = true;
					}
				}
			}
		}
	}

	// Release the cache slot on failure. The caller releases the memory stage.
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
		do
		{
		} while (false);
	}

	/* A valid tag index can lack a scenario. The load then succeeds without setting either pointer. */
	g_loaded_scenario_datum = scenario_index;
	if (scenario_index != NONE)
	{
		g_scenario = (s_loaded_scenario *)CACHE_TAG_INSTANCES[scenario_index & k_tag_index_mask].address;
		g_globals_tag = (s_tag_header_globals *)CACHE_TAG_INSTANCES[cache_file_globals.tags->globals_index & k_tag_index_mask].address;
		return true;
	}
	return result;
}

// Waits for pending reads, releases the map's cache slot and clears the cache's tag pointers.
// The caller owns the map's memory stage and clears the scenario and globals pointers.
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

#if GAME_BUILD
/* The room for the points of a portal while the camera clips it (portal_get_projection) */
enum { k_portal_point_limit = 64 };

/* Tells whether the game's tables have room for a part of a level: for its clusters, instances, portals with their
   points, background sounds and sound environments. The console never asks and writes past them. */
static bool structure_bsp_has_room(s_structure_bsp_tag const *structure)
{
	bool result = structure->cluster_count <= k_maximum_clusters &&
		structure->instance_count <= k_structure_instance_limit &&
		structure->portal_count <= k_machine_portal_limit &&
		structure->background_sound_count <= k_maximum_background_sounds &&
		structure->sound_environment_count <= k_maximum_background_sounds;

	for (long i = 0; result && i < structure->portal_count; i++)
		result = structure->portals[i].vertex_count <= k_portal_point_limit;
	if (!result)
		port_game_note("a part of this level is larger than the game has room for: it is not loaded");
	return result;
}
#endif

// Loads a structure BSP and its optional lightmap and returns true on success.
// A structure BSP holds one part of the level's geometry. Both share one read, rounded up to whole sectors.
// The block must carry the 'sbsp' signature. The PC version also refuses a part that is too large for
// the game's tables. Only then do the tag entries point into the new block.
// @retail 0x122b40
bool cache_files_load_structure_bsp(s_structure_bsp_reference *bsp)
{
	bool result = false;
	long size = bsp->size;

	// Keep the sector rounding inline here for the original compiler.
	if (size & (k_cache_file_sector_size - 1))
		size = (size | (k_cache_file_sector_size - 1)) + 1;
	if (cache_file_read_and_wait(cache_file_location_make(NONE, bsp->offset), size, bsp->address) &&
#if GAME_BUILD
		bsp->address->signature == 'sbsp' && structure_bsp_has_room((s_structure_bsp_tag const *)bsp->address->bsp_address))
#else
		bsp->address->signature == 'sbsp')
#endif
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

/* Releases the streamed blocks of one tag and clears its address. */
static inline void cache_files_unload_tag(long const &tag_index)
{
	// A copy of the tag index selects the slot to match the original's code. The cache gets the full index.
	long index = tag_index;
	s_cache_tag_instance *instance = &CACHE_TAG_INSTANCES[(short)index];

	geometry_cache_unload_tag_blocks(tag_index);
	instance->address = NULL;
}

// Clears the tag addresses of a structure BSP and its lightmap.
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

/* Tells whether a group is the one asked for or descends from it. */
static inline bool cache_tag_group_is(s_cache_tag_group const *group, long group_tag)
{
	return group->group_tag == group_tag || group->parent_group_tags[0] == group_tag || group->parent_group_tags[1] == group_tag;
}

// Returns the tag's address if the full index is valid and the requested group is the tag's own
// group or either parent group. Otherwise it returns NULL.
// The tag's group must exist in the group table.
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
			if (tag_index == g_tag_instances[index].datum_index)
				instance = &CACHE_TAG_INSTANCES[index];
		}
	}
	void *result = NULL;

	if (instance && cache_tag_group_is(cache_tag_group_get(instance->group_tag), group_tag))
		result = instance->address;
	return result;
}

// Finds the next tag of the iterator's group and returns its full index, or NONE at the end of the table.
// A group of NONE accepts every occupied slot. A specific group also matches its descendants.
// @retail 0x122c70
long cache_list_find_next(s_tag_iterator *iterator)
{
	long tag_index = NONE;
	while (iterator->next_index < cache_file_globals.tags->instance_count)
	{
		s_tag_instance *instance = &g_tag_instances[iterator->next_index++];
		// The cache reads the unsigned group code as a long for the NONE test and the group lookup.
		if (instance && (long)instance->group_tag != NONE && instance->datum_index != NONE)
		{
			if (iterator->group_tag != NONE)
			{
				s_cache_tag_group *group = cache_tag_group_get((long)instance->group_tag);
				if (iterator->group_tag != group->group_tag &&
					iterator->group_tag != group->parent_group_tags[0] &&
					iterator->group_tag != group->parent_group_tags[1])
					continue;
			}
			iterator->datum_index = instance->datum_index;
			tag_index = instance->datum_index;
			break;
		}
	}
	return tag_index;
}

// Compares two groups by group tag for the binary search in cache_tag_group_get.
// @retail 0x122cf0
long __stdcall cache_tag_group_compare(void const *key, void const *entry, void const *context)
{
	return ((s_cache_tag_group const *)key)->group_tag - ((s_cache_tag_group const *)entry)->group_tag;
}

// Finds the record of a group in the loaded map, or returns NULL if the map has no such group.
// The cache stores groups in order by group tag so lookups can use a binary search.
// @retail 0x122d00
s_cache_tag_group *cache_tag_group_get(long group_tag)
{
	s_cache_tag_group *result = NULL;

	if (cache_file_globals.tags)
	{
		s_cache_tag_group key = { group_tag, NONE, NONE };
		long index = binary_search_elements(&key, cache_file_globals.tags->groups,
			cache_file_globals.tags->group_count, sizeof(s_cache_tag_group), cache_tag_group_compare, NULL);
		if (index != NONE)
			result = &cache_file_globals.tags->groups[index];
	}
	return result;
}

// Reads from a map file into buffer and returns true only if the read delivers exactly size bytes.
// Waits until the read ends. The read queue uses only the offset half of the location.
// @retail 0x122d60
bool cache_file_read_and_wait(unsigned __int64 location, long size, void *buffer)
{
	/* The completion flag reuses the offset's storage to match the original code. */
	s_cache_file_location *parts = (s_cache_file_location *)&location;
	bool *done = (bool *)&parts->offset;
	bool result = false;
	dword bytes_read;
	cache_file_queue_location_read(parts->offset, size, buffer, &bytes_read, done, _async_category_map_tags,
		k_async_priority_waited_for);
	async_wait_until_done(done, false);
	if (bytes_read == size)
		result = true;
	return result;
}

// Gives the copied fraction of one map, from 0 to 1. A cached map counts as complete.
// Only the current copy can contribute partial progress.
static __forceinline void cache_map_progress(char const *name, real *fraction)
{
	*fraction = 0.0f;
	long location = map_location_get(name);
	if (location == _map_location_cached)
	{
		*fraction = 1.0f;
	}
	else if (location == _map_location_copying)
	{
		if (map_names_equal(g_cache_copy_globals.path, name))
			cache_copy_is_pending(fraction);
	}
	else
	{
		*fraction = 0.0f;
	}
}

/* How much each map counts in the progress. One unit is about a quarter of a second. */
#define k_introduction_map_weight 90.0f
#define k_campaign_map_weight 280.0f
#define k_multiplayer_map_weight 100.0f
#define k_campaign_shared_map_weight 500.0f
#define k_shared_map_weight 200.0f
#define k_main_menu_map_weight 80.0f

enum
{
	k_map_load_weight_per_second = 4
};

// Reports the fraction copied or the weighted work left for the map and its dependencies.
// A dependency that exhausts its copy attempts counts as complete.
// If the requested map exhausts its attempts, both modes return zero.
// @retail 0x122dd0
real __stdcall map_load_get_progress(byte *map_name, long mode, long type)
{
	// Sample the level and its dependencies separately. Only one copy can be in progress.
	real map_weight = k_multiplayer_map_weight;
	real progress = 0.0f;
	long map_location = map_location_get((char const *)map_name);
	real map_progress;
	cache_map_progress((char const *)map_name, &map_progress);
	real menu_query;
	cache_map_progress(g_map_main_menu_path, &menu_query);
	real menu_progress = menu_query;
	real shared_query;
	cache_map_progress(g_map_shared_path, &shared_query);
	real shared_progress = shared_query;
	real campaign_shared_query;
	cache_map_progress(g_map_campaign_shared_path, &campaign_shared_query);
	real campaign_shared_progress = campaign_shared_query;

	// The estimate gives the introduction less weight than a full campaign level.
	if (!strcmp((char const *)map_name, g_map_introduction_path))
		map_weight = k_introduction_map_weight;
	else if (type == _map_type_campaign)
		map_weight = k_campaign_map_weight;
	else if (type == _map_type_multiplayer)
		map_weight = k_multiplayer_map_weight;

	// A failed dependency cannot make any more progress, so give it its full share.
	long menu_state = map_location_get(g_map_main_menu_path);
	long shared_state = map_location_get(g_map_shared_path);
	long campaign_shared_state = map_location_get(g_map_campaign_shared_path);
	if (menu_state == _map_location_failed)
		menu_progress = 1.0f;
	if (shared_state == _map_location_failed)
		shared_progress = 1.0f;
	if (campaign_shared_state == _map_location_failed)
		campaign_shared_progress = 1.0f;
	// For the introduction, the campaign shared map always counts as complete.
	if (!strcmp((char const *)map_name, g_map_introduction_path))
		campaign_shared_progress = 1.0f;

	// The cases fall through to include each dependency once. Campaign levels count all three.
	real weight = 0.0f;
	switch (type)
	{
	case _map_type_campaign:
		weight = k_campaign_shared_map_weight;
		progress = campaign_shared_progress * weight;
	case _map_type_multiplayer:
	case _map_type_campaign_shared:
		progress = shared_progress * k_shared_map_weight + progress;
		weight += k_shared_map_weight;
	case _map_type_shared:
		progress = menu_progress * k_main_menu_map_weight + progress;
		weight += k_main_menu_map_weight;
	case _map_type_main_menu:
		progress = map_progress * map_weight + progress;
		weight += map_weight;
	}

	// The loading bar needs a fraction. The music timer needs the amount left to copy.
	if (weight >= 0.0f)
	{
		switch (mode)
		{
		case _map_load_progress_fraction:
			progress /= weight;
			if (progress < 0.0f)
				progress = 0.0f;
			else if (progress > 1.0f)
				progress = 1.0f;
			break;
		case _map_load_progress_work_left:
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
	if (map_location == _map_location_failed)
		progress = 0.0f;
	return progress;
}

// Estimates the time left to copy the map and its dependencies, in whole seconds expressed as milliseconds.
// @retail 0x122db0
long map_load_get_remaining_time(long type, char const *map_name)
{
	return ((long)map_load_get_progress((byte *)map_name, _map_load_progress_work_left,
		type) / k_map_load_weight_per_second) * k_milliseconds_per_second;
}
