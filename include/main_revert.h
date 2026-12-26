/* The main loop restores the last checkpoint with the sound settings requested for this revert. */

#ifndef MAIN_REVERT_H
#define MAIN_REVERT_H

/* Cancels a pending structure switch, restores the checkpoint and clears the revert and sound requests. If the
   restore fails, the game requests a restart. */
void __fastcall main_perform_revert(void);

#endif
