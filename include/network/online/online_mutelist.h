/* The game caches Xbox Live mute lists for voice chat. The sign-in refresh skips guests. */

#ifndef ONLINE_MUTELIST_H
#define ONLINE_MUTELIST_H

#include <xtl.h>
#include <xonline.h>
#include "network_player_limits.h"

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

/* Starts the service once for all controllers. On service failure it tries to close NONE,
   leaving the new task allocated. */
void __fastcall online_mutelist_startup(long controller_index);

/* Closes this controller's read task, forgets its index and clears its cached list when a read task index
   is stored. Closes the shared startup task when no mute list read task remains on any controller. */
void __fastcall online_mutelist_dispose(long controller_index);

/* Starts a read unless the old task exists. On service failure it tries to close the old index
   and leaves the new task open. */
void __fastcall online_mutelist_get(long controller_index);

/* Mutes while connected with a loaded list. Success requests a refresh unless a read task remains. */
void __fastcall online_mutelist_add(long controller_index, const XUID *xuid);

/* Unmutes while connected with a loaded list. Success requests a refresh unless a read task remains. */
void __fastcall online_mutelist_remove(long controller_index, const XUID *xuid);

/* Tells whether the player is on this controller's mute list. Compares the whole XUID, including its flags, with
   the local copy. Returns false without a Live user or while the list is unavailable. */
bool __fastcall online_mutelist_contains(long controller_index, const XUID *xuid);

#endif
