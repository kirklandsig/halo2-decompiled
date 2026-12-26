/* The online menus share a cache of clan names to display beside players. The game looks up one player at a time. */

#ifndef ONLINE_CLAN_NAME_CACHE_H
#define ONLINE_CLAN_NAME_CACHE_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

enum
{
	k_clan_name_cache_size = 150,
	k_clan_name_length = 16,             /* with the zero at the end */
	k_maximum_clans_of_a_user = 8        /* the cache keeps the first */
};

/* s_clan_name_cache_entry::state */
enum e_clan_name_cache_entry_state
{
	_clan_name_cache_entry_free,
	_clan_name_cache_entry_queued,
	_clan_name_cache_entry_being_looked_up,
	_clan_name_cache_entry_known
};

/* An empty name and zero clan id can mean either no clan or a failed lookup. */
struct s_clan_name_cache_entry
{
	XUID user;
	XUID team;
	wchar_t name[k_clan_name_length];
	dword time;                          /* when the clan was looked up, in milliseconds */
	long state;                          /* an e_clan_name_cache_entry_state */
};

/* The menus share one lookup task. Only free and completed entries can be reused for another player. */
struct s_clan_name_cache
{
	s_clan_name_cache_entry entries[k_clan_name_cache_size];
	long task_index;  /* the running lookup, or NONE */
	s_clan_name_cache_entry *pending;  /* Entry being looked up. Use only while task_index != NONE. */
};

extern s_clan_name_cache g_online_clan_name_cache;

#endif
