// @flags /O2 /Ob1 /Gr
#include "base_definitions.h"
#include "game_variant_validation.h"
#include "saved_game_file_tasks.h"

bool game_variant_validate_or_reset(s_game_variant *arg_0);
bool saved_game_file_write_async(long arg_0, wchar_t const *arg_1, void *arg_2, dword arg_3, s_saved_game_file_task *arg_4);

// Validates and starts saving a variant asynchronously, returning success without a task for a missing index.
// @retail 0x212f10
bool game_variant_store_async(long arg_0, s_game_variant *arg_1, s_saved_game_file_task *arg_2)
{
    (void)&arg_2;
    bool local_0 = true;
    if (arg_0 != NONE)
    {
        game_variant_validate_or_reset(arg_1);
        local_0 = saved_game_file_write_async(arg_0, arg_1->name, arg_1, sizeof(*arg_1), arg_2);
    }
    return local_0;
}
