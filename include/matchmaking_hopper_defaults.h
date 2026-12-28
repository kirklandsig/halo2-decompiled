/* The seven built-in hoppers, the matchmaking playlists that the game uses when the download of the online
   list fails. */

#ifndef MATCHMAKING_HOPPER_DEFAULTS_H
#define MATCHMAKING_HOPPER_DEFAULTS_H

/* The slots of the built-in hoppers */
enum e_default_hopper
{
	_default_hopper_solo = 0,          /* 4 to 8 players, each alone */
	_default_hopper_small_team,        /* two teams of 3 to 4, parties of 1 to 4 */
	_default_hopper_duel,              /* 2 players, each alone */
	_default_hopper_large_team,        /* two teams of 5 to 8, parties of 1 to 5 */
	_default_hopper_small_whole_team,  /* two clan parties of 3 to 4 */
	_default_hopper_large_whole_team,  /* two clan parties of 6 to 8 */
	_default_hopper_unrestricted_team  /* two teams of 2 to 4, parties of up to 8 can split across teams */
};

/* An s_matchmaking_hopper in the form that the builders fill in. Both have the same size and layout, so the
   caller casts a pointer to its s_matchmaking_hopper. */
struct s_built_hopper;

/* Clears the slot and fills it for an e_default_hopper index. Other indices leave a zeroed slot that fails the
   validity check. */
void __fastcall matchmaking_hopper_build_default(s_built_hopper *hopper, long index);

#endif
