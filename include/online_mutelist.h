/* The mute lists that the online service keeps for each signed-in user: reading them, changing them and
   looking a player up. */

#ifndef ONLINE_MUTELIST_H
#define ONLINE_MUTELIST_H

#include <xtl.h>
#include <xonline.h>

class c_network_game_session;
struct s_online_mutelist_globals;

/* Forgets this controller's list and read task index, plus the shared startup index. No tasks close. */
void __fastcall online_mutelist_reset(long controller_index);

/* Starts the mute list service through a task (type 11), once for all controllers. If that fails, the
   original closes startup_task, which is still NONE here, so the new task stays allocated. */
void __fastcall online_mutelist_startup(long controller_index);

/* Clears the cached list only if the controller has a stored read task index. Closes the shared startup
   task when no type 12 task remains on any controller. */
void __fastcall online_mutelist_dispose(long controller_index);

/* Starts a task (type 12) that reads a controller's mute list, unless its last one still exists. */
void __fastcall online_mutelist_get(long controller_index);

/* Mutes a user and reads the list again; does nothing until the list has been read once. */
void __fastcall online_mutelist_add(long controller_index, const XUID *xuid);

/* Takes a user off the mute list and reads the list again; does nothing until the list has been read once. */
void __fastcall online_mutelist_remove(long controller_index, const XUID *xuid);

/* Tells whether the user on this controller has muted a player. */
bool __fastcall online_mutelist_contains(long controller_index, const XUID *xuid);

/* Tells whether the session is running with this machine in it, as host or as member. */
bool __fastcall network_session_is_established(c_network_game_session *s);

extern s_online_mutelist_globals g_online_mutelist_globals;

#endif
