/* What follows a finished campaign level: the upload of its result and the change to the next level. */

#ifndef CAMPAIGN_LEVEL_COMPLETION_H
#define CAMPAIGN_LEVEL_COMPLETION_H

/* Uploads the result if the console is online, and goes on to the next level or, after the last one, to the main menu. */
void __fastcall campaign_advance_to_next_map(void);

#endif
