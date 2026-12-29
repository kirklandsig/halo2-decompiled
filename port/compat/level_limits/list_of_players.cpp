// Tests that a script gets a list with a count of two for two players, or NONE when its variables hold all 48 lists.
// @with src/scripts/object_list_creation.cpp src/scripts/object_list_storage.cpp src/base/record_pool.cpp

#include "../../../src/scripts/hs_game_evaluators.cpp"
#include "lists_of_objects.h"

enum { PLAYERS = 2, UNIT = 7 };

s_record_pool *g_player_records;
extern real const g_player_look_pitch_threshold = 0.0f;  /* read when the program starts */

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }
bool campaign_list_player_units(long) { return false; }

static void port_test(void)
{
	make_list_pools();
	g_player_records = new_pool("players", PLAYERS, sizeof(s_player_datum));
	for (long i = 0; i < PLAYERS; i++)
	{
		long slot = record_pool_allocate(g_player_records) & k_record_pool_index_mask;
		((s_player_datum *)g_player_records->data)[slot].unit_index = UNIT + i;
	}

	long list = object_list_from_players();
	limit_check(list != NONE && list_at(list)->count == PLAYERS, "the list has both players");
	list_at(list)->reference_count++;
	for (long i = 1; i < LISTS; i++)
		list_at(object_list_create())->reference_count++;
	limit_check(g_object_list_headers->actual_count == LISTS && told == 0, "variables can keep 48 lists");
	limit_check(object_list_from_players() == NONE && told, "with all of them in use there is no list, and the limit is told");
	limit_check(g_object_list_references->actual_count == PLAYERS, "nothing is left behind");
}
