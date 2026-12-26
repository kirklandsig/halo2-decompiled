/* Each asynchronous save keeps a copy of the profile in the request until the write finishes. */

#ifndef SAVED_GAME_PROFILE_WRITER_H
#define SAVED_GAME_PROFILE_WRITER_H

struct s_player_profile_settings;

/* Copies one full profile from settings. slots is the address of a c_saved_game_request_group, or zero for
   a single save. A single save shows progress when queued and retries synchronously if queuing fails.
   A batch keeps its requests even on failure. Allocation failure always uses a synchronous save. */
void __stdcall player_game_store_profile(
	long controller, long file_index, s_player_profile_settings *settings, long slots);

#endif
