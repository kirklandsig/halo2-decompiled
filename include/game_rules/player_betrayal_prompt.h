/* A player killed by a teammate (betrayed) can get a prompt to remove, or boot, the betrayer from the game.
   game_engine_record_betrayer keeps the first betrayer for the victim's prompt. An assisting teammate can
   be recorded before the killer. game_engine_has_betrayal_prompt checks whether the prompt is active and
   runs its timer. game_engine_boot_player removes the betrayer's whole machine if it runs on the host.
   A distributed client leaves the rules of a network game to the host, so player_lifecycle.cpp sends its
   boot request there and calls game_engine_boot_player directly in every other mode.
   player_betrayal_limits.cpp tracks the scores behind the prompt. */

#ifndef PLAYER_BETRAYAL_PROMPT_H
#define PLAYER_BETRAYAL_PROMPT_H

#include "base_definitions.h"

/* Records the betrayer for the victim's prompt unless one is already recorded.
   The first tick of the victim's next life clears the record, except on distributed clients.
   In multiplayer those clients take the betrayer's slot from the host, which sends it only when it changes.
   That needs a simulation entity for the victim that the host owns. */
void __fastcall game_engine_record_betrayer(long victim_player_index, long betrayer_player_index);

/* Returns true while the prompt is active and only then writes the betrayer's index.
   The victim must have no unit. The betrayer's record must be valid, with no local user, still in
   the game and flagged for reaching the betrayal limit. The first call that finds all this starts a
   ten-second timer. An expired timer keeps the prompt off until a call finds a condition unmet and
   clears it. player_can_boot_betrayer decides separately whether the victim may boot the betrayer.
   Without that right the HUD selects the betrayal message instead of the boot prompt. */
bool __fastcall game_engine_has_betrayal_prompt(long victim_player_index, long *betrayer_player_index);

/* Announces the boot and removes the player's machine from the session if this machine is the host.
   Does not check for betrayal and does nothing for an invalid player index. The announcement comes before
   the machine lookup, so it can occur without a removal. Distributed clients make none, since they get
   theirs from the host.
   A host that boots itself disconnects. Another machine stays if the session is disbanding or
   changing hosts. */
void __fastcall game_engine_boot_player(long player_index);

#endif
