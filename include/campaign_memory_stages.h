/* The memory stages for solo and cooperative campaigns while signed in to the online service. */

#ifndef CAMPAIGN_MEMORY_STAGES_H
#define CAMPAIGN_MEMORY_STAGES_H

/* True for either local online campaign stage in e_game_memory_stage.
   Distributed campaigns use the shared stage and return false. */
bool __fastcall game_stage_is_connected_campaign(long stage);

#endif
