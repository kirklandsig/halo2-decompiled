/* Each signed-in player has a mute list on Xbox Live. The game keeps a local copy for voice chat. */

#ifndef ONLINE_MUTELIST_H
#define ONLINE_MUTELIST_H

#include <xtl.h>
#include <xonline.h>
#include "network_player_limits.h"

class c_network_game_session;

/* the task that starts the mute list service, and for each controller the task that reads its list, the muted
   users and their number (NONE until the list is read) */
struct s_online_mutelist_globals
{
	long startup_task;
	long tasks[MAXIMUM_PLAYERS_PER_MACHINE];
	XONLINE_MUTELISTUSER users[MAXIMUM_PLAYERS_PER_MACHINE][MAX_MUTELISTUSERS];
	long user_counts[MAXIMUM_PLAYERS_PER_MACHINE];
};

extern s_online_mutelist_globals g_online_mutelist_globals;

/* Forgets this controller's list and read task index, plus the shared startup index. No tasks close. */
void __fastcall online_mutelist_reset(long controller_index);

/* Starts the service once for all controllers. On failure it closes startup_task, still NONE,
   leaving the new task allocated. */
void __fastcall online_mutelist_startup(long controller_index);

/* Clears the cached list only if the controller has a stored read task index. Closes the shared startup
   task when no mute list read task remains on any controller. */
void __fastcall online_mutelist_dispose(long controller_index);

/* Starts a read unless the previous task still exists. On failure it closes the old index and leaves
   the newly allocated task open. */
void __fastcall online_mutelist_get(long controller_index);

/* When connected with a loaded list, mutes the player and requests a fresh list on success. */
void __fastcall online_mutelist_add(long controller_index, const XUID *xuid);

/* When connected with a loaded list, unmutes the player and requests a fresh list on success. */
void __fastcall online_mutelist_remove(long controller_index, const XUID *xuid);

/* Compares the whole XUID, including its flags, against the cached list. Returns false without
   a Live user or while the list is unavailable. */
bool __fastcall online_mutelist_contains(long controller_index, const XUID *xuid);

/* True while this machine is a member or host, including while leaving, disbanding or handing over
   the session. False during a host election. */
bool __fastcall network_session_is_established(c_network_game_session *session);

#endif
