/* The session browser shares one search among its callers. */

#ifndef SESSION_SEARCH_LISTS_H
#define SESSION_SEARCH_LISTS_H

#include "base_definitions.h"
#include "online_attributes.h"

struct s_network_message_search_reply;
struct s_session_search_result;
class c_data_allocator;

/* The search for sessions of the online service. */
struct s_online_search_globals
{
	bool active;
	byte unknown01[3];
	s_range_input input;
	long task_index;                /* the query of the online service, or NONE */
	long qos_handle;                /* the probe of the sessions found, or NONE */
	long capacity;
	s_session_search_result *entries;
	long start_time;
};

/* The online search closes its task and probes here. session_search_end frees the shared list. */
void __fastcall online_search_stop(void);

/* Repeats the broadcast and drops the hosts that have been silent for too long. */
void __fastcall system_link_search_update(void);

/* A reply refreshes the slot with the same host address or takes the first free slot. In a full list, a
   public game can replace the last game that is further on in its states. */
void __stdcall system_link_search_store_reply(s_network_message_search_reply const *message);

void __fastcall session_search_end(void);

/* Once the search returns, each result and its probe share the same index. The probe owns the reply data,
   so the search decodes each description before releasing the probes. */
void __fastcall online_search_update(void);

/* The first caller chooses the capacity and allocator. online selects an online search. Only callers
   that successfully open the search count toward its lifetime. */
bool __fastcall session_search_open(long count, c_data_allocator *allocator, bool online);

/* The last caller to close the search releases the list and its allocator reference. */
void __fastcall session_search_close(void);

/* The menu can stop and restart the search without changing the number of callers that have it open. */
void __fastcall session_search_set_running(bool start);

extern s_online_search_globals g_online_search_globals;

#endif
