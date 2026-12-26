/* The session browser shares one search among its callers. System link hosts reply to broadcasts.
   Online hosts return their descriptions when the browser probes them. */

#ifndef SESSION_SEARCH_LISTS_H
#define SESSION_SEARCH_LISTS_H

#include "base_definitions.h"
#include "online_attributes.h"

struct s_network_message_search_reply;
struct s_session_search_result;
class c_data_allocator;

/* The online query and the probes that follow it share the browser's result slots. */
struct s_online_search_globals
{
	bool active;
	byte unknown01[3];
	s_range_input input;            /* The browser sets hopper_identifier to NONE. */
	long task_index;                /* the query of the online service, or NONE */
	long qos_handle;                /* the probe of the sessions found, or NONE */
	long capacity;                  /* Number of slots in entries. */
	s_session_search_result *entries;
	long start_time;                /* Network time in milliseconds at the last start attempt. */
};

extern s_online_search_globals g_online_search_globals;

/* The online search closes its task and probes here. session_search_end frees the shared list. */
void __fastcall online_search_stop(void);

/* While active, broadcasts after 1500 ms and drops hosts silent for more than 2000 ms. */
void __fastcall system_link_search_update(void);

/* During a search, refresh the same host or take the first free slot. In a full list a public game
   with a nonzero state can replace the last entry with a higher session manager state number. */
void __stdcall system_link_search_store_reply(s_network_message_search_reply const *message);

/* Once the search returns, each result and its probe share the same index. The probe owns the reply data,
   so the search decodes each description before releasing the probes. */
void __fastcall online_search_update(void);

/* Stops the current search and frees the slots without changing the number of open callers. */
void __fastcall session_search_end(void);

/* The first caller chooses count slots, the allocator and the network for everyone.
   Returns true if the search is running. Only a successful open needs a matching close. */
bool __fastcall session_search_open(long count, c_data_allocator *allocator, bool online);

/* The last caller to close the search releases the list and its allocator reference. */
void __fastcall session_search_close(void);

/* The menu can stop and restart the search without changing the number of callers that have it open. */
void __fastcall session_search_set_running(bool start);

#endif
