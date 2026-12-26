/* When this machine takes charge of a multiplayer match, it rebuilds the simulation entities and timers
   needed to continue the round and checks for a winner. */

#ifndef GAME_ENGINE_AUTHORITY_TRANSFER_H
#define GAME_ENGINE_AUTHORITY_TRANSFER_H

// The new host restores missing player and score entities before checking for a win.
void __stdcall game_engine_on_authority_change(void *engine);

#endif
