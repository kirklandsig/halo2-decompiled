/* Multiplayer rules update the players and the map before physics each tick.
   After physics the host advances rounds and settles scores. */

#ifndef MULTIPLAYER_MATCH_TRANSITIONS_H
#define MULTIPLAYER_MATCH_TRANSITIONS_H

/* Update players, markers and local views on each machine for one tick of multiplayer play.
   Does nothing without an active game engine, the rules of a multiplayer game type.
   Distributed clients leave teleporters, speed changes, survivor checks and the choice of round
   leaders to the host. */
void __fastcall game_engine_tick_gameplay();

/* Counts down to the next round or starts the finish countdown at the 32-round limit.
   A win that meets the variant's round limit starts the countdown in game_engine_win_round.
   Once the finish countdown starts, it adds the round scores to the match totals and announces
   game over. It does both only once.
   Distributed clients and games without an engine skip this step. */
void __fastcall game_engine_update_round_transitions();

#endif
