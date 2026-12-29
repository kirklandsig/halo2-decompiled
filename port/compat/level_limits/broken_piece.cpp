// Test which breakable surface, such as a pane of glass, a hit breaks. The game keeps a bit for each surface, set while
// the surface is whole. A hit clears the bit, and a hit past the end of the table changes nothing.
// The level has 256 bits of its own and eight for each of 1,024 pieces. A surface that cannot
// break has number 255. On a piece, that number selects the last bit of the piece 31 places
// farther along. The game still clears that bit if it exists. A blast gets its numbers from
// the level's own list, which can contain any number.
// @with src/network/simulation/breakable_surface_groups.cpp

#include "../../../src/weapons/breakable_surface_destruction.cpp"
#include "../network_limits/limits.h"

enum { HIT = 0, GLASS = 1, PIECES = k_structure_instance_limit,
	PER_PIECE = s_breakable_surface_slot_tables::k_instance_breakable_surface_limit, UNBREAKABLE = 255,
	LAST_ON_PIECE = PER_PIECE - 1, SURFACES = UNBREAKABLE + 1, LAST_PART = k_breakable_structure_count - 1 };

s_structure_bsp_tag *g_loaded_level_section;
s_tag_instance *g_tag_instances;
s_random_globals *g_random_seeds;
s_breakable_surface_state *g_breakable_surface_state;
short g_scenario_loaded_structure;

static long effects;
static s_global_material glass;
s_global_material *__fastcall global_material_get_by_index(c_surface_material_index) { return &glass; }
real __fastcall damage_get_armor_multiplier(long, long, long, long) { return 1.0f; }
real __fastcall random_real_between(dword *, char const *, long, real, real) { return 100.0f; }
real __fastcall random_draw_fraction(dword *) { return 0.5f; }
void __stdcall breakable_surface_play_effects(long, long, s_surface_shatter_event const *, long) { effects++; }
void __cdecl physlib_set_tree_agent_reuse(s_physlib_tree_reuse_flag) {}
void __fastcall physlib_wake_objects_in_bounds(real const *) {}
void __fastcall simulation_event_send_surface_damage(long, long, long, s_damage_event const *) {}
void __fastcall breakable_surface_mark_changed(long, long) {}

/* The bits of all surfaces, and around them what else the game keeps. */
static struct { byte guard_before[64]; s_breakable_surface_state state; byte guard_after[64]; } memory;

enum { BITS_PER_BYTE = 8, NOTHING = -1, MULTIPLE_OR_OUTSIDE_ROW = -2 };

/* Hit a surface of a piece, or of the level itself if piece is NONE, while structure number part is loaded.
   Return the index of the cleared bit in its row, the bits that this structure has for its pieces or for itself.
   Return NOTHING if no bit changed, or MULTIPLE_OR_OUTSIDE_ROW if several changed or one was outside the row. */
static long broken_by(long part, long piece, long surface)
{
	byte const *row = piece == NONE ? memory.state.structure_bits[part] : memory.state.instance_bits[part];
	long const first = (row - (byte const *)&memory) * BITS_PER_BYTE;
	long const count = (piece == NONE ? (long)sizeof(memory.state.structure_bits[0]) : PIECES) * BITS_PER_BYTE;
	long found = NOTHING;
	static s_surface_shatter_event hit;

	memset(&memory, k_all_surfaces_intact, sizeof(memory));
	g_scenario_loaded_structure = (short)part;
	hit.definition_index = HIT;
	hit.scale = 1.0f;
	breakable_surface_try_shatter(piece, surface, (s_damage_event *)&hit, surface);
	for (long i = 0; i < (long)sizeof(memory) * BITS_PER_BYTE; i++)
	{
		if (!(((byte const *)&memory)[i / BITS_PER_BYTE] >> i % BITS_PER_BYTE & 1))
			found = found == NOTHING && i >= first && i < first + count ? i - first : MULTIPLE_OR_OUTSIDE_ROW;
	}
	return found;
}

static void port_test(void)
{
	static s_structure_bsp_tag level;
	static s_structure_instance_definition piece;
	static s_structure_geometry_instance pieces[PIECES];
	static s_collision_bsp_surface_view surfaces[SURFACES];
	static s_tag_instance tags[2];
	static s_random_globals seeds;

	tags[HIT].bytes = memory_before_a_wall(sizeof(s_surface_hit_tag_view));
	tags[GLASS].bytes = memory_before_a_wall(sizeof(s_breakable_surface_tag));
	((s_breakable_surface_tag *)tags[GLASS].bytes)->maximum_vitality = 1.0f;
	glass.breakable_surface_tag_index = GLASS;
	piece.bsp.surfaces = surfaces;
	level.instance_definitions = &piece;
	level.instances = pieces;
	level.bsp = &piece.bsp;
	level.collision_materials = (s_collision_material_entry *)memory_before_a_wall(sizeof(s_collision_material_entry));
	g_loaded_level_section = &level;
	g_tag_instances = tags;
	g_random_seeds = &seeds;
	g_breakable_surface_state = &memory.state;

	limit_check(broken_by(0, 3, 0) == 3 * PER_PIECE && broken_by(0, 3, LAST_ON_PIECE) == 3 * PER_PIECE + LAST_ON_PIECE,
		"a surface of a piece breaks");
	limit_check(broken_by(LAST_PART, PIECES - 1, LAST_ON_PIECE) == PIECES * PER_PIECE - 1,
		"so does the last one of the last piece");
	enum { PREVIOUS_HITS = 2 + 1 };  /* Two hits on piece 3 and one on the last piece. */
	limit_check(broken_by(0, 3, UNBREAKABLE) == 3 * PER_PIECE + UNBREAKABLE && effects == PREVIOUS_HITS + 1,
		"a hit on one that cannot break goes on as it always did");
	limit_check(broken_by(0, NONE, 0) == 0 && broken_by(LAST_PART, NONE, SURFACES - 1) == SURFACES - 1,
		"a surface of the level itself breaks");
	limit_check(broken_by(LAST_PART, PIECES - 1, UNBREAKABLE) == NOTHING,
		"a hit on an unbreakable surface of the last piece changes no bits");
	limit_check(broken_by(LAST_PART, NONE, SURFACES) == NOTHING, "a hit past the last level surface changes no bits");
	limit_check(broken_by(0, 0, NONE) == NOTHING && broken_by(0, NONE, NONE) == NOTHING,
		"a surface without a number takes no other's bit");
	limit_check(broken_by(0, 2, -2) == NOTHING && broken_by(0, NONE, -2) == NOTHING, "nor does one with a negative number");
	limit_check(broken_by(0, PIECES, -PER_PIECE) == NOTHING, "a piece past the last is not looked at");
	limit_check(breakable_surface_is_intact(PIECES - 1, UNBREAKABLE) != 0, "what has no bit is whole");
}
