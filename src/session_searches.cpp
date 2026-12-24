// @flags /O2 /Gr
/* SESSION_SEARCHES.CPP: the two searches of the session manager (0x477088):
   each holds two online tasks; the first one also knows the matchmaking
   state (decompiled by lane D for the session manager, outside its region) */

#include "base_definitions.h"
#include "session_states.h"
#include "session_searches.h"

void online_task_close(long task_index);

s_session_searches g_session_searches;

static inline void session_search_initialize(c_helper_a *search, s_session_owner *owner, long type)
{
	search->source = (s_helper_source *)owner;
	search->ba = false;
	search->lc = NONE;
	search->l10 = 0;
	search->l14 = NONE;
	search->l18 = 0;
	search->l1c = NONE;
	search->l20 = 0;
	search->l2c = type;
	search->b30 = false;
	search->b9 = false;
	search->b8 = true;
}

static inline void session_search_dispose(c_helper_a *search)
{
	if (search->lc != NONE)
	{
		online_task_close(search->lc);
		search->lc = NONE;
	}
	if (search->l14 != NONE)
	{
		online_task_close(search->l14);
		search->l14 = NONE;
	}
	search->b8 = false;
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
