// @flags /O1 /Oi /Gr
// Saves a player's profile in the background, on its own or as part of a batch.
// Each asynchronous save keeps a copy of the profile in the request until the write finishes.

#include "base_definitions.h"
#include "saved_game_file_tasks.h"
#include <string.h>
#include "saved_game_profile_writer.h"
#include "saved_game_progress.h"
#include "saved_game_request_release.h"
#include "player_profile_storage.h"

#define k_saving_profile_title 0x15000715

// Saves a copy of the profile through a progress screen of its own or a batch, the c_saved_game_request_group at
// the address in request_group. The screen or the batch frees the request.
// If no request can be allocated, the game saves synchronously. A save on its own also does so if the write
// fails to start. A batch keeps the request even then. A full batch leaves the request to nobody, but quitting,
// the only user of a batch, fills at most five of its eight slots.
// @retail 0x2153dd
void __stdcall player_game_store_profile(long controller, long file_index, s_player_profile_settings *settings,
	long request_group)
{
	s_storage_request *request = saved_game_request_allocate((c_saved_game_request_group *)request_group,
		_storage_request_profile);
	if (request)
	{
		s_player_profile *profile_copy = (s_player_profile *)request->data;
		memcpy(profile_copy, settings, sizeof(*profile_copy));
		if (player_profile_store_async(profile_copy, file_index, (s_saved_game_file_task *)request))
		{
			if (!request_group)
				saved_game_show_progress(controller, request, k_saving_profile_title);
		}
		else if (!request_group)
		{
			saved_game_request_free(request);
			request = NULL;
		}
	}
	if (!request)
		player_profile_store(file_index, (s_player_profile *)settings);
}
