/* The main loop restores the last checkpoint with the sound settings requested for this revert. */

#ifndef MAIN_REVERT_H
#define MAIN_REVERT_H

/* Bit 0 preserves revert sounds and bit 1 preserves cinematic music. If the checkpoint cannot be restored,
   game_state_restore_last_save requests a map restart. */
void __fastcall main_perform_revert(void);

#endif
