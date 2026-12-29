/* A made-up level for the tests of what the port asks of one: the start of its file and its data, with one model, one
   vehicle, one beam of light, one sky, one character and one weapon. The game reads the data into its memory above 2 GB,
   so the addresses in it are those that it gets there. A test changes a number in made_data or made_start, lets the game
   load the level and looks at what the game has then (in_the_game).
   Include it after src/maps/map_tags_and_load_progress.cpp. */

#include "../../../include/effects/light_beams.h"
#include "../../../include/objects/model_tag.h"
#include "../../../include/rendering/render_model_tag.h"
#include "../../../include/maps/structure_geometry.h"
#include "../../../include/animation/animation_graph_lookups.h"
#include "../../../include/vehicles/vehicle_tag_definition.h"
#include "../../../include/vehicles/vehicle_ground_forces.h"
#include "../../../include/ai/character_tag_accessors.h"
#include "../../../include/rendering/render_lights_shadows_sky.h"
#include "../../../include/weapons/weapon_definition.h"
#include "../network_limits/limits.h"
#if GAME_BUILD
#include "../../runtime/level_data.cpp"
#include "../../runtime/level_parts.cpp"
#endif

enum
{
	SCENARIO_TAG, GLOBALS_TAG, MODEL_TAG, DRAWN_TAG, GRAPH_TAG, VEHICLE_TAG, BEAM_TAG, SKY_TAG, CHARACTER_TAG, WEAPON_TAG,
	MADE_TAGS
};
/* How many of each a test can ask for. Each exceeds the corresponding limit.
   The limit on blends applies only to models that store bones and blends in one table. */
enum { MADE_BONES = 300, MADE_PARTS = 24, MADE_POINTS = 24, MADE_SPRITES = 300, MADE_BLENDS = 300 };
/* How many the game has room for. */
enum { MOST_BONES = k_animation_node_limit, MOST_SPRITES = 256 };
enum { LEVEL_ADDRESS = 0x10000000, LEVEL_ROOM = 0x40000, SECTOR = 512, DATA_IN_FILE = 0x800 };
/* Index of the first-person arms model in the player representation stored in arms. */
enum { ARMS_MODEL = 1 };

struct s_made_data
{
	s_cache_tags_header head;
	s_cache_tag_instance tags[MADE_TAGS];
	dword scenario[sizeof(s_loaded_scenario) / sizeof(dword)];
	dword globals[sizeof(s_tag_header_globals) / sizeof(dword)];
	s_model_tag_view model;
	s_model_region_mapping parts[MADE_PARTS];
	s_model_permutation_mapping looks[1];
	s_model_node_name_view bone_names[MADE_BONES];
	s_render_model_tag_view drawn;
	s_render_model_region_sections drawn_parts[MADE_PARTS];
	s_render_model_permutation_sections drawn_looks[1];
	s_model_section_record pieces[1];
	s_render_model_node bones[MADE_BONES];
	s_render_model_marker_group marker_groups[1];
	s_render_model_marker markers[1];
	s_model_blend_list blends[1];
	s_render_model_node_blend blend_weights[MADE_BLENDS];
	s_graph_tag graph;
	s_graph_node graph_bones[MADE_BONES];
	dword vehicle[sizeof(s_vehicle_tag_definition) / sizeof(dword)];
	dword hover_points[MADE_POINTS * sizeof(s_hover_point_definition) / sizeof(dword)];
	dword wheels[MADE_POINTS * sizeof(s_friction_point_definition) / sizeof(dword)];
	s_light_beam_definition_view beam;
	s_light_beam_group strips[1];
	s_sky_model_view sky;
	s_character_definition character;
	s_actor_creation_definition character_settings;
	s_weapon_definition weapon;
	s_weapon_player_animation weapon_in_hand[1];
	long arms[0xbc / sizeof(long)];	/* One player representation takes 0xbc bytes. */
};

static s_made_data made_data;
static s_cache_header made_start;
static byte *made_memory;	/* where the game reads the data to */
static long told, player_told;

s_tag_instance *g_tag_instances;
s_cache_file_table g_cache_file_table;
s_physical_memory_globals g_physical_memory_stages;
s_global_preferences_globals global_preferences_globals;
s_loaded_scenario *g_scenario;
s_tag_header_globals *g_globals_tag;
long g_loaded_scenario_datum;

extern "C" void __cdecl port_game_note(char const *) { told++; }
extern "C" void __cdecl port_host_player_say(char const *, char const *) { player_told++; }
extern "C" void __stdcall XPhysicalProtect(void *, DWORD, DWORD) {}
extern "C" void __stdcall GetSystemTimeAsFileTime(FILETIME *) {}
bool __stdcall version_is_compatible(char const *) { return true; }
long __fastcall cache_file_get_maximum_size(long) { return k_maximum_campaign_shared_map_size; }
long __fastcall cache_file_find(char const *) { return 0; }
void __fastcall cache_files_wait_for_reads(void) {}
void async_wait_until_done(bool volatile *, bool) {}

/* Read the made-up file, returning zeros past the end of its data. */
long __fastcall cache_file_queue_location_read(dword offset, long size, void *buffer, dword *bytes_read, bool *, long, long)
{
	for (long i = 0; i < size; i++)
	{
		dword at = offset - DATA_IN_FILE + i;
		((byte *)buffer)[i] = at < sizeof(made_data) ? ((byte *)&made_data)[at] : 0;
	}
	*bytes_read = size;
	return 0;
}

/* The address that a place of made_data has in the game's memory. */
template <typename t_place>
static t_place *in_the_game(t_place *place)
{
	return (t_place *)(made_memory + ((byte *)place - (byte *)&made_data));
}

static void make_tag(long slot, long group, void *data)
{
	made_data.tags[slot].group_tag = group;
	made_data.tags[slot].datum_index = slot;
	made_data.tags[slot].address = in_the_game((byte *)data);
}

/* Gives the model that is drawn, its object and its animations this many bones, each the child of the one before. */
static void make_bones(long count)
{
	made_data.model.node_count = made_data.drawn.node_count = made_data.graph.node_count = count;
	for (long i = 0; i < count; i++)
	{
		short child = (short)(i + 1 < count ? i + 1 : NONE);

		made_data.bone_names[i].parent_node_index = (short)(i - 1);
		made_data.bones[i].parent_node_index = made_data.graph_bones[i].parent_index = (short)(i - 1);
		made_data.bones[i].first_child_node_index = made_data.graph_bones[i].first_child_index = child;
		made_data.bones[i].next_sibling_node_index = made_data.graph_bones[i].next_sibling_index = NONE;
	}
}

static s_vehicle_physics_definition *vehicle_physics(void *vehicle)
{
	return &((s_vehicle_tag_definition *)vehicle)->physics;
}

/* Makes a level that fits and is full: it has as many bones and parts in its model, points and wheels on its vehicle
   and sprites in its beam of light as the game has room for. The first part has one look, which shows one piece. */
static void make_level(void)
{
	/* One sector more than the level asks for: the game reads whole ones and can go that far past the end. */
	if (!made_memory)
		made_memory = (byte *)limit_memory_at(LEVEL_ADDRESS | k_physical_address_flag, LEVEL_ROOM + SECTOR);
	limit_check(made_memory != 0, "the level has its memory");
	memset(&made_data, 0, sizeof(made_data));
	memset(&made_start, 0, sizeof(made_start));
	made_start.header_signature = 'head';
	made_start.footer_signature = 'foot';
	made_start.version = k_cache_header_version;
	made_start.tag_data_offset = DATA_IN_FILE;
	made_start.tag_data_size = sizeof(made_data);
	made_start.tag_memory_size = LEVEL_ROOM;
	made_data.head.signature = 'tags';
	made_data.head.instances = in_the_game(made_data.tags);
	made_data.head.instance_count = MADE_TAGS;
	made_data.head.scenario_index = SCENARIO_TAG;
	made_data.head.globals_index = GLOBALS_TAG;
	make_tag(SCENARIO_TAG, 'scnr', made_data.scenario);
	make_tag(GLOBALS_TAG, 'matg', made_data.globals);
	make_tag(MODEL_TAG, 'hlmt', &made_data.model);
	make_tag(DRAWN_TAG, 'mode', &made_data.drawn);
	make_tag(GRAPH_TAG, 'jmad', &made_data.graph);
	make_tag(VEHICLE_TAG, 'vehi', made_data.vehicle);
	make_tag(BEAM_TAG, 'MGS2', &made_data.beam);
	make_tag(SKY_TAG, 'sky ', &made_data.sky);
	make_tag(CHARACTER_TAG, 'char', &made_data.character);
	make_tag(WEAPON_TAG, 'weap', &made_data.weapon);
	made_data.model.render_model_index = DRAWN_TAG;
	made_data.model.animation_graph_index = GRAPH_TAG;
	made_data.model.region_count = made_data.drawn.region_count = k_model_region_limit;
	made_data.model.region_mappings = in_the_game(made_data.parts);
	made_data.model.nodes = in_the_game(made_data.bone_names);
	made_data.parts[0].permutation_count = made_data.drawn_parts[0].permutation_count = 1;
	made_data.parts[0].permutations = in_the_game(made_data.looks);
	made_data.drawn.regions = in_the_game(made_data.drawn_parts);
	made_data.drawn_parts[0].permutations = in_the_game(made_data.drawn_looks);
	made_data.drawn.section_count = 1;
	made_data.drawn.sections = in_the_game(made_data.pieces);
	made_data.drawn.nodes = in_the_game(made_data.bones);
	made_data.drawn.blend_groups = in_the_game(made_data.blends);
	made_data.blends[0].blends = in_the_game(made_data.blend_weights);
	made_data.graph.nodes = in_the_game(made_data.graph_bones);
	make_bones(MOST_BONES);
	made_data.sky.render_model_index = NONE;
	made_data.character.general_settings.count = 1;
	made_data.character.general_settings.address = (byte *)in_the_game(&made_data.character_settings);
	vehicle_physics(made_data.vehicle)->hover_point_count = k_vehicle_hover_point_capacity;
	vehicle_physics(made_data.vehicle)->hover_points = (s_hover_point_definition *)in_the_game(made_data.hover_points);
	vehicle_physics(made_data.vehicle)->contact_count = k_vehicle_contact_capacity;
	vehicle_physics(made_data.vehicle)->friction_points = (s_friction_point_definition *)in_the_game(made_data.wheels);
	made_data.beam.groups.count = 1;
	made_data.beam.groups.address = in_the_game(made_data.strips);
	made_data.strips[0].point_count = MOST_SPRITES;
}

/* Lets the game load the level and returns whether it does. */
static bool loads(void)
{
	told = player_told = 0;
	g_physical_memory_stages.heap_depth = 0;
	g_physical_memory_stages.stage_bottoms[0] = LEVEL_ADDRESS;
	g_physical_memory_stages.stage_tops[0] = LEVEL_ADDRESS + LEVEL_ROOM;
	memcpy(g_cache_file_table.files[0].header, &made_start, sizeof(made_start));
	return cache_files_load_map("level");
}

/* Returns true if the load fails, the game tells the player once, the tag memory pointer is null
   and the current file and loaded scenario indices are NONE. */
static bool is_refused(void)
{
	bool is_loaded = loads();

	return !is_loaded && player_told == 1 && !cache_file_globals.tag_memory && g_cache_file_table.current == NONE &&
		g_loaded_scenario_datum == NONE;
}

/* Returns true if the game refuses the level with this number changed. Puts the old number back. */
template <typename t_number>
static bool is_refused_with(t_number &place, dword number)
{
	t_number before = place;

	place = (t_number)number;
	bool result = is_refused();
	place = before;
	return result;
}

/* Returns true if the game loads the level with this number changed, says in the log that it had to mend something and has
   the wanted number in the place of the changed one. Puts the old number back. */
template <typename t_number>
static bool is_mended_with(t_number &place, dword number, long wanted)
{
	t_number before = place;

	place = (t_number)number;
	bool result = loads() && told > 0 && player_told == 0 && *in_the_game(&place) == (t_number)wanted;
	place = before;
	return result;
}
