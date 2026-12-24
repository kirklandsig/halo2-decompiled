// @flags /O2 /Gr
/* Setting up the machines and players of a game from its options when a map starts. */

#include "base_definitions.h"
#include "globals.h"
#include "simulation_view_records.h"

struct s_player_creation_record;

/* the creation record of a player (0xe4 bytes) */
struct s_game_options_player_view
{
	bool active;
	byte unknown01[0xe4 - 1];
};

/* The game options, with a bit in machine_valid_mask for each machine that is in use. They start 8 bytes into
   the game globals (g_current_game_options). */
struct s_game_options_players_view
{
	byte unknown000[0x268];
	dword machine_valid_mask;
	s_machine_address machines[16];
	bool has_local_machine;
	s_machine_address local_machine;
	byte unknown2d3;
	s_game_options_player_view players[16];
};

struct s_game_globals_players_view
{
	byte unknown00[8];
	s_game_options_players_view options;
};

void players_set_machines(dword valid_mask, s_machine_address const *addresses);
void players_set_local_machine(s_machine_address const *machine_address);
long player_create(long player_index, s_player_creation_record const *record);
void simulation_watcher_rebuild_players(s_simulation_world_owner *watcher);
void player_request_state_load_profiles();

extern bool g_main_map_restart_in_progress;
extern byte g_simulation_loading_game_state;

#define GAME_GLOBALS ((s_game_globals_players_view *)g_current_game_options)

// A map restart keeps the players and skips setup. Otherwise this sets the machines, creates the players
// and loads hint progress from local profiles. It rebuilds the watcher's player list after creation only
// if the simulation is initialized and is not loading a saved state.
// @retail 0x137e40
void game_add_from_options(void)
{
	if (g_main_map_restart_in_progress)
		return;
	s_game_options_players_view *options = &GAME_GLOBALS->options;
	players_set_machines(options->machine_valid_mask, options->machines);
	if (options->has_local_machine)
		players_set_local_machine(&options->local_machine);
	else
		players_set_local_machine(0);
	for (long i = 0; i < 16; i++)
	{
		if (options->players[i].active)
			player_create(i, (s_player_creation_record const *)&options->players[i]);
	}
	if (g_simulation_initialized && !g_simulation_loading_game_state)
		simulation_watcher_rebuild_players((s_simulation_world_owner *)g_simulation_session_tracker);
	player_request_state_load_profiles();
}
