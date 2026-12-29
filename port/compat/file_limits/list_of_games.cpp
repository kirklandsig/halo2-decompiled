// Check that the host chooses a map for a game with 1 or 100 maps and chooses none for 0 or 101.
// A "game" here is a playlist that a player can search for. The game's source calls it a hopper.
// The list of them comes over the network and is saved in a file.
// Each game can have at most 100 maps.

#include "../../../src/network/online/matchmaking_hopper_list.cpp"
#include "../network_limits/limits.h"

enum { MAP = 7 };

s_random_globals *g_random_seeds;

static long map_count;
static s_multiplayer_level_entry level;
bool __fastcall file_ref_open(s_file_location *, dword, dword *) { return true; }
bool __fastcall file_ref_seek(s_file_location *, dword, bool) { return true; }
bool __fastcall file_ref_close(s_file_location *) { return true; }
void __fastcall file_path_append_name(char *, char const *) {}
void __fastcall file_path_string_cut_last_part(char *) {}
bool __fastcall matchmaking_hopper_verify_common(s_matchmaking_hopper *) { return true; }
byte __fastcall matchmaking_hopper_verify_players(s_matchmaking_hopper *) { return true; }
s_multiplayer_level_entry *__fastcall level_find_multiplayer_map(long map_id) { return map_id == MAP ? &level : NULL; }

/* Fill the map block and return true to report a successful read.
   Every entry names the same map. The reported count can exceed the number of entries. */
bool __fastcall file_ref_read(s_file_location *, dword, void *buffer, bool)
{
	s_matchmaking_hopper_map_block *block = (s_matchmaking_hopper_map_block *)buffer;

	block->map_count = map_count;
	for (long i = 0; i < k_hopper_map_limit; i++)
	{
		block->maps[i].map_id = MAP;
		block->maps[i].weight = 1;
	}
	return true;
}

/* Returns true if the host chooses MAP when the file claims to have count entries. */
static bool finds_a_map(long count)
{
	long map_id = NONE;
	byte settings[k_game_variant_size];

	map_count = count;
	return matchmaking_hopper_choose_map(0, &map_id, settings) && map_id == MAP;
}

static void port_test(void)
{
	static s_random_globals seeds;

	g_random_seeds = &seeds;
	g_matchmaking_hoppers[0].type = _matchmaking_hopper_type_players;
	g_matchmaking_hopper_request.kind = _pending_request_kind_buffer;
	g_matchmaking_hopper_request.all_flags = _pending_request_has_data_flag;
	limit_check(finds_a_map(1), "a game with one map gets it");
	limit_check(finds_a_map(k_hopper_map_limit), "a game with 100 maps gets one of them");
	limit_check(!finds_a_map(0), "one without a map gets none");
	limit_check(!finds_a_map(k_hopper_map_limit + 1), "the list of a game with 101 maps is not taken");
}
