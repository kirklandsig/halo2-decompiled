/* Records the first betrayer, checks whether the victim's prompt is active and handles
   removal on the host. A teammate who assists in the kill can be recorded before the killer.
   player_lifecycle.cpp sends a client's request to the host. A successful boot removes
   the whole machine. player_betrayal_limits.cpp keeps the scores behind the prompt. */

#ifndef PLAYER_BETRAYAL_PROMPT_H
#define PLAYER_BETRAYAL_PROMPT_H

#include "base_definitions.h"

/* Records the first teammate who betrayed the victim for the prompt. Later calls leave that choice
   in place until the victim respawns. The distributed host marks the change for the next update
   to clients if it owns the victim's simulation entity. */
void __fastcall game_engine_record_betrayer(long player_index, long betrayer_player_index);

/* Returns true while the betrayal prompt is active and only then writes the betrayer's index.
   The first qualifying call starts the ten-second prompt. The victim must be dead. The
   betrayer must be a remote player still in the game with the betrayal limit flag set.
   The timer starts anew after any of these conditions fails. The caller checks
   player_can_boot_betrayer separately to see whether the player may request removal. */
bool __fastcall game_engine_has_betrayal_prompt(long player_index, long *betrayer_player_index);

/* Requests removal of the player named by player_index. It does not check whether that
   player committed a betrayal. It announces the request before it looks up the player's
   machine. Only the session host can remove that machine. */
void __fastcall game_engine_boot_player(long player_index);

#endif
