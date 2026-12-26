/* The game copies maps from disc to the utility drive ahead of play. */

#ifndef LOADING_H
#define LOADING_H

#include "map_types.h"

/* A copy_only request applies only to a missing map. Other requests can change the priority of a queued or
   active copy. */
void __fastcall map_load_request_update(void);

#if GAME_BUILD
/* The copy's step for one picture. In the menus the step that ends a piece of data asks for the next one. */
void map_copy_advance_for_picture(void);
#endif

/* A queued map keeps the copier busy even between transfers. */
bool __fastcall map_copy_is_idle(void);

/* Asks for the copy of a map as the e_map_request_mode says. False is for a map that was waited for in vain. */
bool __stdcall map_request_and_wait(char const *map_name, long mode);

/* Returns an e_map_copy_state. */
long __fastcall map_location_progress_get(char const *map_name);

/* A missing map counts as pending even before it enters the queue. Three failed copies end the wait. */
bool __fastcall campaign_next_map_is_pending(void);

extern char const *g_map_shared_path;
extern char const *g_map_campaign_shared_path;
extern char const *g_map_main_menu_path;
extern char const *g_map_introduction_path;
extern char const *g_loading_awaited_map_name;

#endif
