// A hit on a surface of a piece that stands in a level. There are bits for 1,024 pieces, eight for each. A surface that
// cannot break has the number 255, which is a bit of the 31st piece behind it, and behind the last piece there is none.
// @with src/breakable_surface_groups.cpp

#include "../../../src/breakable_surface_destruction.cpp"
#include "../network_limits/limits.h"

enum { HIT = 0, GLASS = 1, PIECES = k_structure_instance_limit, UNBREAKABLE = 255,
	SURFACES = UNBREAKABLE + 1, LAST_PART = k_breakable_structure_count - 1 };

s_structure_bsp_tag *g_loaded_level_section;
s_tag_instance *g_tag_instances;
s_random_globals *g_random_seeds;
byte *g_breakable_surface_state;
short g_scenario_loaded_structure;

static long effects;
static s_global_material glass;
s_global_material *__fastcall global_material_get_by_index(c_surface_material_index) { return &glass; }
real __fastcall damage_get_armor_multiplier(long, long, long, long) { return 1.0f; }
real __fastcall random_real_between(dword *, char const *, long, real, real) { return 100.0f; }
real __fastcall random_draw_fraction(dword *) { return 0.5f; }
void __stdcall breakable_surface_play_effects(long, long, s_surface_shatter_event const *, long) { effects++; }
void __cdecl havok_set_tree_agent_reuse(s_havok_tree_reuse_flag) {}
void __fastcall havok_wake_objects_in_bounds(real const *) {}
void __fastcall simulation_event_send_surface_damage(long, long, long, s_damage_event const *) {}
void __fastcall breakable_surface_mark_changed(long, long) {}

/* The bits of all pieces, and behind them what else the game keeps. */
static struct { s_breakable_surface_state state; byte behind[64]; } memory;

/* Hits a surface of a piece. Returns the piece whose bit is taken away, NONE for none, and PIECES when the one that is
   changed lies behind them all. */
static long broken_by(long part, long piece, long surface)
{
	static s_surface_shatter_event hit;

	memset(&memory, 0xff, sizeof(memory));
	g_scenario_loaded_structure = (short)part;
	hit.definition_index = HIT;
	hit.scale = 1.0f;
	breakable_surface_try_shatter(piece, surface, (s_damage_event *)&hit, surface);
	for (long i = 0; i < (long)sizeof(memory.behind); i++)
	{
		if (memory.behind[i] != 0xff)
			return PIECES;
	}
	for (long i = 0; i < PIECES; i++)
	{
		if (memory.state.instance_bits[part][i] != 0xff)
			return i;
	}
	return NONE;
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
	level.collision_materials = (s_collision_material_entry *)memory_before_a_wall(sizeof(s_collision_material_entry));
	g_loaded_level_section = &level;
	g_tag_instances = tags;
	g_random_seeds = &seeds;
	g_breakable_surface_state = (byte *)&memory.state;

	limit_check(broken_by(0, 3, 0) == 3 && broken_by(0, 3, 7) == 3, "a surface of a piece breaks");
	limit_check(broken_by(LAST_PART, PIECES - 1, 7) == PIECES - 1, "so does the last one of the last piece");
	limit_check(broken_by(0, 3, UNBREAKABLE) == 3 + 31 && effects == 4,
		"a hit on one that cannot break goes on as it always did");
	limit_check(broken_by(LAST_PART, PIECES - 1, UNBREAKABLE) == NONE, "behind the last piece nothing is changed");
	limit_check(breakable_surface_is_intact(PIECES - 1, UNBREAKABLE) != 0, "what has no bit is whole");
}
