/* When the game builds a local matchmaking file, it fills seven slots with built-in hoppers. */

#ifndef MATCHMAKING_HOPPER_DEFAULTS_H
#define MATCHMAKING_HOPPER_DEFAULTS_H

struct s_built_hopper;

/* The slots of the built-in hoppers */
enum e_default_hopper
{
	_default_hopper_solo = 0,          /* 4 to 8 players, each alone */
	_default_hopper_small_team,        /* two teams of 3 to 4, with limits for parties */
	_default_hopper_duel,              /* 2 players */
	_default_hopper_large_team,        /* two teams of 5 to 8, with limits for parties */
	_default_hopper_small_whole_team,  /* two parties of 3 to 4 */
	_default_hopper_large_whole_team,  /* two parties of 6 to 8 */
	_default_hopper_unrestricted_team  /* two teams of 2 to 4, with parties of any size */
};

/* matchmaking_hopper_file_initialize visits all 16 slots. Those without a built-in hopper stay empty and fail the
   hopper validity check. */
void __fastcall matchmaking_hopper_build_default(s_built_hopper *hopper, long index);

#endif
