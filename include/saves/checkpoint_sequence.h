/* Checkpoint requests wait for a safe moment, force a save or save during a cutscene. */

#ifndef CHECKPOINT_SEQUENCE_H
#define CHECKPOINT_SEQUENCE_H

// Each stage above idle is a kind of checkpoint request. Higher stages supersede lower ones.
// sequence_start_stage in hs_game_evaluators.cpp
// resets the timer and safe check count only when it raises the stage.
enum
{
	_checkpoint_stage_idle = 0,
	_checkpoint_stage_timed,
	_checkpoint_stage_wait_until_safe,
	_checkpoint_stage_forced,
	_checkpoint_stage_cutscene
};

/* Reserves space in the game state for the tick of the last checkpoint. */
void checkpoint_sequence_allocate(void);

/* Forgets the last checkpoint and cancels a pending one at the start of a map. */
void checkpoint_sequence_reset(void);

/* Tests whether a checkpoint is safe. The cooldown includes the tick exactly ten seconds after a save.
   Clears blocking_object_index to NONE and records the first obstacle if the check identifies an object. */
bool __fastcall checkpoint_can_save(void);

/* Advances a pending checkpoint request by one tick and asks for the save when the conditions allow it.
   Ordinary saves need three consecutive safe checks about a third of a second apart.
   Timed requests expire after eight seconds. Wait-until-safe requests keep trying.
   Forced and cutscene saves skip safety checks but a revert cancels them.
   During a cutscene only a cutscene save proceeds, without healing players or restarting the cooldown. */
void __fastcall checkpoint_sequence_update(void);

#endif
