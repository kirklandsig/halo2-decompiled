/* What the postgame report reads from the final results: scores, standings, medals and statistics by player, team,
   opponent and damage type. Two functions write instead: while the match is still being recorded,
   game_results_set_player_score and game_results_set_team_score store scores and standings.
   Player numbers here are result slots from 0 through 15. */

#ifndef GAME_RESULTS_QUERIES_H
#define GAME_RESULTS_QUERIES_H

/* Statistics for one player against another. */
enum e_versus_statistic
{
	_versus_kills = 0,
	_versus_deaths = 1
};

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

/* Named entries among the 45 player and team statistics in g_game_results_statistic_table.
   The match report uses all the entries below except games completed, games won and betrayals. */
enum e_game_statistic
{
	_game_statistic_games_completed = 3,
	_game_statistic_games_won = 4,
	_game_statistic_kills = 7,
	_game_statistic_assists = 8,
	_game_statistic_deaths = 9,
	_game_statistic_betrayals = 10,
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

/* The medals of a match. The report has texts for the first 24, but nothing gives 10 and 23. */
enum e_game_medal
{
	/* Two or more kills, each within four seconds of the previous one. Seven or more earn the last medal. */
	_medal_chain_2 = 0,
	_medal_chain_3,
	_medal_chain_4,
	_medal_chain_5,
	_medal_chain_6,
	_medal_chain_7,

	/* Medals for particular kinds of kills and for boarding a vehicle. */
	_medal_sniper_kill,                    /* _damage_sniper_medal_first or _damage_sniper_medal_second (damage.h) */
	_medal_collision,
	_medal_melee,
	_medal_stealth,                        /* a melee kill marked as a hit from behind */
	_medal_boarding = 11,                  /* for boarding a vehicle, without a kill */
	_medal_stuck,                          /* a kill from a stuck grenade, which can also hit a vehicle's riders */

	/* so many kills without a death */
	_medal_streak_5,
	_medal_streak_10,
	_medal_streak_15,
	_medal_streak_20,
	_medal_streak_25,

	_medal_ctf_flag_grab,
	_medal_ctf_flag_carrier_kill,
	_medal_ctf_flag_returned,
	_medal_assault_bomb_planted,
	_medal_assault_bomb_carrier_kill,

	k_game_medal_count = 32,

	/* Two groups of which the match report shows only the highest medal that the player has. */
	k_first_rapid_kill_medal = _medal_chain_2,
	k_last_rapid_kill_medal = _medal_chain_7,
	k_first_kill_streak_medal = _medal_streak_5,
	k_last_kill_streak_medal = _medal_streak_25
};

/* Return a player's count for a damage category, a medal or an opponent.
   All three functions return NONE until the results are valid and final. They do not check indices.
   Use e_game_category_statistic and a damage category from 0 through 44. Of these,
   game_results_category_from_damage_type (game_results_recording.h) produces only 0 through 40.
   Medal indices (e_game_medal) run from 0 through k_game_medal_count - 1. */
long __fastcall game_results_get_player_category_statistic(long player, long statistic, long category);
long __fastcall game_results_get_player_medal_count(long player, long medal);

/* Returns the player's kills against this opponent (_versus_kills) or deaths at this opponent's hands
   (_versus_deaths). */
long __fastcall game_results_get_player_versus_statistic(long player, long opponent, long statistic);

/* Returns the match engine, or the inactive engine until the results are valid and final. */
long __fastcall game_results_get_game_type();

/* Store a player's or team's score and standing. Both setters require an active slot and recording
   still in progress. First place is 0. Player scores keep the low 16 bits. Team scores are clamped
   to the signed 16-bit range. */
void __fastcall game_results_set_player_score(long player, long score, short standing);
void __fastcall game_results_set_team_score(long team, long score, char standing);

/* Return the recorded score of a player or team. Missing or inactive entries and unfinished
   results give zero. */
long __fastcall game_results_get_player_score(long player);
long __fastcall game_results_get_team_score(long team);

/* Returns the player's standing or -1 if unavailable. In team games this reads the team's standing from
   any of the 16 slots, although game_results_get_team_standing accepts only teams 0 through 7. */
long __fastcall game_results_get_player_standing(long player);

/* Returns the standing of a team from 0 through 7. Returns 0 before final results or for an
   invalid or inactive team. An active team's stored standing can be NONE until ranked.
   First place is 0. */
long __fastcall game_results_get_team_standing(long team);

/* Return pointers to the player's name and identifier in the final results.
   The name is a wide string. The identifier is an s_id_triplet.
   Until results are valid and final, or for a missing player, these return an empty string and null. */
void *__fastcall game_results_get_player_name(long player);
void *__fastcall game_results_get_player_identifier(long player);

#endif
