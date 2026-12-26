// @flags /O2 /Ob1 /Gr
// Queues the write of a game variant (the rules of a multiplayer game), after a check of its settings.
// If validation replaces the variant with default Slayer settings, the task saves that replacement.

#include "base_definitions.h"
#include "game_variant_validation.h"
#include "saved_game_file_tasks.h"
#include "saved_game_variant_task.h"
#include "saved_game_file_writes.h"

// Validates the variant in place, queues the write of its name and settings and returns whether that worked.
// A file index of NONE succeeds without validating the variant or starting a task.
// @retail 0x212f10
bool game_variant_store_async(long file_index, s_game_variant *variant, s_saved_game_file_task *task)
{
	// Taking the address keeps the argument on the stack, to match the original's code.
	(void)&task;
	bool succeeded = true;
	if (file_index != NONE)
	{
		game_variant_validate_or_reset(variant);
		succeeded = saved_game_file_write_async(file_index, variant->name, variant, sizeof(*variant), task);
	}
	return succeeded;
}
