// @flags /O2 /Gr
/* This file prepares a slot for a game found online and looks up a game by its slot. The slots form the session
   browser's shared list. session_search_lists.cpp runs the searches that fill it.
   The lookup returns null for empty slots and unlisted games without changing the indices of other games. */

#include "base_definitions.h"
#include "globals.h"
#include "session_search_results.h"
#include <xtl.h>
#include <string.h>

s_network_search_globals g_session_search_globals;

/* Clears a result slot and marks it used before the online search probes the host.
   Records the discovery time, session ID, key and host address. */
// @retail 0xb3500
void session_search_result_initialize(s_online_match_session_info const *match, s_session_search_result *entry)
{
	memset(entry, 0, sizeof(*entry));
	entry->used = true;
	entry->time_found = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	entry->session_id = match->session_id;
	entry->key = match->key;
	entry->address = match->address;
}

/* Returns the listed game at the requested slot, or null if the slot is invalid, empty or unlisted.
   The lookup can succeed before the probe finishes. network_squad_browser_rebuild_items also checks
   reply_received and skips the local address when known. */
// @retail 0xb35e0
s_session_search_result *session_search_results_get(long index)
{
	s_session_search_result *entry = 0;

	if (index >= 0 && index < g_session_search_globals.entry_count)
	{
		s_session_search_result *candidate = &g_session_search_globals.sessions[index];
		if (candidate->used && !candidate->description.unlisted)
			entry = candidate;
	}

	return entry;
}
