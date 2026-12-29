/* Set up the running game for the checkpoint and campaign tests and check its contents after a load. */

enum { IN_THE_GAME = 0x03030303 };
static dword game[k_game_state_size / sizeof(dword)];

static long loads, reports, player_told;
static bool part_is_missing;                    /* the level's file has no such part, or it cannot be loaded */
static s_current_game running;
short g_scenario_loaded_structure;

s_current_game *g_current_game = &running;
s_main_globals main_globals;

/* Accept the level. Count how often the game starts a load, writes a note to the log (reports) and
   tells the player why it leaves the level (player_told). */
bool __stdcall version_is_compatible(char const *) { return true; }
bool __stdcall session_options_are_valid(s_game_options const *) { return true; }
bool __stdcall session_options_match(s_game_options const *, s_game_options const *) { return true; }
/* Switches to a part of the level. As in the game, a part that cannot be loaded leaves none. */
bool __stdcall structure_change(short part, bool)
{
	g_scenario_loaded_structure = part_is_missing ? NONE : part;
	g_game_state_globals.header->loaded_level_part = g_scenario_loaded_structure;
	return !part_is_missing;
}
void game_state_modules_call_before_load(dword) { loads++; }
void game_state_modules_call_after_load(dword) {}
extern "C" void __cdecl port_game_note(char const *) { reports++; }
bool __fastcall port_level_tell_why(char const *) { player_told++; return false; }

/* Fill the running game with a known pattern and give it a valid header. */
static s_saved_state_header *begin_level(void)
{
	s_saved_state_header *header = (s_saved_state_header *)game;

	for (dword i = 0; i < NUMBEROF(game); i++)
		game[i] = IN_THE_GAME;
	memset(header, 0, sizeof(*header));
	strcpy(header->map_name, "scenarios\\a\\level");
	header->base_address = (long)game;
	g_game_state_globals.base_address = (byte *)game;
	g_game_state_globals.header = header;
	running.is_running = true;
	g_scenario_loaded_structure = running.starting_bsp_index;
	loads = reports = player_told = 0;
	return header;
}

/* Return true if every word after the header has the expected value. */
static bool body_is_filled_with(dword value)
{
	for (dword i = sizeof(s_saved_state_header) / sizeof(dword); i < NUMBEROF(game); i++)
	{
		if (game[i] != value)
			return false;
	}
	return true;
}
