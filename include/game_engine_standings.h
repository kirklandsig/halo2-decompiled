/* The standings of a multiplayer game: the order of the players and teams, their ranks, and the events
   that tell who takes, loses or ties for the lead. */

#ifndef GAME_ENGINE_STANDINGS_H
#define GAME_ENGINE_STANDINGS_H

struct s_score_display;

enum e_standings_mode
{
	_rank_current_round = 0,
	_rank_whole_game = 1
};

/* Returns the rank of a team among all eight: twice the number of teams ahead, plus 1 for a tie. */
long __fastcall game_engine_get_team_rank(long team, long mode);

/* Returns the rank of a player among all: twice the number of players ahead, plus 1 for a tie. Players on
   the excluded team do not count; with NONE that is those without a team. */
long __fastcall game_engine_get_player_rank(long player, long excluded_team, long mode);

/* Fills the display with all players and, in a game with teams, all teams that have had players, sorted
   and with their ranks. */
void __fastcall game_engine_build_standings(s_score_display *display, long mode, bool fallback);

/* A score change during play triggers a comparison with the previous standings. */
void __fastcall game_engine_refresh_round_leaders();

#endif
