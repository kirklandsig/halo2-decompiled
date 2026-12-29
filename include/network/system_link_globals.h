/* Global state for System Link (local network) game searches, along with the link pointers and borrowed
   search result slots. A search broadcasts a search ID, and hosts echo it with their game descriptions
   so the browser can discard replies to earlier searches. */

#ifndef SYSTEM_LINK_GLOBALS_H
#define SYSTEM_LINK_GLOBALS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "network_session_records.h"

struct s_session_search_result;

/* The network link keeps one active search for local games. */
struct s_system_link_globals
{
	bool active;
	bool has_list_changed;          /* Set when a game appears, changes or expires. */
	byte unknown02[2];
	long last_query_time;           /* Network time in milliseconds of the last attempt to queue a search broadcast.
	                                   Starts at zero. */
	s_session_id search_id;        /* Random ID chosen when the search starts. */
};
CHECK_SIZE(s_system_link_globals, 0x10);

/* network_create_subsystems sets the link and gateway. network_shut_down_subsystems clears the block.
   system_link_search_start borrows search_slot_count records from the session browser. Only use
   search_results during an active search. session_search_end frees the list without clearing this pointer. */
struct s_network_link_globals
{
	bool initialized;
	byte unknown01[3];
	void *link; // Packet transport.
	void *gateway; // s_network_message_gateway. Sends out-of-band messages, which travel outside any connection.
	s_system_link_globals system_link;
	long search_slot_count;
	s_session_search_result *search_results;
};

extern s_network_link_globals g_network_link_globals;

#endif
