/* A player who was killed by a teammate can remove the betrayer from the game: who it was, the prompt that asks, and
   the removal. player_betrayal_limits.cpp keeps the scores behind it. */

#ifndef PLAYER_BETRAYAL_PROMPT_H
#define PLAYER_BETRAYAL_PROMPT_H

#include "base_definitions.h"

/* Keeps the teammate who betrayed a player, for the prompt, and tells the clients. Only the first one
   counts until the player lives again. */
void __fastcall game_engine_record_betrayer(long player_index, long betrayer_player_index);

/* Starts a ten-second prompt when the victim is dead and the betrayer is active, still in the game
   and on another machine. Writes the betrayer's index only while the prompt is available.
   The timer resets when either player no longer meets these conditions. */
bool __fastcall game_engine_has_betrayal_prompt(long player_index, long *betrayer_player_index);

/* player_index identifies the betrayer. Announces the boot request with event 0x26 before looking up
   the betrayer's machine. Only the session host can remove that machine from the game. */
void __fastcall game_engine_boot_player(long player_index);

#endif
