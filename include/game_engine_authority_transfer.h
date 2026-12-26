/* When this machine takes charge of a multiplayer match, it rebuilds the simulation entities and timers
   needed to continue the round and checks for a winner. */

#ifndef GAME_ENGINE_AUTHORITY_TRANSFER_H
#define GAME_ENGINE_AUTHORITY_TRANSFER_H

/* Uses the current game engine regardless of the argument. Rebinds map items and restores missing
   match, player and score entities. During a round, recovers timers and checks the winning score. */
void __stdcall game_engine_on_authority_change(void *engine);

#endif
