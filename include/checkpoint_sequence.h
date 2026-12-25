/* Checkpoints: the sequence that waits for a safe moment and then asks for the game to be saved. */

#ifndef CHECKPOINT_SEQUENCE_H
#define CHECKPOINT_SEQUENCE_H

/* Reserves space in the game state for the tick of the last checkpoint. */
void checkpoint_sequence_allocate(void);

/* Forgets the last checkpoint and cancels a pending one at the start of a map. */
void checkpoint_sequence_reset(void);

/* Tests whether a checkpoint is safe. When a check identifies an object blocking the save,
   blocking_object_index records it. Checks such as the cooldown leave the index at NONE. */
bool __fastcall checkpoint_can_save(void);

/* Stage 0 is idle. */
void __fastcall checkpoint_sequence_update(void);

#endif
