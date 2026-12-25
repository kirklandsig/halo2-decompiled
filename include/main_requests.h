/* Requests made during play can stop the current frame's game ticks. */

#ifndef MAIN_REQUESTS_H
#define MAIN_REQUESTS_H

#include "base_definitions.h"

/* The tick loop checks this before each tick. Pending game requests and frames reserved for loading
   textures or geometry stop the remaining ticks for this frame. */
bool __fastcall main_has_pending_request(void);

/* A restart stays pending while the game is paused or no game is running. */
void __fastcall main_perform_level_restart(void);

/* A required map check rejects the revert if the next map is missing, queued or still copying. */
bool __fastcall main_start_player_revert(void);

/* A load error requests an unload with no replacement map. The session manager resets if a game (state 3)
   or a match (state 8) is in progress. */
void __fastcall main_request_map_unload(void);

/* Before another program starts, the game cancels any active map copy and waits for storage to go idle.
   Result 2 marks cancellation and state 0x11 starts cleanup. */
void __fastcall main_finish_background_work(void);

/* In a campaign, the save sound and the message for every local player precede the checkpoint write. The
   next pass writes it if the game is still running. */
void __fastcall main_request_checkpoint_save(void);

/* If field_0_3 names a valid BSP, it replaces the pending destination. Requesting the current BSP cancels
   a pending switch and gives the first local campaign player the usual completion message. */
void __fastcall main_ask_to_change_bsp(short field_0_3);

/* Repeated requests share one profile save and one notice for the first local campaign player. */
void __fastcall main_request_profile_save(void);

/* The game alternates between two checkpoint slots. In a campaign the completion message replaces the save
   notice for every active local player. */
void __fastcall main_perform_checkpoint_save(void);

/* Only changed profiles are written. The first local campaign player gets the completion message. */
void __fastcall main_perform_profile_save(void);

/* The menu tries the intro only if the loading screen has left the request pending. */
bool __fastcall main_play_intro_movie(void);

extern bool g_main_map_change_pending;
extern bool g_main_map_unload_requested;
extern dword g_main_map_change_request_time;
extern long g_texture_cache_wait_frame_count;
extern char g_launch_argument_string[8];

#endif
