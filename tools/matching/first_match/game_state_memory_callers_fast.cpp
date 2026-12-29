/* A caller compiled for speed (0x1edbc0), into which game_state_reserve_block goes inline, and the entry point of the
   program. */

#include "game_state_memory.h"

static void *g_physlib_scenery_map;

void physlib_scenery_map_allocate(void)
{
	if (!g_physlib_scenery_map)
	{
		g_physlib_scenery_map = game_state_reserve_block("unknown", "unknown", 8000);
	}
}

void hud_state_allocate(void);
void first_person_weapons_allocate(void);

/* called through pointers, so the linker keeps them out of line */
void (*volatile g_initializers[])(void) =
{
	physlib_scenery_map_allocate,
	hud_state_allocate,
	first_person_weapons_allocate,
};

extern "C" int entry(void)
{
	for (long i = 0; i < sizeof(g_initializers) / sizeof(g_initializers[0]); i++)
	{
		g_initializers[i]();
	}
	return 0;
}
