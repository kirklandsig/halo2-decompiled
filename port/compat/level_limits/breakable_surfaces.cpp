// The surfaces of a level that can break, such as panes of glass. The structure can have 256 of them, each piece that
// stands in it 8, and a network game keeps 256 of all of them in step.

#include "../../../src/breakable_surface_groups.cpp"
#include "../network_limits/limits.h"

enum { SLOTS = 256, PIECES = 120, SHATTERS = k_collision_surface_breakable_flag };

s_structure_bsp_tag *g_loaded_level_section;
s_current_game *g_current_game;
byte *g_breakable_surface_state;
short g_scenario_loaded_structure;

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }

/* The groups that the game asked an entity for. None can be made here, as when a network game has too many. */
static long groups;
void __fastcall breakable_surface_group_create_entity(long group) { groups = group + 1 > groups ? group + 1 : groups; }
void __fastcall simulation_entity_delete(long, long) {}

static s_structure_bsp_tag level;
static s_level_cluster cluster;
static s_bsp3d structure;
static s_collision_bsp_surface_view panes[SLOTS + 1], piece_panes[256];
static s_structure_instance_definition piece;
static s_structure_geometry_instance pieces[PIECES];
static short piece_numbers[PIECES];

/* Gives slots to the surfaces of a level with so many in the structure, and so many in each of its pieces. */
static long slots_of(long in_structure, long piece_count, long in_piece)
{
	structure.surface_count = in_structure;
	cluster.instance_count = piece_count;
	piece.bsp.surface_count = in_piece;
	groups = told = 0;
	breakable_surface_clear_mappings();
	breakable_surface_forget_groups();
	breakable_surface_build_groups();
	return g_breakable_surface_slot_tables.assigned_entry_count;
}

static void port_test(void)
{
	static s_current_game game;

	for (long i = 0; i <= SLOTS; i++)
	{
		panes[i].flags = SHATTERS;
		panes[i].breakable_index = (byte)i;
	}
	for (long i = 0; i < 256; i++)
	{
		piece_panes[i].flags = SHATTERS;
		piece_panes[i].breakable_index = (byte)i;
	}
	for (long i = 0; i < PIECES; i++)
		piece_numbers[i] = (short)i;
	structure.surfaces = panes;
	piece.bsp.surfaces = piece_panes;
	cluster.instance_indices = (word *)piece_numbers;
	level.clusters = &cluster;
	level.cluster_count = 1;
	level.instance_definitions = &piece;
	level.instances = pieces;
	level.instance_count = PIECES;
	g_loaded_level_section = &level;
	g_structure_collision_bsp = (s_collision_surface_list *)&structure;
	g_current_game = &game;

	limit_check(slots_of(38, 5, 8) == 38 + 5 * 8 && groups == 3, "each surface gets a slot");
	limit_check(slots_of(SLOTS, 0, 0) == SLOTS && groups == 8 && told == 0, "256 of them");
	g_breakable_surface_slot_tables.slot_identifiers[1] = 0;
	limit_check(breakable_surface_get_group_entity(40, NONE) == 0 && breakable_surface_get_group_entity(40 - SLOTS, 0) == NONE,
		"a surface with a negative number is not taken for one of the level itself");
	limit_check(slots_of(2, 3, 9) == 2 + 3 * 8 && told > 0, "the ninth surface of a piece gets none, and the limit is told");
	limit_check(breakable_surface_get_group_entity(255, k_structure_instance_limit + 5000) == NONE,
		"a piece that the tables do not have is in no group");
	limit_check(slots_of(SLOTS, PIECES, 8) == SLOTS && told > 0 && groups == 8,
		"with more than 256 the first of them get the slots");
}
