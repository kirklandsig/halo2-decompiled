/* The list of games that the session browser has found, one s_session_search_result for each slot. Searches over
   system link, the local network, and online searches fill the same slots. A system link reply carries the
   description of the game. An online search gets it later from a probe, a direct question to the host. */

#ifndef SESSION_SEARCH_RESULTS_H
#define SESSION_SEARCH_RESULTS_H

#include "base_definitions.h"
#include "network_qos.h"
#include "network_session_description.h"
#include <xtl.h>
#include "layout_checks.h"
#include "online_attributes.h"

class c_data_allocator;

/* What the online service lists about a session: its filled and open slots and seven search properties. The host
   fills in properties. A search copies the same seven values in order through received_properties. */
struct s_session_listing_properties
{
	long public_filled_count;
	long public_open_count;
	long private_filled_count;
	long private_open_count;
	union
	{
		s_online_match_properties properties;
		s_online_match_property_values received_properties;
	};
};

/* One session in the listings of the online service. The host fills in advertised to create or update its listing.
   A search returns the listing with the ID, key and host address the browser needs to probe the game. */
struct s_online_match_session_info
{
	XNKEY key;
	XNKID session_id;
	XNADDR address;
	s_session_listing_properties advertised;
};
CHECK_SIZE(s_online_match_session_info, 0x68);

/* One browser slot. Only online searches fill in the separate ID, key and address for probes. */
struct s_session_search_result
{
	bool used;
	byte unknown01[3];
	long time_found;           /* Network time in ms at discovery or the last system link reply. */
	XNKID session_id;
	XNKEY key;
	XNADDR address;
	/* Set for a system link reply or a partial, answered or disabled online probe.
	   The browser can list the game even if it could not decode a description. */
	bool reply_received;
	bool qos_valid;            /* The online probe returned measurements. */
	byte unknown46[2];
	long qos_status;           /* an e_qos_target_status. The search reads results only when it changes. */
	s_qos_result qos;          /* The search clears the reply pointer after trying to decode the description. */
	/* A changed system link reply or a successful online decode sets this flag. */
	bool description_changed;
	byte unknown6d[3];
	s_session_description description;
};
CHECK_SIZE(s_session_search_result, 0x784);
CHECK_OFFSET(s_session_search_result, time_found, 4);
CHECK_OFFSET(s_session_search_result, session_id, 8);
CHECK_OFFSET(s_session_search_result, key, 0x10);
CHECK_OFFSET(s_session_search_result, address, 0x20);
CHECK_OFFSET(s_session_search_result, qos, 0x4c);
CHECK_OFFSET(s_session_search_result, description, 0x70);

/* The first caller to open a search chooses the allocator, capacity and search type for all callers. */
struct s_network_search_globals
{
	long active_count;         /* Successful opens still awaiting a close, even while stopped. */
	bool online;
	byte unknown05[3];
	long session_capacity;        /* Requested slots. Kept while stopped so the search can restart. */
	c_data_allocator *allocator;
	long entry_count;          /* This counts allocated slots, including empty ones. */
	s_session_search_result *sessions;
};
CHECK_SIZE(s_network_search_globals, 0x18);

extern s_network_search_globals g_session_search_globals;

/* Clears the slot and records the online host and discovery time before the first probe. */
void session_search_result_initialize(s_online_match_session_info const *match, s_session_search_result *entry);

/* Returns the listed game at the requested slot, or NULL if the slot is invalid, empty or unlisted.
   A used slot can still be waiting for a reply. */
s_session_search_result *session_search_results_get(long index);

#endif
