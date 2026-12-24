// @flags /O2 /Gr
/* The session manager sets up and releases two online listings. The first advertises the
   match during matchmaking and the second advertises the party in the session browser. */

#include "base_definitions.h"
#include "session_states.h"
#include "session_searches.h"

void online_task_close(long task_index);

s_session_searches g_session_searches;

// The type selects the registry slot for the listing, 4 for the match and 3 for the party.
static inline void session_search_initialize(c_helper_a *search, s_session_owner *owner, long type)
{
	search->source = (s_helper_source *)owner;
	search->ba = false;
	search->lc = NONE;
	search->last_create_time = 0;
	search->update_task_index = NONE;
	search->properties_sent_ticks = 0;
	search->delete_task_index = NONE;
	search->last_delete_time = 0;
	search->security_key_index = type;
	search->has_remote_listing = false;
	search->is_online = false;
	search->is_initialized = true;
}

// Closing the creation and update tasks leaves any pending deletion alone.
static inline void session_search_dispose(c_helper_a *search)
{
	if (search->lc != NONE)
	{
		online_task_close(search->lc);
		search->lc = NONE;
	}
	if (search->update_task_index != NONE)
	{
		online_task_close(search->update_task_index);
		search->update_task_index = NONE;
	}
	search->is_initialized = false;
}

// @retail 0x72c80
void session_searches_initialize(s_session_owner *owner, c_session_state_matchmaking *matchmaking)
{
	session_search_initialize(&g_session_searches.search_a, owner, 4);
	g_session_searches.matchmaking = matchmaking;
	session_search_initialize(&g_session_searches.search_b, owner, 3);
	g_session_searches.initialized = true;
}

// @retail 0x72d30
void session_searches_dispose(void)
{
	session_search_dispose(&g_session_searches.search_a);
	session_search_dispose(&g_session_searches.search_b);
	g_session_searches.initialized = false;
}
