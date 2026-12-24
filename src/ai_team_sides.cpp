// @flags /O2 /Gr
/* Groups teams by their relation to team 1 for AI clumps and vocalization queues. */

#include "base_definitions.h"
#include "globals.h"
#include "ai_team_sides.h"

bool bit_vector_has_bit(const dword *flags, long bit);
bool game_engine_is_opposing_team(short a, short b);

struct s_game_allegiance_globals;
extern s_game_allegiance_globals *g_game_allegiance_globals;

struct s_ai_team_alliance_view
{
	byte unknown00[0xa4];
	dword ally_bits[8];
};

// Team 1 always gets 0 and NONE always gets 1. In campaign (state 1), teams 0 through 15 get 0 if
// allied with team 1. In multiplayer (state 2), teams get 0 if the engine says they do not oppose
// team 1. All other cases return 1.
__declspec(noinline)
// @retail 0x20f040
long ai_team_get_side(short team)
{
	if (team != 1)
	{
		if (team == NONE)
			return 1;

		long mode = g_current_game_options->state;
		bool ally;

		if (mode == 1)
		{
			if (team < 0 || team >= 16)
				return 1;
			ally = bit_vector_has_bit(((s_ai_team_alliance_view *)g_game_allegiance_globals)->ally_bits, team * 16 + 1);
		}
		else if (mode == 2)
		{
			ally = !game_engine_is_opposing_team(team, 1);
		}
		else
		{
			return 1;
		}

		if (!ally)
			return 1;
	}

	return 0;
}
