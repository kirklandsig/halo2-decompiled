/* Sets up the network's memory for one memory stage, the division of the game's memory for one kind of
   game (e_game_memory_stage). Each stage reserves space for connections, streams, simulation views and
   the network heap from the top of physical memory. */

#ifndef NETWORK_MEMORY_INITIALIZE_H
#define NETWORK_MEMORY_INITIALIZE_H

/* Allocate connections, streams, simulation views and the network heap for the given memory stage.
   Stages through _game_memory_stage_shared reserve 15 connections and their replication views.
   Distributed campaigns use this shared stage too. The other campaigns get one connection and
   one view without replication. */
void __stdcall network_memory_initialize(long stage);

#endif
