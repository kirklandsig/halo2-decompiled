// @flags /O1 /Gr
// Makes the requests of background saves and shows their progress. A progress screen tracks a single save or a
// batch, which is a c_saved_game_request_group of up to eight requests.
// Closing a screen waits for unfinished saves before releasing their memory.

#include "base_definitions.h"
#include "globals.h"
#include "saved_game_progress.h"
#include "saved_game_storage.h"
#include "screen_widgets.h"
#include "progress_screen.h"
#include "async.h"
#include "saved_game_request_release.h"
#include "ui_heap_release_block.h"
#include "profile_selection_callbacks.h"
#include "game_loop_status.h"
#include "player_slot_state.h"
#include "user_interface_allocator.h"

enum
{
	// A save that misses the first deadline must wait until the second to close the screen.
	k_quick_save_limit_ms = 500,
	k_progress_finish_time_ms = 3000,
	k_batch_message_change_ms = 1000
};

/* String IDs of the messages on the progress screen. A batch changes its message after
   k_batch_message_change_ms. */
#define k_saving_message 0x13000159
#define k_batch_first_message 0x15000717
#define k_batch_later_message 0x14000718

// Waits for outstanding saves and frees the request group when the progress screen closes.
// @retail 0x215641
void __stdcall saved_game_batch_on_cleanup(c_saved_game_request_group *group)
{
	group->~c_saved_game_request_group();
	user_interface_memory_pool_return_block(group);
}

// @retail 0x21566f deleting c_saved_game_request_group

// Waits for each remaining save in the batch to finish before freeing its request.
// @retail 0x215513
__stdcall c_saved_game_request_group::~c_saved_game_request_group()
{
	for (long i = 0; i < k_saved_game_batch_size; i++)
	{
		if (entries[i])
		{
			async_wait_until_done(&entries[i]->done, true);
			saved_game_request_free(entries[i]);
			entries[i] = NULL;
		}
	}
}

// Stores a save request in the first free slot of the batch, if one is available.
// @retail 0x215541
void c_saved_game_request_group::saved_game_batch_add_request(void *request)
{
	for (long i = 0; i < k_saved_game_batch_size; i++)
	{
		if (!entries[i])
		{
			entries[i] = (s_storage_request *)request;
			break;
		}
	}
}

// Frees every completed request, including those of failed saves, and returns 1 if no save is left to finish.
// Nothing tells the caller which saves failed.
// @retail 0x215561
long c_saved_game_request_group::saved_game_batch_is_done(void)
{
	long result = 1;
	for (long i = 0; i < k_saved_game_batch_size; i++)
	{
		if (entries[i])
		{
			if (entries[i]->done)
			{
				saved_game_request_free(entries[i]);
				entries[i] = NULL;
			}
			else
			{
				result = 0;
			}
		}
	}
	return result;
}

// Returns 1 if the progress screen may close, given the time since the start of the request or batch.
// It may close within k_quick_save_limit_ms. After that it stays until k_progress_finish_time_ms have passed.
// @retail 0x215651
long __stdcall saved_game_progress_can_finish(dword elapsed_ms)
{
	long result;
	if (elapsed_ms > k_quick_save_limit_ms && elapsed_ms < k_progress_finish_time_ms)
		result = 0;
	else
		result = 1;
	return result;
}

#if !GAME_BUILD // The port reads this clock from the window manager.
extern dword g_window_manager_time_ms;
#endif

// Returns 1 and the save's result to the progress screen once a single save is done and the screen may close.
// Until then returns 0 and the message to show.
// A successful write overrides the error code the request started with.
// @retail 0x215593
long __stdcall saved_game_request_on_poll(void *context, long *description, real *fraction, long *error)
{
	long result;
	s_storage_request *request = (s_storage_request *)context;
	if (request->done && (byte)saved_game_progress_can_finish(g_window_manager_time_ms - request->started))
	{
		if (request->succeeded)
			*error = _saved_game_error_none;
		else
			*error = request->error;
		result = 1;
	}
	else
	{
		result = 0;
		*description = k_saving_message;
	}
	return result;
}

// Waits for a single save to finish and frees its request when the progress screen runs cleanup.
// @retail 0x2155dc
void __stdcall saved_game_request_on_cleanup(void *context)
{
	async_wait_until_done(&((s_storage_request *)context)->done, true);
	saved_game_request_free(context);
}

// Opens a progress screen for a save request in the controller window or the shared window.
// The screen takes ownership of the request.
// @retail 0x2154cd
void saved_game_show_progress(long controller, s_storage_request *request, long title)
{
	request->controller = (char)controller;
	long window_slot;
	if (game_loop_running() && g_current_game->game_type == _game_loop_state_main_menu)
		window_slot = k_window_channel_shared_window;
	else
		window_slot = controller_get_window_index(controller);
	progress_screen_show(window_slot, 1 << controller, title, saved_game_request_on_poll,
		saved_game_request_on_cleanup, request);
}

// Allocates a save request, adds it to the batch if there is one with a free slot and returns it. Returns NULL
// outside the game loop or if allocation fails. A single save's display delay starts here.
// Queueing work clears done. Until then it stays set so a batch can release a request that never starts.
// A full batch leaves the new request untracked.
// @retail 0x215454
s_storage_request *__stdcall saved_game_request_allocate(c_saved_game_request_group *group, byte kind)
{
	s_storage_request *request = NULL;
	if (game_loop_running())
	{
		request = (s_storage_request *)user_interface_memory_allocate(sizeof(s_storage_request));
		if (request)
		{
			g_saved_game_request_count++;
			request->done = true;
			request->succeeded = false;
			request->error = _saved_game_error_failed;
			request->kind = kind;
			request->started = g_window_manager_time_ms;
		}
		if (group && request)
			group->saved_game_batch_add_request(request);
	}
	return request;
}

// Sets the batch's progress message and returns 1 when all saves are done and the screen may close, otherwise 0.
// The clock starts when the group is created and uses the same closing deadlines as a single save.
// @retail 0x2155f4
long __stdcall saved_game_batch_on_poll(c_saved_game_request_group *group, long *description, real *fraction,
	long *error)
{
	// Keep the batch pointer in its stack slot for both reads.
	c_saved_game_request_group *const *group_reference = &group;
	long result = 0;
	bool done = (*group_reference)->saved_game_batch_is_done() == 1;
	dword elapsed_ms = g_window_manager_time_ms - (*group_reference)->start_time;
	if (done && (byte)saved_game_progress_can_finish(elapsed_ms))
		result = 1;
	*description = elapsed_ms > k_batch_message_change_ms ? k_batch_later_message : k_batch_first_message;
	return result;
}
