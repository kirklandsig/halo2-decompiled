/* ONLINE_PRESENCE_CACHE.H: the presence-name cache g_online_presence_name_cache (online_tasks.cpp,
   0x2588 bytes): 150 users' team names, the task that fills one (0x479748)
   and the entry it fills (0x47974c); presence_name_cache_update fills it and
   presence_name_cache_find_team reads it (online_presence.cpp) */

#ifndef ONLINE_PRESENCE_CACHE_H
#define ONLINE_PRESENCE_CACHE_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

struct s_presence_name_cache_entry
{
	XUID user;
	XUID team;
	wchar_t name[16];
	dword time;
	long state;
};

struct s_presence_name_cache
{
	s_presence_name_cache_entry entries[150];
	long task_index;
	s_presence_name_cache_entry *pending;
};

extern s_presence_name_cache g_online_presence_name_cache;

#endif
