// Tests that the game plays effects for a surface that breaks on the host only when the message matches the map.
// The message gives the instance, the breakable index and the collision surface index.
// The game needs the right surface because it follows that surface's edges.

#include "../../../src/network/simulation/simulation_damage_events_apply.cpp"
#include "../../../src/network/simulation/breakable_surface_groups.cpp"
#include "limits.h"

enum { SURFACES = 3, BREAKABLE_INDEX = 4 };

s_structure_bsp_tag *g_loaded_level_section;
s_breakable_surface_state *g_breakable_surface_state;
short g_scenario_loaded_structure;

static long shown;
void __stdcall breakable_surface_play_effects(long, long, s_surface_shatter_event const *, long) { shown++; }
/* The game only asks whether the damage has a tag, so any address will do. */
void *cache_tag_get_in_group(long, long) { return &shown; }

static s_bsp3d structure_collision;
static s_structure_bsp_tag level;
static s_breakable_surface_state state;

/* Returns how many times the game plays the effects for a hit on this surface. instance is a placed copy of
   geometry, or NONE for the structure itself. collision_surface_index is the surface's place in that geometry.
   breakable_index is the number that the map gives the surface among those that can break. */
static long shows(long instance, long breakable_index, long collision_surface_index)
{
	static c_breakable_surface_damage_event_definition definition;
	s_surface_damage_event_data event;

	memset(&event, 0, sizeof(event));
	event.instance_index = instance;
	event.breakable_index = breakable_index;
	event.collision_surface_index = collision_surface_index;
	shown = 0;
	definition.apply(0, NULL, sizeof(event), &event);
	return shown;
}

static void port_test(void)
{
	structure_collision.surface_count = SURFACES;
	structure_collision.surfaces = (s_collision_bsp_surface_view *)
		memory_before_a_wall(SURFACES * sizeof(*structure_collision.surfaces));
	structure_collision.surfaces[1].flags = k_surface_breakable_flag;
	structure_collision.surfaces[1].breakable_index = BREAKABLE_INDEX;
	g_structure_collision_bsp = &structure_collision;
	g_loaded_level_section = &level;
	g_breakable_surface_state = &state;
	g_breakable_surface_state->breaking_enabled = 1;               /* the map's surfaces can break */
	limit_check(shows(NONE, BREAKABLE_INDEX, 1) == 1, "the effects of a surface that can break are shown");
	limit_check(shows(NONE, BREAKABLE_INDEX, SURFACES) == 0, "a surface past the last is left out");
	limit_check(shows(NONE, BREAKABLE_INDEX, NONE) == 0, "so is one without a number");
	limit_check(shows(0, BREAKABLE_INDEX, 1) == 0, "and one in an instance that the map does not have");
	limit_check(shows(NONE, BREAKABLE_INDEX + 1, 1) == 0, "and one with another breakable number");
}
