// @flags /O1 /Oi /Gr
// Each asynchronous save keeps a copy of the profile in the request until the write finishes.

#include "base_definitions.h"
#include "saved_game_file_tasks.h"
#include <string.h>
#include "saved_game_profile_writer.h"
#include "saved_game_progress.h"
#include "saved_game_request_release.h"
#include "player_profile_storage.h"

class c_saved_game_request_group;
struct s_player_profile;
struct s_player_profile_settings;
struct s_storage_request;

// If allocation fails, the game saves synchronously. A standalone save also retries
// synchronously if the write fails to start. Otherwise its progress screen handles cleanup.
// Grouped saves leave cleanup to the batch even when the write fails to start.
// @retail 0x2153dd
void __stdcall player_game_store_profile(long controller, long file_index, s_player_profile_settings *settings, long slots)
{
    s_storage_request *request = saved_game_request_allocate((c_saved_game_request_group *)slots, true);
    if (request)
    {
        s_player_profile *profile_copy = (s_player_profile *)((byte *)request + 0x114);
        memcpy(profile_copy, settings, 0x1e0);
        if (player_profile_store_async(profile_copy, file_index, (s_saved_game_file_task *)request))
        {
            if (!slots)
                saved_game_show_progress(controller, request, 0x15000715);
        }
        else if (!slots)
        {
            saved_game_request_free(request);
            request = NULL;
        }
    }
    if (!request)
        player_profile_store(file_index, (s_player_profile *)settings);
}
