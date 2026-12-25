/* The game copies maps from disc to the utility drive ahead of play. */

#ifndef LOADING_H
#define LOADING_H

/* A copy_only request applies only to a missing map. Other requests can change the priority of a queued or
   active copy. */
void __fastcall map_load_request_update(void);

#if GAME_BUILD
/* The copy's step for one picture. In the menus the step that ends a piece of data asks for the next one. */
void map_copy_advance_for_picture(void);
#endif

/* A queued map keeps the copier busy even between transfers. */
bool __fastcall map_copy_is_idle(void);

/* Modes 0 and 1 request a minimum priority of 0 or 1 and return immediately. */
bool __stdcall map_request_and_wait(char const *map_name, long mode);

/* What map_location_progress_get tells about the copy of a map on the utility drive. A copy has failed after
   three attempts. */
enum e_map_copy_state
{
	_map_copy_missing = 0,
	_map_copy_pending,
	_map_copy_ready,
	_map_copy_failed
};

long __fastcall map_location_progress_get(char const *map_name);

/* A missing map counts as pending even before it enters the queue. Three failed copies end the wait. */
bool __fastcall campaign_next_map_is_pending(void);

extern char const *g_map_shared_path;
extern char const *g_map_campaign_shared_path;
extern char const *g_map_main_menu_path;
extern char const *g_map_introduction_path;
extern char const *g_loading_awaited_map_name;

#endif
