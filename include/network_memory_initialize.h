/* Each memory stage reserves space for connections, streams, simulation views and the network heap from
   the top of physical memory. */

#ifndef NETWORK_MEMORY_INITIALIZE_H
#define NETWORK_MEMORY_INITIALIZE_H

/* Stage 1 supports 15 connections with simulation replication. Stages 2 through 5 reserve one connection
   and one simulation view without the extra tables and views for replication. */
void __stdcall network_memory_initialize(long stage);

#endif
