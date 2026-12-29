// Tests how many breakable surfaces, such as panes of glass, get a network slot. The structure can have 256
// breakable surfaces and each piece in it can have 8. The network table has 256 slots in groups of 32.
// Once the last group gets an identifier, usually at surface 225, the game skips the remaining surfaces.
// This test leaves the groups without identifiers while it builds them.

#include "../../../src/network/simulation/breakable_surface_groups.cpp"
#include "../network_limits/limits.h"

enum
{
	SLOTS = s_breakable_surface_slot_tables::k_surface_slot_count,
	ALL_GROUPS = s_breakable_surface_slot_tables::k_surface_group_count,
	PER_PIECE = s_breakable_surface_slot_tables::k_instance_breakable_surface_limit,
	PIECES = 120
};

s_structure_bsp_tag *g_loaded_level_section;
s_current_game *g_current_game;
s_breakable_surface_state *g_breakable_surface_state;
short g_scenario_loaded_structure;

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }

/* Track the highest group requested even when the network game has no room for another entity. */
static long highest_group_plus_one;
void __fastcall breakable_surface_group_create_entity(long group)
{
	if (group + 1 > highest_group_plus_one)
		highest_group_plus_one = group + 1;
}
void __fastcall simulation_entity_delete(long, long) {}

static s_structure_bsp_tag level;
static s_level_cluster cluster;
static s_bsp3d structure;
static s_collision_bsp_surface_view panes[SLOTS + 1], piece_panes[SLOTS];
static s_structure_instance_definition piece;
static s_structure_geometry_instance pieces[PIECES];
static short piece_numbers[PIECES];

/* Return the number of network slots the game assigns. The structure has in_structure
   breakable surfaces. Each of its piece_count pieces has in_piece breakable surfaces. */
static long slots_of(long in_structure, long piece_count, long in_piece)
{
	structure.surface_count = in_structure;
	cluster.instance_count = piece_count;
	piece.bsp.surface_count = in_piece;
	highest_group_plus_one = told = 0;
	breakable_surface_clear_mappings();
	breakable_surface_forget_groups();
	breakable_surface_build_groups();
	return g_breakable_surface_slot_tables.assigned_slot_count;
}

/* Mark each pane as breakable and store the low byte of its index. */
static void fill_panes(s_collision_bsp_surface_view *surfaces, long count)
{
	for (long i = 0; i < count; i++)
	{
		surfaces[i].flags = k_surface_breakable_flag;
		surfaces[i].breakable_index = (byte)i;
	}
}

static void port_test(void)
{
	static s_current_game game;

	fill_panes(panes, NUMBEROF(panes));
	fill_panes(piece_panes, NUMBEROF(piece_panes));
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
	g_structure_collision_bsp = &structure;
	g_current_game = &game;

	limit_check(slots_of(38, 5, PER_PIECE) == 38 + 5 * PER_PIECE && highest_group_plus_one == 3,
		"each surface gets a slot");
	limit_check(slots_of(SLOTS, 0, 0) == SLOTS && highest_group_plus_one == ALL_GROUPS && told == 0, "256 of them");
	/* Surface 40 is in the second group of 32. The table of the pieces lies right behind the 256 entries of the
	   structure, so number 40 - SLOTS of the first piece would read the entry of surface 40. */
	g_breakable_surface_slot_tables.group_identifiers[1] = 0;
	limit_check(breakable_surface_get_group_entity(40, NONE) == 0 && breakable_surface_get_group_entity(40 - SLOTS, 0) == NONE,
		"a surface with a negative number is not taken for one of the level itself");
	limit_check(slots_of(2, 3, PER_PIECE + 1) == 2 + 3 * PER_PIECE && told > 0,
		"the ninth surface of a piece gets none, and the limit is told");
	limit_check(breakable_surface_get_group_entity(SLOTS - 1, k_structure_instance_limit + 5000) == NONE,
		"a piece that the tables do not have is in no group");
	limit_check(slots_of(SLOTS, PIECES, PER_PIECE) == SLOTS && told > 0 && highest_group_plus_one == ALL_GROUPS,
		"with more than 256 the first of them get the slots");
}
