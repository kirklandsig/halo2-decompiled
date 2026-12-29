/* Tells whether a weapon is a multiplayer objective, such as a flag, from its definition. */

#ifndef WEAPON_OBJECTIVE_TYPE_H
#define WEAPON_OBJECTIVE_TYPE_H

/* What a weapon is to the rules of a game. _weapon_objective_ball (2) stands in game_engine_defaults.h. */
enum e_weapon_objective_type
{
	_weapon_objective_flag_or_bomb = 1
};

/* Returns the objective type that the weapon's tag gives: 0 for a plain weapon, _weapon_objective_flag_or_bomb or
   _weapon_objective_ball. */
short __fastcall weapon_get_special_kind(long object_index);

#endif
