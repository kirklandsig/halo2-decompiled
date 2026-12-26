/* The main loop handles map changes, restarts, checkpoint and profile saves, and the opening movie. Pending
   requests can cut a frame's game ticks short. */

#ifndef MAIN_REQUESTS_H
#define MAIN_REQUESTS_H

#include "base_definitions.h"

enum { k_launch_argument_capacity = 8 };

extern bool g_main_map_change_pending;
extern bool g_main_map_unload_requested;
extern dword g_main_map_change_request_time;  /* System time in milliseconds. */
extern long g_texture_cache_wait_frame_count;
extern char g_launch_argument_string[k_launch_argument_capacity];

/* The tick loop checks this before each tick. Pending game requests and frames reserved for loading
   textures or geometry stop the remaining ticks for this frame. */
bool __fastcall main_has_pending_request(void);

/* A restart stays pending while the game is paused or no game is running. */
void __fastcall main_perform_level_restart(void);

/* Consumes the player request. Returns true and schedules a revert if the cutscene allows it and any required
   wait for the next map is over. */
bool __fastcall main_start_player_revert(void);

/* Records a load error and requests an unload without a replacement map. Resets the session manager during a
   game or match. */
void __fastcall main_request_map_unload(void);

/* Cancels any active map copy and waits for saved game storage to go idle before launching another program. */
void __fastcall main_finish_background_work(void);

/* In a campaign, the save sound and the message for every local player precede the checkpoint write. The
   next pass writes it if the game is still running. */
void __fastcall main_request_checkpoint_save(void);

/* If bsp_index names a valid BSP, it replaces the pending destination. Requesting the current BSP cancels
   a pending switch and gives the first local campaign player the usual completion message. */
void __fastcall main_ask_to_change_bsp(short bsp_index);

/* Repeated requests share one profile save and one notice for the first local campaign player. */
void __fastcall main_request_profile_save(void);

/* The game alternates between two checkpoint slots. In a campaign the completion message replaces the save
   notice for every active local player. */
void __fastcall main_perform_checkpoint_save(void);

/* Only changed profiles are written. The first local campaign player gets the completion message. */
void __fastcall main_perform_profile_save(void);

/* Consumes a pending intro request and returns true if a movie is playing for the menu to wait on. The launch
   argument "xdemo" skips it. Case is ignored but a trailing space counts. */
bool __fastcall main_play_intro_movie(void);

#endif
