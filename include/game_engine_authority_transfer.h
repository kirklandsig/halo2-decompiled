/* When this machine takes charge of a multiplayer match, it rebuilds the simulation entities and timers
   needed to continue the round and checks for a winner. */

#ifndef GAME_ENGINE_AUTHORITY_TRANSFER_H
#define GAME_ENGINE_AUTHORITY_TRANSFER_H

/* Restores the match when a distributed client becomes the host or loads the game locally.
   Uses the current game engine regardless of the argument. Rebinds map items and restores missing
   match, player and score entities on the distributed host, including empty player slots.
   During play, recovers the timed round's start tick, gives players without a unit at least one
   second on their respawn timers and checks the winning score. */
void __stdcall game_engine_on_authority_change(void *engine);

#endif
