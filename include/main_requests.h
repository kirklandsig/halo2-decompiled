/* The main loop handles map changes, restarts, reverts, checkpoint and profile saves, and the opening movie.
   Pending requests can cut a frame's game ticks short. A structure BSP is a section of the map that loads
   as a whole. This file also declares the demo launch check and the cleanup before another program starts. */

#ifndef MAIN_REQUESTS_H
#define MAIN_REQUESTS_H

#include "base_definitions.h"

enum { k_launch_argument_capacity = 8 };

extern bool g_main_map_change_pending;
extern bool g_main_map_unload_requested;
extern dword g_main_map_change_request_time;  /* System time in milliseconds. */
extern long g_texture_cache_wait_frame_count;
extern char g_launch_argument_string[k_launch_argument_capacity];

/* Returns true if game_loop_run_ticks should skip the rest of this frame's ticks. The reason is a pending map
   change, BSP switch, restart, revert, save or quit to the menu, or a wait for textures or geometry. A pending
   core load, which restores the game's memory from a file, does not give this result by itself. */
bool __fastcall main_has_pending_request(void);

/* Restarts a running game unless its clock is active and paused. Otherwise leaves the request pending. */
void __fastcall main_perform_level_restart(void);

/* Checks the player's request and returns true if it schedules a revert.
   The cutscene must allow the revert. If it requires a check of the next campaign map,
   the check rejects the request while the map is pending. The map stops being pending
   when it is cached or three copy attempts fail.
   A missing map counts as pending even before its copy enters the queue.
   The player request is always cleared. An accepted request keeps ordinary music and looping sounds
   whose class uses separate front and rear effect levels. It drops cinematic music. */
bool __fastcall main_start_player_revert(void);

/* Records a load error and requests an unload without a replacement map. Resets the session manager during a
   game or match. */
void __fastcall main_request_map_unload(void);

/* Marks any active map copy for cleanup and waits for saved game storage to go idle before launching
   another program. It does not wait for the map copy to finish cleanup. */
void __fastcall main_finish_background_work(void);

/* Requests a checkpoint for the next pass. In a campaign, clears the HUD messages, plays the save sound
   if defined and tells every active local player that the game is saving. */
void __fastcall main_request_checkpoint_save(void);

/* Requests a switch to another BSP, replacing any pending destination. Invalid indices have no effect.
   Requesting the current BSP cancels a pending switch and gives the first local campaign player
   the usual completion message. */
void __fastcall main_ask_to_change_bsp(short bsp_index);

/* Requests a profile save. In a running campaign, the first local player gets a notice that saving has started.
   Repeated requests share the pending save and its notice. */
void __fastcall main_request_profile_save(void);

/* Writes to the other checkpoint slot if the game is running, then clears the request. In a campaign
   every active local player gets the completion message even if the write was skipped. */
void __fastcall main_perform_checkpoint_save(void);

/* Saves changed profiles and clears the pending request.
   In a running campaign, the first local player gets the completion message. */
void __fastcall main_perform_profile_save(void);

/* Consumes a pending intro request and returns true if a movie is playing for the menu to wait on. The launch
   argument "xdemo" skips it. Case is ignored but a trailing space counts. */
bool __fastcall main_play_intro_movie(void);

/* Checks for a demo launch and always returns true. A title launch with the payload "XDEMOS"
   appends as much of "xdemo " as fits in the launch arguments. The trailing space matters
   because main_play_intro_movie tests for "xdemo". */
bool __fastcall launch_data_check_demo(void);

#endif
