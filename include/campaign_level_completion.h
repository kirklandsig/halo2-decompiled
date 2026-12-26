/* Finishing a campaign level and carrying the players and their weapons to the next one. */

#ifndef CAMPAIGN_LEVEL_COMPLETION_H
#define CAMPAIGN_LEVEL_COMPLETION_H

/* Starts a result upload when online. Asks the session to select the next map or loads it locally
   if selection fails. Returns to the main menu if there is no next map to load. */
void __fastcall campaign_advance_to_next_map(void);

#endif
