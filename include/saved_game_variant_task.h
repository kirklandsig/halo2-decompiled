/* Game variants pass through validation before the storage task writes the name and settings together. */

#ifndef SAVED_GAME_VARIANT_TASK_H
#define SAVED_GAME_VARIANT_TASK_H

struct s_game_variant;
struct s_saved_game_file_task;

/* Queues the write of a variant and returns whether it was queued. First replaces an invalid variant with
   Slayer defaults in place. The worker reads variant and updates task, so both must stay valid until the write
   finishes. A file index of NONE succeeds without touching either. */
bool __fastcall game_variant_store_async(
	long file_index, s_game_variant *variant, s_saved_game_file_task *task);

#endif
