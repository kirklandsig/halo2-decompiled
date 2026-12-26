/* Game variants pass through validation before the storage task writes the name and settings together. */

#ifndef SAVED_GAME_VARIANT_TASK_H
#define SAVED_GAME_VARIANT_TASK_H

struct s_game_variant;
struct s_saved_game_file_task;

/* A file index of NONE succeeds without touching variant or task. Otherwise replaces an invalid variant
   with Slayer defaults in place and returns whether the write was queued. Keep variant and task alive
   until the write finishes. */
bool __fastcall game_variant_store_async(
	long file_index, s_game_variant *variant, s_saved_game_file_task *task);

#endif
