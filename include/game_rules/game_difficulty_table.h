/* The difficulty table of the game's global settings: factors that make the game easier or harder, such as
   the time an actor waits before it fires. */

#ifndef GAME_DIFFICULTY_TABLE_H
#define GAME_DIFFICULTY_TABLE_H

#include "base_definitions.h"

/* Returns the factor for a row, or 1 if there is no table. Clamps column to the range from
   Easy (0) through Normal (1) and Heroic (2) to Legendary (3). All three functions require a row
   from 0 through 34. None checks the row. */
real __fastcall game_lookup_difficulty_modifier(short column, short row);

/* Returns the requested row's factor for AI and damage calculations.
   Uses the selected difficulty during a campaign and Normal elsewhere. */
real __fastcall game_get_campaign_modifier(short row);

/* Returns the difficulty factor for the requested row and team.
   Campaign enemies use the campaign modifier.
   Rows 0 through 3 cover damage, body capacity, shield capacity and recharge.
   For teams at peace with the player, these requests use rows 4 through 7 in the same order
   at the selected difficulty. For the same teams, requests for rows 4 through 34 use the
   original row at Normal.
   Outside the campaign all teams use Normal. */
real __fastcall game_get_allegiance_modifier(short row, short team);

#endif
