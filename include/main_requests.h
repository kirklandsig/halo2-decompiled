/* The main loop handles map changes, restarts, checkpoint and profile saves, and the opening movie. Pending
   requests can cut a frame's game ticks short. A structure BSP is a section of the map that loads as a whole. */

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

/* Always clears the player request. Returns true and schedules a revert if the cutscene allows it and any
   required wait for the next map is over. An accepted request keeps revert sounds and drops cinematic music. */
bool __fastcall main_start_player_revert(void);

/* Records a load error and requests an unload without a replacement map. Resets the session manager during a
   game or match. */
void __fastcall main_request_map_unload(void);

/* Cancels any active map copy and waits for saved game storage to go idle before launching another program. */
void __fastcall main_finish_background_work(void);

/* Requests a checkpoint for the next pass. In a campaign, clears the HUD messages, plays the save sound
   if defined and tells every active local player that the game is saving. */
void __fastcall main_request_checkpoint_save(void);

/* If bsp_index names a valid BSP, it replaces the pending destination. Requesting the current BSP cancels
   a pending switch and gives the first local campaign player the usual completion message. */
void __fastcall main_ask_to_change_bsp(short bsp_index);

/* Repeated requests share one profile save and one notice for the first local campaign player. */
void __fastcall main_request_profile_save(void);

/* Writes to the other checkpoint slot if the game is running, then clears the request. In a campaign
   every active local player gets the completion message even if the write was skipped. */
void __fastcall main_perform_checkpoint_save(void);

/* Only changed profiles are written. The first local campaign player gets the completion message. */
void __fastcall main_perform_profile_save(void);

/* Consumes a pending intro request and returns true if a movie is playing for the menu to wait on. The launch
   argument "xdemo" skips it. Case is ignored but a trailing space counts. */
bool __fastcall main_play_intro_movie(void);

/* A title launch with the payload "XDEMOS" appends as much of "xdemo " as fits in the launch
   arguments. The trailing space matters because main_play_intro_movie tests for "xdemo".
   Always returns true. */
bool __fastcall launch_data_check_demo(void);

#endif
