/* The standings of a multiplayer game: the order of the players and teams, their ranks, and the events
   that tell who takes, loses or ties for the lead. */

#ifndef GAME_ENGINE_STANDINGS_H
#define GAME_ENGINE_STANDINGS_H

/* In both modes these checks come before the scores: players who have left come last in a game without
   teams, then players out of lives, then players without a team. Teams without players come behind the others.
   Round standings compare round scores. Whole-game standings compare rounds won, then total plus current
   round score, and there the variant can break remaining ties by kills, fewer deaths and assists.
   Team results count before those of the players themselves. */
enum e_standings_mode
{
	_rank_current_round = 0,
	_rank_whole_game = 1
};

struct s_score_display;

/* Returns the rank of a team among all eight: twice the number of teams ahead, plus 1 for a tie. */
long __fastcall game_engine_get_team_rank(long team, long mode);

/* Returns the player's rank as twice the number of players ahead, plus 1 for a tie.
   Pass the full player identifier, including its high bits. Players on excluded_team do not count.
   NONE excludes players without a team. */
long __fastcall game_engine_get_player_rank(long player, long excluded_team, long mode);

/* Ranks all players, including those who left, and all teams that have had players.
   With break_ties_by_team_index set, the lower team index comes first for display order only.
   Teams tied on all other criteria share a rank. */
void __fastcall game_engine_build_standings(s_score_display *display, long mode, bool break_ties_by_team_index);

/* After a score change in an active round, announces changes in the lead and saves the new standings.
   Oddball, King of the Hill and Territories omit the announcement for tying the lead. */
void __fastcall game_engine_refresh_round_leaders();

#endif
