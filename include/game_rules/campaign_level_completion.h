/* Finishing a campaign level and carrying the players and their weapons to the next one. */

#ifndef CAMPAIGN_LEVEL_COMPLETION_H
#define CAMPAIGN_LEVEL_COMPLETION_H

/* Goes on to the next campaign map, or to the main menu without a campaign ID or a next map.
   When signed in to the online service, first tries to queue the level's result for upload
   and continues even if that fails.
   Leaves selection to the party leader or requests a local load without a live party. */
void __fastcall campaign_advance_to_next_map(void);

#endif
