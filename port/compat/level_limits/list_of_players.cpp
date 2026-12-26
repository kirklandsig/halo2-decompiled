// The list of the players that a level's script asks for. The scripts can keep all 48 lists in their variables, and then
// none is left for it.
// @with src/object_list_creation.cpp src/object_list_storage.cpp src/record_pool.cpp

#include "../../../src/hs_game_evaluators.cpp"
#include "../network_limits/limits.h"

enum { LISTS = 48, REFERENCES = 128, PLAYERS = 2, UNIT = 7 };

s_record_pool *g_player_records;
extern real const g_player_look_pitch_threshold = 0.0f;  /* read when the program starts */

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }
bool campaign_list_player_units(long) { return false; }

static s_record_pool *new_pool(char const *name, long count, long size)
{
	s_record_pool *pool = (s_record_pool *)memory_before_a_wall(
		sizeof(s_record_pool) + count * size + (count + 31) / 32 * sizeof(dword));
	record_pool_initialize_in_place(pool, name, count, size, 0, NULL);
	record_pool_activate(pool);
	return pool;
}

static s_script_object_list *list_at(long index)
{
	return &((s_script_object_list *)g_object_list_headers->data)[index & 0xffff];
}

static void port_test(void)
{
	g_object_list_headers = new_pool("object list header", LISTS, sizeof(s_script_object_list));
	g_object_list_references = new_pool("list object", REFERENCES, sizeof(s_script_object_reference));
	g_player_records = new_pool("players", PLAYERS, sizeof(s_player_datum));
	for (long i = 0; i < PLAYERS; i++)
		((s_player_datum *)g_player_records->data)[record_pool_allocate(g_player_records) & 0xffff].unit_index = UNIT + i;

	long list = object_list_from_players();
	limit_check(list != NONE && list_at(list)->count == PLAYERS, "the list has both players");
	list_at(list)->reference_count++;
	for (long i = 1; i < LISTS; i++)
		list_at(object_list_create())->reference_count++;
	limit_check(g_object_list_headers->actual_count == LISTS && told == 0, "variables can keep 48 lists");
	limit_check(object_list_from_players() == NONE && told, "with all of them in use there is no list, and the limit is told");
	limit_check(g_object_list_references->actual_count == PLAYERS, "nothing is left behind");
}
