#include "base_definitions.h"
#include "globals.h"

// @flags /O2 /Gr

/* Two state queries of the multiplayer globals (g_multiplayer_match_state). Decompiled by
   lane O because the engine at 0x459d18 (ctf_assault.cpp) inlines them. */

struct s_engine_state_globals
{
	byte unknown00[0x6c];
	short round_state;
	byte unknown6e[0xc04 - 0x6e];
	long requested_round_state;
	byte unknownc08[0xc14 - 0xc08];
	long engine_index;
};

/* retail calls this out of line everywhere except 0x15ba20, which inlines
   its own copy */
__declspec(noinline) bool game_engine_is_round_active();

/* true while the engine runs the game (always on a client) */
// @retail 0x15b2f0
bool game_engine_is_round_active()
{
	s_engine_state_globals *g = (s_engine_state_globals *)g_multiplayer_match_state;
	bool mode_gate_open = false;

	if (g_game_engine_table[g->engine_index] && g->round_state == 1 && (g_current_game_options->mode == 4 || g->requested_round_state == 1))
		mode_gate_open = true;

	return mode_gate_open;
}

/* true when the game has teams */
// @retail 0x15eaf0
bool game_engine_is_team_game()
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = g_current_game_options->variant_flags.bit0;

	return result;
}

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

// Returns the leading team or player, or -1 if first place is tied.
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
