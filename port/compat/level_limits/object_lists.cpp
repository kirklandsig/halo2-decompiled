// The lists of objects that a level's scripts keep in their variables. There are 48 lists.
// @with src/object_list_creation.cpp src/object_list_storage.cpp src/record_pool.cpp src/ai_assault_and_references.cpp

#include "../../../src/hs_cast_table.cpp"
#include "../../../include/script_object_list.h"
#include "../../../include/object_list_storage.h"
#include "../../../include/record_pool.h"
#include "../network_limits/limits.h"

enum { LISTS = 48, REFERENCES = 128, NAMED = 7 };

s_record_pool *g_object_list_headers;
long *g_object_indices_by_name;

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }

static s_script_object_list *list_at(long index)
{
	return &((s_script_object_list *)g_object_list_headers->data)[index & 0xffff];
}

static s_record_pool *new_pool(char const *name, long count, long size)
{
	s_record_pool *pool = (s_record_pool *)memory_before_a_wall(
		sizeof(s_record_pool) + count * size + (count + 31) / 32 * sizeof(dword));
	record_pool_initialize_in_place(pool, name, count, size, 0, NULL);
	record_pool_activate(pool);
	return pool;
}

static void port_test(void)
{
	script_value name;

	g_object_list_headers = new_pool("object list header", LISTS, sizeof(s_script_object_list));
	g_object_list_references = new_pool("list object", REFERENCES, sizeof(s_script_object_reference));
	g_object_indices_by_name = (long *)memory_before_a_wall(k_scenario_object_name_count * sizeof(long));
	g_object_indices_by_name[3] = NAMED;
	g_object_indices_by_name[4] = NONE;

	name.long_integer = 3;
	long list = hs_cast_name_to_list(name);
	limit_check(list != NONE && list_at(list)->count == 1, "a name gives a list with its object");
	name.long_integer = 4;
	limit_check(hs_cast_name_to_list(name) == NONE, "a name without an object gives none");
	name.long_integer = 3;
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
