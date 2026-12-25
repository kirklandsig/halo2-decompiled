/* Game variants pass through validation before the storage task writes the name and settings together. */

#ifndef SAVED_GAME_VARIANT_TASK_H
#define SAVED_GAME_VARIANT_TASK_H

struct s_game_variant;
struct s_saved_game_file_task;

/* A file index of NONE succeeds without validating the variant or starting a task. */
bool __fastcall game_variant_store_async(
	long file_index, s_game_variant *variant, s_saved_game_file_task *task);

#endif
