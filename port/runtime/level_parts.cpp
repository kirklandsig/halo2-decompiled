/* port/runtime/level_parts.cpp: looks through a part of a level as it comes from
   the file, before the game uses it.

   A level is read in parts, and each has its own rooms, walls and sounds. The
   game calls a part a structure (BSP). It is cut into clusters, about a room each,
   and the openings between them are portals. The game rejects a part with more
   than 512 clusters. For the other lists checked here, the port leaves out what
   does not fit and logs it once, as level_data.cpp does for the rest of the level.

   src/maps/map_tags_and_load_progress.cpp calls port_level_part_fits before it reads a
   part and port_level_part_data_fits after that (include/maps/level_limits.h).
   The file is built as a game file is, so it uses the game's own records. */

#include "level_memory.h"
#include "globals.h"
#include "sound_portal_paths.h"
#include "structure_cluster_portals.h"
#include "structure_geometry.h"

enum { k_portal_point_limit = 64 };	/* portal_get_projection in src/cameras/camera_observer_motion.cpp */

static char const k_too_many_clusters_words[] = "a part of this level has more than 512 rooms, and the game cannot count "
	"more. Play a version of the level with smaller parts";

/* Keeps in a cluster's list only the numbers below count, which is how many portals or instances the level's part has.
   A list that lies outside the memory becomes empty. */
static void cluster_fit_list(s_level_memory const *memory, word *numbers, long *number_count, long count)
{
	long kept = 0;

	memory->list_keep_inside(numbers, number_count);
	for (long i = 0; i < *number_count; i++)
	{
		if (numbers[i] < count)
			numbers[kept++] = numbers[i];
	}
	*number_count = kept;
}

/* Leaves a cluster only what its level's part has: the portals to other clusters, the instances of repeated geometry, its
   background sound and its sound environment. */
static void cluster_fit(s_level_memory const *memory, s_structure_bsp_tag const *structure, s_level_cluster *cluster)
{
	cluster_fit_list(memory, (word *)cluster->portal_indices, &cluster->portal_count, structure->portal_count);
	cluster_fit_list(memory, cluster->instance_indices, &cluster->instance_count, structure->instance_count);
	if (cluster->sound_index < 0 || cluster->sound_index >= structure->background_sound_count)
		cluster->sound_index = NONE;
	if (cluster->environment_index < 0 || cluster->environment_index >= structure->sound_environment_count)
		cluster->environment_index = NONE;
}

/* The portals that a door opens and closes, a run of s_machine_portal_references::portal_indices. It is a view of
   s_machine_portal_range in src/objects/machine_portals.cpp. */
struct s_door_portals
{
	byte door[8];
	short first;
	short count;
};
CHECK_SIZE(s_door_portals, 0xc);

/* Takes the portals from each door that names one which the level's part does not have.
   The door no longer controls them. Portals marked to start closed still start closed. */
static void doors_fit(s_level_memory const *memory, s_structure_bsp_tag *structure)
{
	static s_machine_portal_references no_doors;

	structure->portal_references = memory->record_or_empty(structure->portal_references, &no_doors);

	s_machine_portal_references *references = structure->portal_references;
	s_door_portals *doors = (s_door_portals *)references->machines;

	memory->list_keep_inside(doors, &references->machine_count);
	for (long i = 0; i < references->machine_count; i++)
	{
		word const *numbers = (word const *)references->portal_indices + doors[i].first;
		bool are_portals_there = doors[i].first >= 0 && memory->has(numbers, doors[i].count, sizeof(*numbers));

		for (long j = 0; are_portals_there && j < doors[i].count; j++)
			are_portals_there = numbers[j] < structure->portal_count;
		if (!are_portals_there)
			doors[i].count = 0;
	}
}

/* Fits the lists of a level's part to the game's tables. */
static void structure_fit(s_level_memory const *memory, s_structure_bsp_tag *structure)
{
	memory->list_fit(structure->portals, &structure->portal_count, k_machine_portal_limit,
		"a part of this level has more than 512 openings between its rooms: nobody sees through the rest of them");
	memory->list_fit(structure->instances, &structure->instance_count, k_structure_instance_limit,
		"a part of this level has more than 1024 pieces of repeated geometry: the rest of them are left out");
	memory->list_fit(structure->background_sounds, &structure->background_sound_count, k_maximum_background_sounds,
		"a part of this level has more than 64 background sounds: the rest of them are silent");
	memory->list_fit(structure->sound_environments, &structure->sound_environment_count, k_maximum_background_sounds,
		"a part of this level has more than 64 kinds of echo: the rest of them are left out");
	for (long i = 0; i < structure->portal_count; i++)
		memory->list_fit(structure->portals[i].vertices, &structure->portals[i].vertex_count, k_portal_point_limit,
			"a part of this level has an opening with more than 64 corners: the rest of them are left out");
	for (long i = 0; i < structure->cluster_count; i++)
		cluster_fit(memory, structure, &structure->clusters[i]);
	doors_fit(memory, structure);
}

/* Returns the memory of the level that is loaded. */
static s_level_memory loaded_level_memory(void)
{
	s_level_memory const memory = { (dword)cache_file_globals.tag_memory, (dword)cache_file_globals.header.tag_memory_size,
		cache_file_globals.tags->instances, cache_file_globals.tags->instance_count };
	return memory;
}

/* Returns true if a part of the loaded level goes where its data leaves room for it, behind the first block and before the
   second, and if its tag is in the level's list, where its address is kept. The console reads the part over the list or the
   data of the tags, and uses what is left of them. */
bool __fastcall port_level_part_fits(s_structure_bsp_reference const *part)
{
	s_level_memory const memory = loaded_level_memory();
	dword second_block_start = memory.size - second_block_size(&cache_file_globals.header);

	if (!memory.has(part, 1, sizeof(*part)))
		return port_level_tell_why(k_damaged_words);

	dword offset = (dword)part->address - memory.start;

	return (part->size >= (long)sizeof(s_structure_bsp_header) && offset >= cache_file_globals.header.tag_data_size &&
		offset <= second_block_start && (dword)part->size <= second_block_start - offset && memory.has_tag(part->bsp_tag_index)) ||
		port_level_tell_why(k_damaged_words);
}

/* Returns true if the game can play the part of the level that was read. Fits its data to the game's tables. The part needs
   its list of clusters, about a room each, and at most 512 of them. With more the console writes past its marks for the
   clusters in every running tick (game_clusters_update) and mixes up its lists of the objects in them.
   No cluster can be left out,
   because the tables of what is seen and heard from where have a row for each. */
bool __fastcall port_level_part_data_fits(s_structure_bsp_reference *part)
{
	s_level_memory const memory = loaded_level_memory();
	s_structure_bsp_tag *structure = (s_structure_bsp_tag *)part->address->bsp_address;

	if (!memory.has(structure, 1, sizeof(*structure)) ||
		!memory.has(structure->clusters, structure->cluster_count, sizeof(*structure->clusters)))
		return port_level_tell_why(k_damaged_words);
	if (structure->cluster_count > k_maximum_clusters)
		return port_level_tell_why(k_too_many_clusters_words);
	structure_fit(&memory, structure);
	if (part->lightmap_tag_index != NONE && (!memory.has_tag(part->lightmap_tag_index) ||
		!memory.has(part->address->lightmap_address, 1, sizeof(s_lightmap_tag_view))))
	{
		port_game_note(k_not_there_note);
		part->lightmap_tag_index = NONE;
	}
	return true;
}
