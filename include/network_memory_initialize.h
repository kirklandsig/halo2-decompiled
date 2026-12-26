/* Each memory stage reserves space for connections, streams, simulation views and the network heap from
   the top of physical memory. */

#ifndef NETWORK_MEMORY_INITIALIZE_H
#define NETWORK_MEMORY_INITIALIZE_H

/* Through _game_memory_stage_shared, reserve 15 connections and their replication views. The campaign
   stages use one connection and one simulation view without replication. */
void __stdcall network_memory_initialize(long stage);

#endif
