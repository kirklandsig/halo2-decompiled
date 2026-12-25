/* Player statistics, medals and results against other players. */

#ifndef GAME_RESULTS_QUERIES_H
#define GAME_RESULTS_QUERIES_H

/* What the results count for each category of damage. */
enum e_game_category_statistic
{
	_game_category_statistic_kills = 0,
	_game_category_statistic_deaths,
	_game_category_statistic_betrayals,
	_game_category_statistic_suicides,
	_game_category_statistic_shots_fired,
	_game_category_statistic_shots_hit,
	_game_category_statistic_headshots
};

/* Gets a player's count of an e_game_category_statistic for one category of damage, or -1. */
long __fastcall game_results_get_player_category_statistic(long player, long statistic, long category);

/* The statistics of a player or team that the match report shows. The results keep more than these. */
enum e_game_statistic
{
	_game_statistic_kills = 7,
	_game_statistic_assists = 8,
	_game_statistic_deaths = 9,
	_game_statistic_suicides = 11,
	_game_statistic_longest_kill_streak = 12,
	_game_statistic_seconds_alive = 13,
	_game_statistic_flags_grabbed = 15,
	_game_statistic_flag_carriers_killed = 16,
	_game_statistic_bomb_carriers_killed = 20,
	_game_statistic_bombs_grabbed = 21,
	_game_statistic_kills_as_ball_carrier = 25,
	_game_statistic_ball_carriers_killed = 26,
	_game_statistic_kills_from_the_hill = 27,
	_game_statistic_kills_of_hill_occupants = 28,
	_game_statistic_juggernauts_killed = 38,
	_game_statistic_kills_as_juggernaut = 39,
	_game_statistic_territories_taken = 43,
	_game_statistic_territories_lost = 44
};

/* Two groups of medals, of which the match report shows only the highest one that the player has. */
enum
{
	k_first_rapid_kill_medal = 0,
	k_last_rapid_kill_medal = 5,
	k_first_kill_streak_medal = 13,
	k_last_kill_streak_medal = 17,
	k_game_medal_count = 32
};

long __fastcall game_results_get_player_medal_count(long player, long medal);
long __fastcall game_results_get_player_versus_statistic(long player, long opponent, long statistic);
long __fastcall game_results_get_game_type();

/* Stores a player's score and standing, 0 for first place. The score is cut to 16 bits, not clamped as
   that of a team is. */
void __fastcall game_results_set_player_score(long player, long score, short standing);

void __fastcall game_results_set_team_score(long team, long score, char standing);
long __fastcall game_results_get_player_score(long player);
long __fastcall game_results_get_team_score(long team);

/* Returns the player's standing or -1 if unavailable. In team games this reads the team's standing from
   any of the 16 slots, although game_results_get_team_standing accepts only teams 0 through 7. */
long __fastcall game_results_get_player_standing(long player);

long __fastcall game_results_get_team_standing(long team);
void *__fastcall game_results_get_player_name(long player);
void *__fastcall game_results_get_player_identifier(long player);

#endif
