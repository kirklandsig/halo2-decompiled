// @flags /O2 /Gr
/* SESSION_SEARCH_RESULTS.CPP: the sessions a search found
   (include/session_search_results.h): fills an entry from a Live match
   search result, and looks an entry up in the list */

#include "base_definitions.h"
#include "globals.h"
#include "session_search_results.h"
#include <xtl.h>
#include <string.h>

/* the session search globals (g_session_search_globals, shared with src/session_search_lists.cpp) */
s_network_search_globals g_session_search_globals;

/* fills an entry from a Live match search result, found now */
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

/* the entry at an index of the list, or none when it is unused or not of
   kind 0 */
// @retail 0xb35e0
s_session_search_result *session_search_results_get(long index)
{
	s_session_search_result *entry = 0;

	if (index >= 0 && index < g_session_search_globals.entry_count)
	{
		s_session_search_result *candidate = &g_session_search_globals.sessions[index];
		if (candidate->used && candidate->description.kind == 0)
			entry = candidate;
	}

	return entry;
}
