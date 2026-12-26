/* System Link searches broadcast a query and collect games that answer with the same session ID. */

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
	long last_query_time;           /* Milliseconds on the search clock. Starts at zero. */
	s_session_id session_id;        /* Random ID chosen when the search starts. */
};
CHECK_SIZE(s_system_link_globals, 0x10);

/* network_create_subsystems sets the link and gateway. network_shut_down_subsystems clears the block.
   system_link_search_start supplies search_results, search_slot_count records of type s_session_search_result. */
struct s_network_link_globals
{
	bool initialized;
	byte unknown01[3];
	void *link; // Packet transport.
	void *gateway; // Out-of-band message sender.
	s_system_link_globals system_link;
	long search_slot_count;
	s_session_search_result *search_results;
};

extern s_network_link_globals g_network_link_globals;

#endif
