// @flags /O1 /Oi /Gr
#include "base_definitions.h"
#include "game_variant_validation.h"
#include "saved_game_file_tasks.h"
#include <string.h>

class c_saved_game_request_group;
struct s_storage_request;
s_storage_request *__stdcall saved_game_request_allocate(c_saved_game_request_group *arg_0, byte arg_1);
void __stdcall saved_game_request_free(void *arg_0);
void saved_game_show_progress(long arg_0, s_storage_request *arg_1, long arg_2);
bool game_variant_store_async(long arg_0, s_game_variant *arg_1, s_saved_game_file_task *arg_2);
bool game_variant_store(s_game_variant *arg_0, long arg_1);

// Copies a game variant into a save request and falls back to a synchronous save if no request remains.
// @retail 0x215367
void __stdcall saved_game_store_variant(long arg_0, long arg_1, void *arg_2, long arg_3)
{
    s_storage_request *local_0 = NULL;
    s_storage_request *local_2 = saved_game_request_allocate((c_saved_game_request_group *)arg_3, 2);
    local_0 = local_2;
    if (local_2)
    {
        s_game_variant *local_1 = (s_game_variant *)((byte *)local_2 + 0x114);
        memcpy(local_1, arg_2, sizeof(*local_1));
        if (game_variant_store_async(arg_1, local_1, (s_saved_game_file_task *)local_2))
        {
            if (!arg_3)
                saved_game_show_progress(arg_0, local_2, 0x13000714);
        }
        else if (!arg_3)
        {
            saved_game_request_free(local_2);
            local_0 = NULL;
        }
    }
    if (!local_0)
        game_variant_store((s_game_variant *)arg_2, arg_1);
}
