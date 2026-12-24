// @flags /O1 /Oi /Gr
#include "base_definitions.h"
#include "saved_game_file_tasks.h"
#include <string.h>

class c_saved_game_request_group;
struct s_player_profile;
struct s_player_profile_settings;
struct s_storage_request;

s_storage_request *__stdcall saved_game_request_allocate(c_saved_game_request_group *arg_0, byte arg_1);
void __stdcall saved_game_request_free(void *arg_0);
void saved_game_show_progress(long arg_0, s_storage_request *arg_1, long arg_2);
bool player_profile_store(long arg_0, s_player_profile *arg_1);
bool player_profile_store_async(s_player_profile *arg_0, long arg_1, s_saved_game_file_task *arg_2);

// Copies a player profile into a save request and falls back to a synchronous save if no request remains.
// @retail 0x2153dd
void __stdcall player_game_store_profile(long arg_0, long arg_1, s_player_profile_settings *arg_2, long arg_3)
{
    s_storage_request *local_0 = saved_game_request_allocate((c_saved_game_request_group *)arg_3, true);
    if (local_0)
    {
        s_player_profile *local_1 = (s_player_profile *)((byte *)local_0 + 0x114);
        memcpy(local_1, arg_2, 0x1e0);
        if (player_profile_store_async(local_1, arg_1, (s_saved_game_file_task *)local_0))
        {
            if (!arg_3)
                saved_game_show_progress(arg_0, local_0, 0x15000715);
        }
        else if (!arg_3)
        {
            saved_game_request_free(local_0);
            local_0 = NULL;
        }
    }
    if (!local_0)
        player_profile_store(arg_1, (s_player_profile *)arg_2);
}
