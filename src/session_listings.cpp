// @flags /O2 /Gr
/* The session manager sets up and releases two online listings. The first advertises the
   match during matchmaking and the second advertises the party in the session browser. */

#include "base_definitions.h"
#include "session_states.h"
#include "session_listings.h"
#include "online_tasks.h"

s_session_listings g_session_listings;

// The type selects the registry slot for the listing, 4 for the match and 3 for the party.
static inline void session_listing_initialize(c_session_listing *listing, s_session_owner *owner, long security_key_index)
{
	listing->source = (s_listing_owner_view *)owner;
	listing->is_active = false;
	listing->create_task_index = NONE;
	listing->last_create_time = 0;
	listing->update_task_index = NONE;
	listing->properties_sent_ticks = 0;
	listing->delete_task_index = NONE;
	listing->last_delete_time = 0;
	listing->security_key_index = security_key_index;
	listing->has_remote_listing = false;
	listing->is_online = false;
	listing->is_initialized = true;
}

// Closing the creation and update tasks leaves any pending deletion alone.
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
	session_listing_initialize(&g_session_listings.match_listing, owner, 4);
	g_session_listings.matchmaking = matchmaking;
	session_listing_initialize(&g_session_listings.party_listing, owner, 3);
	g_session_listings.initialized = true;
}

// @retail 0x72d30
void session_listings_dispose(void)
{
	session_listing_dispose(&g_session_listings.match_listing);
	session_listing_dispose(&g_session_listings.party_listing);
	g_session_listings.initialized = false;
}
