/* Multiplayer rules run before physics each tick. */

#ifndef MULTIPLAYER_MATCH_TRANSITIONS_H
#define MULTIPLAYER_MATCH_TRANSITIONS_H

/* Each machine updates player markers and local views. Clients in mode 4 leave teleporters, speed changes,
   survivor checks and the choice of round leaders to the host. */
void __fastcall game_engine_tick_gameplay();

void __fastcall game_engine_update_round_transitions();

#endif
