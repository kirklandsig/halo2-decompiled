/* Multiplayer rules update the players and the map before physics each tick.
   After physics the host advances rounds and settles scores. */

#ifndef MULTIPLAYER_MATCH_TRANSITIONS_H
#define MULTIPLAYER_MATCH_TRANSITIONS_H

/* With a game engine active, each machine updates players, markers and local views. Distributed clients
   leave teleporters, speed changes, survivor checks and the choice of round leaders to the host. */
void __fastcall game_engine_tick_gameplay();

/* Count down to the next round. When the game finishes, bank the scores and announce game over once.
   Distributed clients and games without an engine skip this step. */
void __fastcall game_engine_update_round_transitions();

#endif
