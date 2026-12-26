/* The game copies maps from disc to the utility drive ahead of play. A level that needs an unfinished copy
   waits with a movie or a progress screen. */

#ifndef LOADING_H
#define LOADING_H

#include "map_types.h"

extern char const *g_map_shared_path;
extern char const *g_map_campaign_shared_path;
extern char const *g_map_main_menu_path;
extern char const *g_map_introduction_path;
extern char const *g_loading_awaited_map_name;  /* NULL outside a wait. */

/* Requests the next missing map or changes the priority of the introduction. */
void __fastcall map_load_request_update(void);

#if GAME_BUILD
/* Advances the copy once per frame. In the main menu or before a scenario loads, finishing a piece of
   map data can start the next piece in the same frame. */
void map_copy_advance_for_picture(void);
#endif

/* A queued map keeps the copier busy even between transfers. */
bool __fastcall map_copy_is_idle(void);

/* Uses e_map_request_mode. Background and soon requests return immediately. Other modes wait for the copy. Only
   _map_request_wait_required returns false on failure. */
bool __stdcall map_request_and_wait(char const *map_name, long mode);

/* Returns an e_map_copy_state. Queued maps and copies in progress both count as pending. */
long __fastcall map_location_progress_get(char const *map_name);

/* Returns false if there is no next campaign map, it is cached or three copies have failed.
   A missing map counts as pending even before it enters the queue. */
bool __fastcall campaign_next_map_is_pending(void);

#endif
