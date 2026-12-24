// @flags /O2 /Gr
/* Questions about the state of the multiplayer match (g_multiplayer_match_state): whether a round is being
   played, whether the game has teams, and who leads alone. */

#include "base_definitions.h"
#include "globals.h"

/* The part of the match state that these functions read. The round states are 1 while a round is played, 2
   after it and 3 before the next one. */
struct s_engine_state_globals
{
	byte unknown00[0x6c];
	short round_state;
	byte unknown6e[0xc04 - 0x6e];
	long requested_round_state;
	byte unknownc08[0xc14 - 0xc08];
	long engine_index;
};

/* Never inlined, to match the original's code; game_engine_check_round_survivors has a copy of its own. */
__declspec(noinline) bool game_engine_is_round_active();

/* Tells whether a round is being played. It is over as soon as another state is requested, but on a network
   client (mode 4) only the current state counts. */
// @retail 0x15b2f0
bool game_engine_is_round_active()
{
	s_engine_state_globals *g = (s_engine_state_globals *)g_multiplayer_match_state;
	bool mode_gate_open = false;

	if (g_game_engine_table[g->engine_index] && g->round_state == 1 && (g_current_game_options->mode == 4 || g->requested_round_state == 1))
		mode_gate_open = true;

	return mode_gate_open;
}

// @retail 0x15eaf0
bool game_engine_is_team_game()
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = g_current_game_options->variant_flags.bit0;

	return result;
}

/* The players and teams in the order of their standing, with their ranks, as game_engine_build_standings
   fills it in. A rank is twice the number of those ahead, plus 1 for a tie. */
struct s_score_display
{
    long players[16];
    short teams[8];
    char player_ranks[16];
    char team_ranks[8];
    short player_count;
    short team_count;
};

void game_engine_build_standings(s_score_display *display, long mode, bool fallback);

/* Whether the game has teams. The volatile copy is written this way to match the original's code. */
PRIVATE __forceinline byte sweep_score_teams()
{
    byte result = 0;
    if (g_game_engine_table[g_multiplayer_match_state->engine_index])
    {
        result = ((byte *)g_current_game_options)[0x184] & 1;
        volatile byte observed_teams = result;
    }
    return result;
}

// Returns the team, or in a game without teams the player, that leads the current round alone. NONE if the
// first place is tied. The parameter is not used.
// @retail 0x15b330
long game_engine_get_sole_leader(bool teams)
{
    s_score_display display;
    game_engine_build_standings(&display, 0, false);
    if (sweep_score_teams())
    {
        if (display.team_ranks[0] == 0)
            return display.teams[0];
    }
    else if (display.player_ranks[0] == 0)
        return display.players[0];
    return NONE;
}
