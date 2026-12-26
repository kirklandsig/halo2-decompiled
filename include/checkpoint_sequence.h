/* Checkpoint requests wait for a safe moment, force a save or save during a cutscene. */

#ifndef CHECKPOINT_SEQUENCE_H
#define CHECKPOINT_SEQUENCE_H

/* Reserves space in the game state for the tick of the last checkpoint. */
void checkpoint_sequence_allocate(void);

/* Forgets the last checkpoint and cancels a pending one at the start of a map. */
void checkpoint_sequence_reset(void);

/* Tests whether a checkpoint is safe. When a check identifies an object blocking the save,
   blocking_object_index records it. Checks such as the cooldown leave the index at NONE. */
bool __fastcall checkpoint_can_save(void);

/* Checks pending requests each tick. Ordinary saves need three safe checks in a row.
   Forced saves skip the checks. During a cutscene only a cutscene save can proceed. */
void __fastcall checkpoint_sequence_update(void);

#endif
