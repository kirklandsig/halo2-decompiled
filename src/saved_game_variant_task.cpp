// @flags /O2 /Ob1 /Gr
// Game variants pass through validation before the storage task writes the name and settings together.

#include "base_definitions.h"
#include "game_variant_validation.h"
#include "saved_game_file_tasks.h"

bool game_variant_validate_or_reset(s_game_variant *variant);
bool saved_game_file_write_async(long file_index, wchar_t const *display_name, void *buffer, dword size, s_saved_game_file_task *task);

// A file index of NONE succeeds without validating the variant or starting a task.
// @retail 0x212f10
bool game_variant_store_async(long file_index, s_game_variant *variant, s_saved_game_file_task *task)
{
    (void)&task;
    bool succeeded = true;
    if (file_index != NONE)
    {
        game_variant_validate_or_reset(variant);
        succeeded = saved_game_file_write_async(file_index, variant->name, variant, sizeof(*variant), task);
    }
    return succeeded;
}
