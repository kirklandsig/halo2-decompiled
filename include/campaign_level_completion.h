/* Finishing a campaign level and carrying the players and their weapons to the next one. */

#ifndef CAMPAIGN_LEVEL_COMPLETION_H
#define CAMPAIGN_LEVEL_COMPLETION_H

/* When connected, tries to queue the result for upload and continues even if that fails.
   Asks the session to select the next map or requests a local load if selection fails.
   Without a campaign ID or a next map, requests the main menu. */
void __fastcall campaign_advance_to_next_map(void);

#endif
