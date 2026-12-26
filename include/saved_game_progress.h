/* Progress screens track a single save or a batch of up to eight requests. */

#ifndef SAVED_GAME_PROGRESS_H
#define SAVED_GAME_PROGRESS_H

#include "base_definitions.h"
#include "layout_checks.h"

class c_saved_game_request_group;

/* What a storage request saves. Nothing reads it. */
enum e_storage_request_kind
{
	_storage_request_campaign = 0,
	_storage_request_profile = 1,
	_storage_request_variant = 2
};

/* A save in the background. It begins with the fields of a s_saved_game_file_task and keeps a copy of the
   profile or variant until the write finishes. */
struct s_storage_request
{
	bool done;
	byte unknown01;
	bool succeeded;
	byte unknown03;
	/* e_saved_game_error */
	long result;
	byte unknown008[0x10c - 8];
	char controller;
	/* e_storage_request_kind */
	byte option;
	byte unknown10e[2];
	dword started;
	byte data[0x1e0];
};
CHECK_OFFSET(s_storage_request, succeeded, 2);
CHECK_OFFSET(s_storage_request, controller, 0x10c);
CHECK_OFFSET(s_storage_request, data, 0x114);
CHECK_SIZE(s_storage_request, 0x2f4);

/* Waits for outstanding saves and frees the request group when the progress screen closes. */
void __stdcall saved_game_batch_on_cleanup(c_saved_game_request_group *slots);

/* Opens a progress screen for a save request in the controller window or the shared window. */
void __fastcall saved_game_show_progress(long controller, s_storage_request *request, long title);

/* Only a running game loop can allocate a request. The display delay starts at allocation. A new request
   starts marked complete so a batch can release it even if no write starts. */
s_storage_request *__stdcall saved_game_request_allocate(c_saved_game_request_group *slots, byte kind);

/* The batch message changes after one second. The same display delay applies to single saves. */
long __stdcall saved_game_batch_on_poll(
	c_saved_game_request_group *slots, long *description, real *fraction, long *error);

#endif
