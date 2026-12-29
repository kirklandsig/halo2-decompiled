// Tests how a level's scripts create object lists from names and objects.
// The game reuses lists that no variable holds. When variables hold all 48 lists, creation returns NONE.
// @with src/scripts/object_list_creation.cpp src/scripts/object_list_storage.cpp src/base/record_pool.cpp src/base/reference_lists.cpp

#include "../../../src/scripts/hs_cast_table.cpp"
#include "../../../include/scripts/object_list_storage.h"
#include "lists_of_objects.h"

enum { NAMED = 7, PRESENT_NAME = 3, MISSING_NAME = 4 };

s_record_pool *g_object_list_headers;
long *g_object_indices_by_name;

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }

static void port_test(void)
{
	script_value name;

	make_list_pools();
	g_object_indices_by_name = (long *)memory_before_a_wall(k_scenario_object_name_count * sizeof(long));
	g_object_indices_by_name[PRESENT_NAME] = NAMED;
	g_object_indices_by_name[MISSING_NAME] = NONE;

	name.long_integer = PRESENT_NAME;
	long list = hs_cast_name_to_list(name);
	limit_check(list != NONE && list_at(list)->count == 1, "a name gives a list with its object");
	name.long_integer = MISSING_NAME;
	limit_check(hs_cast_name_to_list(name) == NONE, "a name without an object gives none");
	name.long_integer = PRESENT_NAME;
	for (long i = 0; i < 2 * LISTS; i++)
		list = hs_cast_name_to_list(name);
	limit_check(list != NONE && list_at(list)->count == 1, "lists that no variable keeps make room for new ones");
	object_lists_garbage_collect();
	for (long i = 0; i < LISTS; i++)
		list_at(hs_cast_create_singleton_list(NAMED))->reference_count++;
	limit_check(g_object_list_headers->actual_count == LISTS, "variables can keep 48 lists");
	limit_check(told == 0, "nothing is said");
	limit_check(hs_cast_name_to_list(name) == NONE && told, "a name then gives no list, and the limit is told");
	limit_check(hs_cast_create_singleton_list(NAMED) == NONE, "nor does an object");
	limit_check(g_object_list_references->actual_count == LISTS, "nothing is left behind");
}
