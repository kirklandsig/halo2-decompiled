// @flags /O2 /Gr
/* The session manager sets up two online listings and closes their creation and update tasks.
   The first advertises the match during matchmaking and the second advertises the party in the session browser. */

#include "session_listings.h"
#include "online_tasks.h"
#include "xnet_key_registry.h"

s_session_listings g_session_listings;

static inline void session_listing_initialize(c_session_listing *listing, s_session_owner *owner, long security_key_index)
{
	listing->source = (s_session_owner_view *)owner;
	listing->is_active = false;
	listing->create_task_index = NONE;
	listing->last_create_time = 0;
	listing->update_task_index = NONE;
	listing->last_update_time = 0;
	listing->delete_task_index = NONE;
	listing->last_delete_time = 0;
	listing->security_key_index = security_key_index;
	listing->has_remote_listing = false;
	listing->is_online = false;
	listing->is_initialized = true;
}

// Closes the creation and update tasks and marks the listing uninitialized. Any pending deletion stays open.
static inline void session_listing_dispose(c_session_listing *listing)
{
	if (listing->create_task_index != NONE)
	{
		online_task_close(listing->create_task_index);
		listing->create_task_index = NONE;
	}
	if (listing->update_task_index != NONE)
	{
		online_task_close(listing->update_task_index);
		listing->update_task_index = NONE;
	}
	listing->is_initialized = false;
}

// @retail 0x72c80
void session_listings_initialize(s_session_owner *owner, c_session_state_matchmaking *matchmaking)
{
	session_listing_initialize(&g_session_listings.match_listing, owner, _session_key_match_listing);
	g_session_listings.matchmaking = matchmaking;
	session_listing_initialize(&g_session_listings.party_listing, owner, _session_key_party_listing);
	g_session_listings.initialized = true;
}

// @retail 0x72d30
void session_listings_dispose(void)
{
	session_listing_dispose(&g_session_listings.match_listing);
	session_listing_dispose(&g_session_listings.party_listing);
	g_session_listings.initialized = false;
}
