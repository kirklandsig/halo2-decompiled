/* Saves a player's profile in the background. The request keeps a copy of the profile until the write finishes. */

#ifndef SAVED_GAME_PROFILE_WRITER_H
#define SAVED_GAME_PROFILE_WRITER_H

struct s_player_profile_settings;

/* Saves a copy of one full profile from settings. request_group is the address of a c_saved_game_request_group,
   or zero for a single save. A single save shows progress when queued and retries synchronously if queuing
   fails. A batch with a free slot keeps the request even if queuing fails. Nobody frees a request that finds
   the batch full. Allocation failure always uses a synchronous save. */
void __stdcall player_game_store_profile(
	long controller, long file_index, s_player_profile_settings *settings, long request_group);

#endif
