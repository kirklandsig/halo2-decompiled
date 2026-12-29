// Tests that pathfinding lists scenery before machines and leaves negative slots untouched.
// When a slot number turns negative as a signed short, the port stops collecting objects of that kind.

#include "../../../src/ai/movement/pathfinding_object_owners.cpp"
#include "../network_limits/limits.h"

enum { ROOM = 8, NEGATIVE_SLOTS = 0x8000, SCENERY = 11, MACHINE = 22 };

s_structure_bsp_tag *g_loaded_level_section;

/* One piece of scenery and one machine stand in the level. */
static byte bodies[2][sizeof(s_object_common_datum)];
static long scenery_number, machine_number, asked;

void object_iterator_new(s_object_table_cursor *iterator, dword types, byte)
{
	iterator->object_index = types == k_object_scenery_flag ? SCENERY : MACHINE;
	asked = 0;
}

s_object *object_advance_walk(s_object_table_cursor *iterator)
{
	return asked++ ? NULL : (s_object *)bodies[iterator->object_index == MACHINE];
}

void *__stdcall scenario_find_placed_object(s_placement_identifier const *identifier, long *number)
{
	*number = (byte const *)identifier < bodies[1] ? scenery_number : machine_number;
	return bodies;
}

static long *objects;

/* Returns true if each object occupies its expected slot and all other slots are empty. NONE omits an object. */
static bool places(long scenery, long machine)
{
	for (long i = 0; i < ROOM; i++)
	{
		long expected = NONE;
		if (i == scenery)
			expected = SCENERY;
		else if (i == machine)
			expected = MACHINE;
		if (objects[i] != expected)
			return false;
	}
	return true;
}

static void port_test(void)
{
	static s_structure_bsp_tag level;
	static s_path_object_counts counts;
	long *before = (long *)memory_before_a_wall((ROOM + NEGATIVE_SLOTS) * sizeof(long));

	g_loaded_level_section = &level;
	objects = before + NEGATIVE_SLOTS;
	counts.scenery_count = 3;
	counts.machine_count = 2;
	scenery_number = 2;
	machine_number = 1;
	limit_check(path_collect_placed_objects(&counts, objects, ROOM) == 5 && places(2, 4), "the machines come after the scenery");
	scenery_number = ROOM;
	limit_check(path_collect_placed_objects(&counts, objects, ROOM) == 5 && places(NONE, 4), "one without room is left out");
	scenery_number = 40000;
	path_collect_placed_objects(&counts, objects, ROOM);
	limit_check(places(NONE, 4) && objects[(short)40000] == 0, "so is scenery with the number 40,000");
	counts.scenery_count = 40000;
	path_collect_placed_objects(&counts, objects, ROOM);
	limit_check(places(NONE, NONE) && objects[(short)40001] == 0, "a machine after 40,000 scenery entries is left out");
}
