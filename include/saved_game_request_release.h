/* Save requests use the interface memory pool. */

#ifndef SAVED_GAME_REQUEST_RELEASE_H
#define SAVED_GAME_REQUEST_RELEASE_H

/* Returns a non-null request to the pool and decreases the outstanding count. Does not wait for a write. */
void __stdcall saved_game_request_free(void *request);

#endif
