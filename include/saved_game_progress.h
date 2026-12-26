/* Progress screens track a single save or a batch of up to eight requests. */

#ifndef SAVED_GAME_PROGRESS_H
#define SAVED_GAME_PROGRESS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "saved_game_file_tasks.h"
#include "player_profile_storage.h"

/* What a storage request saves. Nothing reads it. */
enum e_storage_request_kind
{
	_storage_request_campaign = 0,
	_storage_request_profile = 1,
	_storage_request_variant = 2
};

/* The progress screen or its batch owns the request. The worker sees the first part as a
   s_saved_game_file_task. data holds a profile or variant copy. A campaign save keeps its checkpoint
   in a separate buffer borrowed from the texture cache. */
struct s_storage_request
{
	bool done;
	byte is_cancellation_requested;
	bool succeeded;
	byte unknown03;
	/* e_saved_game_error */
	long result;
	/* The rest of s_saved_game_file_task holds a path or copy record, followed by progress. */
	byte task_data[sizeof(s_saved_game_file_task) - offsetof(s_saved_game_file_task, path)];
	char controller;  /* set when showing progress for a single request */
	/* e_storage_request_kind */
	byte option;
	byte unknown10e[2];
	dword started;  /* window manager time in milliseconds */
	byte data[sizeof(s_player_profile)];
};
CHECK_OFFSET(s_storage_request, succeeded, 2);
CHECK_OFFSET(s_storage_request, task_data, 8);
CHECK_OFFSET(s_storage_request, controller, sizeof(s_saved_game_file_task));
CHECK_OFFSET(s_storage_request, data, 0x114);
CHECK_SIZE(s_storage_request, 0x2f4);

enum { k_saved_game_batch_size = 8 };

/* The progress screen releases completed entries as it polls and waits for the rest on cleanup. */
class c_saved_game_request_group
{
public:
	__stdcall ~c_saved_game_request_group();
	void saved_game_batch_add_request(void *request);
	long saved_game_batch_is_done(void);
	long start_time;  /* Window manager time in milliseconds. */
	s_storage_request *entries[k_saved_game_batch_size];
};
CHECK_SIZE(c_saved_game_request_group, 0x24);

/* Returns NULL outside the game loop or on allocation failure. Starts the display timer and adds the request to
   slots if supplied and space remains. Starts marked done so cleanup can release it if no write starts. */
s_storage_request *__stdcall saved_game_request_allocate(c_saved_game_request_group *slots, byte kind);

/* Shows one save in the shared window at the main menu or for controller NONE. During play controllers
   0 through 3 use their own windows. title is the message identifier. Cleanup waits for the save and
   frees the request. */
void __fastcall saved_game_show_progress(long controller, s_storage_request *request, long title);

/* Releases finished requests and sets the message, changing it after one second. Returns 1 for an empty batch
   within 500 ms of starting or after at least 3 seconds, otherwise 0. Leaves fraction and error untouched. */
long __stdcall saved_game_batch_on_poll(
	c_saved_game_request_group *slots, long *description, real *fraction, long *error);

/* Waits for outstanding saves and frees the request group when the progress screen closes. */
void __stdcall saved_game_batch_on_cleanup(c_saved_game_request_group *slots);

#endif
