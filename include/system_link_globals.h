/* The globals of the packet link, the message gateway and the search for games on the system link. */

#ifndef SYSTEM_LINK_GLOBALS_H
#define SYSTEM_LINK_GLOBALS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "network_session_records.h"

struct s_session_search_result;

/* The search for games on the local network (session_search_lists.cpp). */
struct s_system_link_globals
{
	bool active;
	bool has_list_changed;          /* a game appeared, changed or went away. Nothing reads it. */
	byte unknown02[2];
	long last_query_time;
	s_session_id session_id;        /* a random ID that the replies to this search repeat */
};
CHECK_SIZE(s_system_link_globals, 0x10);

/* network_create_subsystems sets the link and gateway. network_shut_down_subsystems clears the block.
   system_link_search_start supplies search_results, search_slot_count records of type s_session_search_result. */
struct s_network_link_globals
{
	bool initialized;
	byte unknown01[3];
	void *link;
	void *gateway;
	s_system_link_globals system_link;
	long search_slot_count;
	s_session_search_result *search_results;
};
extern s_network_link_globals g_network_link_globals;

#endif
