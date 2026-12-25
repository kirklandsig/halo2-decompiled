/* Progress screens track a single save or a batch of up to eight requests. */

#ifndef SAVED_GAME_PROGRESS_H
#define SAVED_GAME_PROGRESS_H

#include "base_definitions.h"

class c_saved_game_request_group;
struct s_storage_request;

/* Waits for outstanding saves and frees the request group when the progress screen closes. */
void __stdcall saved_game_batch_on_cleanup(c_saved_game_request_group *slots);

/* Opens a progress screen for a save request in the controller window or the shared window. */
void __fastcall saved_game_show_progress(long controller, s_storage_request *request, long title);

/* Only a running game loop can allocate a request. The display delay starts at allocation. A new request
   starts marked complete so a batch can release it even if no write starts. */
s_storage_request *__stdcall saved_game_request_allocate(c_saved_game_request_group *slots, byte option);

/* The batch message changes after one second. The same display delay applies to single saves. */
long __stdcall saved_game_batch_on_poll(
	c_saved_game_request_group *slots, long *description, real *fraction, long *error);

#endif
