/* Requests that the main loop carries out at the start of a frame: map changes, restarts, reverts to a checkpoint,
   checkpoint and profile saves, and switches of the structure BSP, a section of the map that loads as a whole.
   Pending requests can cut a frame's game ticks short. This file also declares the opening movie,
   the demo launch check and the cleanup before another program starts. */

#ifndef MAIN_REQUESTS_H
#define MAIN_REQUESTS_H

#include "base_definitions.h"

enum { k_launch_argument_capacity = 8 };

extern bool g_main_map_change_pending;  /* A map load or unload waits for the main loop. */
extern bool g_main_map_unload_requested;  /* The pending change is an unload with no map to follow. */
extern dword g_main_map_change_request_time;  /* Request time in milliseconds from GetTickCount. Nothing reads it. */
extern long g_texture_cache_wait_frame_count;  /* Frames left to wait for textures.
   Outside multiplayer, resource_loading_start_requested_waits sets this to 3 for a requested structure or full wait. */
extern char g_launch_argument_string[k_launch_argument_capacity];

/* Returns true if game_loop_run_ticks should skip the rest of this frame's ticks. The reason is a pending map
   change, BSP switch, restart, revert, save or quit to the menu, or a wait for textures or geometry. A pending
   core load, which restores the game's memory from a file, does not give this result by itself.
   While the result is true, player_control_build_action also drops player input except a new confirm press. */
bool __fastcall main_has_pending_request(void);

/* Tries to restart a running game unless its clock is active and paused.
   This function clears the request only when it attempts a restart, even if the attempt fails. */
void __fastcall main_perform_level_restart(void);

/* Turns the player's request to go back to a checkpoint into a pending revert if the cutscene allows it.
   Clears the player's request in any case and returns true if it schedules a revert.
   The cutscene can forbid a revert or block it while the next campaign map is pending.
   That map is pending until its copy is in the cache or has failed three times, even before the copy is queued.
   Without a next map nothing is pending.
   An accepted revert asks the later restore to keep ordinary music and loops with separate front and
   rear effect levels playing and to stop cinematic music. That restore can still reject the checkpoint
   and request a map restart. */
bool __fastcall main_start_player_revert(void);

/* Records a load error and requests an unload without a replacement map.
   Resets the initialized session manager during a game or match. */
void __fastcall main_request_map_unload(void);

/* Marks any active map copy for cleanup and waits for saved game storage to go idle before launching
   another program. It does not wait for the map copy to finish cleanup. */
void __fastcall main_finish_background_work(void);

/* Requests a checkpoint for the next pass. A map change or player revert can cancel it.
   In a campaign, clears HUD messages and requests the save sound if defined
   and a saving notice for each active local player. */
void __fastcall main_request_checkpoint_save(void);

/* Requests a BSP switch, replacing any pending destination. Invalid indices do nothing.
   Requesting the current BSP cancels a pending switch. In a campaign, starting or canceling
   clears HUD messages and requests a start or completion notice for the first local player. */
void __fastcall main_ask_to_change_bsp(short bsp_index);

/* Requests a profile save unless one is pending. In a running campaign, a new request
   clears HUD messages and requests a saving notice for the first local player. */
void __fastcall main_request_profile_save(void);

/* Starts a write to the other checkpoint slot if the game is running and clears the request.
   The write can go on in the background. The caller must supply a current game. In a campaign, each
   active local player gets a completion notice request regardless of the write's status. */
void __fastcall main_perform_checkpoint_save(void);

/* Tries to save changed profiles in signed-in slots with file indices and clears the request.
   Unsaved flags stay set. A running campaign requests a completion notice for the first
   local player regardless of success. */
void __fastcall main_perform_profile_save(void);

/* Consumes an intro request and returns true if the menu must wait for a movie.
   No request or an exact "xdemo" argument gives false, even during playback. Case is ignored but
   a trailing space counts.
   Otherwise tries the intro if needed and returns whether a movie is active afterward. */
bool __fastcall main_play_intro_movie(void);

/* Checks for a demo launch and always returns true. A title launch with the payload "XDEMOS"
   appends as much of "xdemo " as fits in the launch arguments. The trailing space matters
   because main_play_intro_movie tests for "xdemo". */
bool __fastcall launch_data_check_demo(void);

#endif
