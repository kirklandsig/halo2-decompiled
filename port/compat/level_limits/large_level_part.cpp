// Tests that a part of a level is played with what the game has room for: 512 portals of 64 points each, 1,024 instances of
// repeated geometry, 64 background sounds and 64 sound environments. A cluster is about a room, and a portal is an opening
// between clusters. A cluster loses what it names beyond the limits. A door that names a missing portal loses all its
// portal references. A part with more than 512 clusters is refused, and so is one that does not go where the level's
// data leaves room for it.

#include "../../../src/maps/map_tags_and_load_progress.cpp"
#include "../../../include/sound/sound_portal_paths.h"
#include "../../../include/maps/structure_cluster_portals.h"
#include "../../../include/maps/structure_geometry.h"
#include "../network_limits/limits.h"
#if GAME_BUILD
#include "../../runtime/level_data.cpp"
#include "../../runtime/level_parts.cpp"
#endif

enum { PART, LIGHT, TAGS };
/* The made-up part has places for one more cluster, portal, instance, sound and point than the game has room for. */
enum { SECTOR = 512, CLUSTERS = 513, PORTALS = 513, INSTANCES = 1025, SOUNDS = 65, POINTS = 65, NUMBERS = 4, DOORS = 3 };

s_tag_instance *g_tag_instances;

static long told, player_told;
extern "C" void __cdecl port_game_note(char const *) { told++; }
extern "C" void __cdecl port_host_player_say(char const *, char const *) { player_told++; }
void async_wait_until_done(bool volatile *, bool) {}

/* A door as the level has it, with an 8-byte placement key and its run of the numbers that name portals. */
struct s_made_door
{
	dword name[2];
	short first;
	short count;
};

struct s_made_part
{
	s_structure_bsp_header header;
	s_structure_bsp_tag structure;
	s_level_cluster clusters[CLUSTERS];
	s_structure_portal portals[PORTALS];
	point3f points[POINTS];
	s_structure_geometry_instance instances[INSTANCES];
	s_loop_path_sound sounds[SOUNDS];
	s_listener_environment_definition environments[SOUNDS];
	short portal_numbers[NUMBERS];
	word instance_numbers[NUMBERS];
	s_machine_portal_references references;
	s_made_door doors[DOORS];
	short door_portals[DOORS];
	s_lightmap_tag_view light;
};

/* The level's memory: its data in the first sector, then room for a part. */
static union
{
	struct
	{
		s_cache_tags_header head;
		s_cache_tag_instance tags[TAGS];
		s_structure_bsp_reference reference;
	};
	struct
	{
		byte data[SECTOR];
		s_made_part part;
	};
	byte bytes[1];
} memory;
static s_made_part file;	/* the part in the level's file */

long __fastcall cache_file_queue_location_read(dword, long size, void *buffer, dword *bytes_read, bool *, long, long)
{
	memcpy(buffer, &file, sizeof(file));
	*bytes_read = size;
	return 0;
}

/* The address that a place in the file's part has in the level's memory. */
template <typename t_place>
static t_place *in_memory(t_place *place)
{
	return (t_place *)((byte *)&memory.part + ((byte *)place - (byte *)&file));
}

/* Loads the part and returns whether the game takes it. */
static bool loads(void)
{
	told = player_told = 0;
	memory.reference.lightmap_tag_index = LIGHT;
	return cache_files_load_structure_bsp(&memory.reference);
}

/* Returns true if the part loads with this number changed and then has the wanted number in its place. The log must have a
   line if the changed and the wanted number differ, and none if they are the same. Puts the old number back. */
static bool loads_with(long &number, long changed, long wanted)
{
	long before = number;

	number = changed;
	bool result = loads() && player_told == 0 && *in_memory(&number) == wanted && (told > 0) == (changed != wanted);
	number = before;
	return result;
}

/* Returns true if the part is refused with this number changed, and the player hears why. */
static bool is_refused_with(long &number, long changed)
{
	long before = number;

	number = changed;
	bool result = !loads() && player_told == 1;
	number = before;
	return result;
}

/* Returns true if the part is refused with a place this many bytes into the memory, and the player hears why. */
static bool is_refused_at(long offset)
{
	s_structure_bsp_header *before = memory.reference.address;

	memory.reference.address = (s_structure_bsp_header *)(memory.bytes + offset);
	bool result = !loads() && player_told == 1;
	memory.reference.address = before;
	return result;
}

/* Makes a level with one part that is full. */
static void make_part(void)
{
	memory.head.instances = memory.tags;
	memory.head.instance_count = TAGS;
	memory.reference.address = &memory.part.header;
	memory.reference.size = sizeof(memory.part);
	memory.reference.bsp_tag_index = PART;
	cache_file_globals.tag_memory = memory.bytes;
	cache_file_globals.tags = &memory.head;
	cache_file_globals.header.tag_data_size = SECTOR;
	cache_file_globals.header.tag_memory_size = sizeof(memory);
	g_tag_instances = (s_tag_instance *)memory.tags;
	file.header.signature = 'sbsp';
	file.header.bsp_address = in_memory(&file.structure);
	file.header.lightmap_address = in_memory(&file.light);
	file.structure.clusters = in_memory(file.clusters);
	file.structure.cluster_count = 512;
	file.structure.portals = in_memory(file.portals);
	file.structure.portal_count = 512;
	file.structure.instances = in_memory(file.instances);
	file.structure.instance_count = 1024;
	file.structure.background_sounds = in_memory(file.sounds);
	file.structure.background_sound_count = 64;
	file.structure.sound_environments = in_memory(file.environments);
	file.structure.sound_environment_count = 64;
	file.structure.portal_references = in_memory(&file.references);
	for (long i = 0; i < PORTALS; i++)
		file.portals[i].vertices = in_memory(file.points);
	file.portals[511].vertex_count = 64;
	file.references.machines = (s_machine_portal_range *)in_memory(file.doors);
	file.references.machine_count = DOORS;
	file.references.portal_indices = in_memory(file.door_portals);
}

/* Tests what a cluster and the doors keep of the portals, instances and sounds that they name. */
static void test_what_is_named(void)
{
	s_level_cluster *cluster = &file.clusters[0];
	s_level_cluster const *loaded = in_memory(cluster);
	s_made_door const *doors = in_memory(file.doors);
	static short const portal_numbers[NUMBERS] = { 3, 512, -1, 511 };
	static word const instance_numbers[NUMBERS] = { 1024, 1023, 7, 30000 };

	memcpy(file.portal_numbers, portal_numbers, sizeof(portal_numbers));
	memcpy(file.instance_numbers, instance_numbers, sizeof(instance_numbers));
	cluster->portal_count = cluster->instance_count = NUMBERS;
	cluster->portal_indices = in_memory(file.portal_numbers);
	cluster->instance_indices = in_memory(file.instance_numbers);
	limit_check(loads() && loaded->portal_count == 2 && loaded->portal_indices[0] == 3 && loaded->portal_indices[1] == 511,
		"a room keeps the openings that are there");
	limit_check(loaded->instance_count == 2 && loaded->instance_indices[0] == 1023 && loaded->instance_indices[1] == 7,
		"and the pieces of repeated geometry");
	cluster->portal_count = cluster->instance_count = 2;
	cluster->sound_index = 64;
	cluster->environment_index = 63;
	limit_check(loads() && loaded->sound_index == NONE && loaded->environment_index == 63, "and the sounds");

	file.door_portals[0] = 511;
	file.door_portals[1] = 512;
	for (long i = 0; i < DOORS; i++)
	{
		file.doors[i].first = (short)(i < 2 ? i : 30000);
		file.doors[i].count = 1;
	}
	limit_check(loads() && doors[0].count == 1 && doors[1].count == 0 && doors[2].count == 0,
		"a door keeps an opening that is there");
}

static void port_test(void)
{
	s_structure_bsp_tag &structure = file.structure;

	make_part();
	limit_check(loads() && !told && !player_told, "a part that fits is loaded, and the log says nothing");
	limit_check(memory.tags[PART].address == &memory.part.structure && memory.tags[LIGHT].address == &memory.part.light,
		"it is there, and so is its light");
	limit_check(loads_with(structure.cluster_count, 512, 512), "512 clusters fit");
	limit_check(loads_with(structure.instance_count, 1024, 1024), "1,024 instances fit");
	limit_check(loads_with(file.portals[511].vertex_count, 64, 64), "a portal of 64 points fits");
	limit_check(loads_with(structure.background_sound_count, 64, 64), "64 background sounds fit");
	limit_check(loads_with(structure.sound_environment_count, 64, 64), "64 sound environments fit");

	limit_check(loads_with(structure.instance_count, 1025, 1024), "of 1,025 instances 1,024 stay, and the log says so");
	limit_check(loads_with(structure.portal_count, 513, 512), "of 513 portals 512 stay");
	limit_check(loads_with(file.portals[511].vertex_count, 65, 64), "of a portal's 65 points 64 stay");
	limit_check(loads_with(structure.background_sound_count, 65, 64), "of 65 background sounds 64 stay");
	limit_check(loads_with(structure.sound_environment_count, 65, 64), "of 65 sound environments 64 stay");
	limit_check(loads_with(structure.instance_count, 0x1000000, 1024), "so it is with many more");
	test_what_is_named();

	structure.portals = NULL;
	limit_check(loads() && told > 0 && memory.part.structure.portal_count == 0, "portals that are not there count as none");
	structure.portals = in_memory(file.portals);
	file.header.lightmap_address = NULL;
	limit_check(loads() && told > 0 && memory.reference.lightmap_tag_index == NONE, "a light that is not there is left out");
	file.header.lightmap_address = in_memory(&file.light);

	limit_check(is_refused_with(structure.cluster_count, 513),
		"one with 513 clusters is not loaded, and the player hears why");
	limit_check(is_refused_with(structure.cluster_count, -1), "nor one with less than none");
	structure.clusters = NULL;
	limit_check(!loads() && player_told == 1, "nor one without a list of them");
	structure.clusters = in_memory(file.clusters);
	limit_check(is_refused_at(0) && is_refused_at(SECTOR - 16), "one that would lie over the level's data is not loaded");
	limit_check(is_refused_at(sizeof(memory)) && is_refused_at(-SECTOR), "nor is one outside of the level's memory");
	limit_check(is_refused_with(memory.reference.size, sizeof(file) + SECTOR), "nor one that is larger than its room");
	limit_check(is_refused_with(memory.reference.bsp_tag_index, TAGS), "nor one that the level's list does not have");
	limit_check(loads() && !player_told, "after all that a part that fits is loaded");
}
