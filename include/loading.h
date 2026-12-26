/* The game copies maps from disc to the utility drive, a part of the hard disk, ahead of play. A level that needs
   an unfinished copy waits with a movie or a progress screen. */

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
/* Advances the map copy for this frame. In the main menu or before a scenario loads, a second step can
   start the next piece of map data in the same frame that the last one finishes. */
void map_copy_advance_for_picture(void);
#endif

/* Returns true if no map is being copied or queued. A queued map keeps the copier busy even between transfers. */
bool __fastcall map_copy_is_idle(void);

/* Requests a map copy with the urgency of an e_map_request_mode and returns true unless a required copy
   fails. Background and soon requests return true immediately, even if the copier refuses them. Other
   modes wait for the copy. Only _map_request_wait_required returns false on failure. */
bool __stdcall map_request_and_wait(char const *map_name, long mode);

/* Returns an e_map_copy_state. Queued maps and copies in progress both count as pending. */
long __fastcall map_location_progress_get(char const *map_name);

/* Returns whether the next campaign map still has to be copied. This is false if there is no such map, it is cached
   or three copies have failed. A missing map counts as pending even before it enters the queue. */
bool __fastcall campaign_next_map_is_pending(void);

#endif
