/* The main loop tries to restore the selected checkpoint with the requested sound settings.
   Repeated quick reverts can select the older checkpoint. */

#ifndef MAIN_REVERT_H
#define MAIN_REVERT_H

/* Cancels a pending switch to another section of the map, tries to restore the selected checkpoint and clears
   the revert and sound requests. If the checkpoint fails the checks before loading, the game requests a restart
   of the map. */
void __fastcall main_perform_revert(void);

#endif
