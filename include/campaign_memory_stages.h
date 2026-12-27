/* Tests for the memory stages, the divisions of subsystem memory by kind of game, used by solo and
   cooperative campaigns while signed in to the online service. */

#ifndef CAMPAIGN_MEMORY_STAGES_H
#define CAMPAIGN_MEMORY_STAGES_H

/* Returns true for the solo and cooperative online campaign stages of e_game_memory_stage
   (game_memory_stage_callbacks.h). Local and synchronous campaigns use them while connected.
   In synchronous play the host sends each simulation update to the clients.
   In distributed play the host decides outcomes and the clients predict them.
   Distributed campaigns use the shared stage and return false. */
bool __fastcall game_stage_is_connected_campaign(long stage);

#endif
