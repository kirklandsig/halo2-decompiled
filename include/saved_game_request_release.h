/* Releases save requests to the interface memory pool and reduces the count of outstanding requests. */

#ifndef SAVED_GAME_REQUEST_RELEASE_H
#define SAVED_GAME_REQUEST_RELEASE_H

/* Frees the request in the interface memory pool and decreases the outstanding count.
   Does nothing for NULL. Does not wait for a write. */
void __stdcall saved_game_request_free(void *request);

#endif
