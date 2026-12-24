/* The cache of the clans that other users belong to, so that the menus can show a clan name beside a player.
   presence_name_cache_update looks up one user at a time and presence_name_cache_find_team reads it. */

#ifndef ONLINE_PRESENCE_CACHE_H
#define ONLINE_PRESENCE_CACHE_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

/* a user and the id and name of the user's clan (both empty without one) */
struct s_presence_name_cache_entry
{
	XUID user;
	XUID team;
	wchar_t name[16];
	dword time;  /* when the clan was looked up, in milliseconds */
	long state;  /* 0 free, 1 waits to be looked up, 2 being looked up, 3 known */
};

struct s_presence_name_cache
{
	s_presence_name_cache_entry entries[150];
	long task_index;  /* the running lookup, or NONE */
	s_presence_name_cache_entry *pending;  /* the entry that the lookup is for */
};

extern s_presence_name_cache g_online_presence_name_cache;

#endif
