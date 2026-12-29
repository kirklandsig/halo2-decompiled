/* Releases save requests to the interface memory pool and reduces the count of outstanding requests. */

#ifndef SAVED_GAME_REQUEST_RELEASE_H
#define SAVED_GAME_REQUEST_RELEASE_H

struct s_storage_request; /* saved_game_progress.h */

/* Frees a save request in the interface memory pool and decreases the outstanding count. Does nothing for NULL.
   Does not wait for a write, so the caller must first make sure that no write still uses the request. */
void __stdcall saved_game_request_free(s_storage_request *request);

#endif
