/* The session browser shares one search among its callers. */

#ifndef SESSION_SEARCH_LISTS_H
#define SESSION_SEARCH_LISTS_H

struct s_network_message_session_query;
class c_data_allocator;
struct s_online_search_globals;

/* The online search closes its task and probes here. session_search_end frees the shared list. */
void __fastcall online_search_stop(void);

/* The browser broadcasts again after more than 1.5 seconds and drops hosts silent for over 2 seconds. */
void __fastcall system_link_search_update(void);

/* A reply refreshes the slot with the same host address or takes the first free slot. In a full list, a
   public game with a nonzero state can replace the last game with a higher state. */
void __stdcall system_link_search_store_reply(s_network_message_session_query const *message);

void __fastcall session_search_end(void);

/* Once the search returns, each result and its probe share the same index. The probe owns the reply data,
   so the search decodes each description before releasing the probes. */
void __fastcall online_search_update(void);

/* The first caller chooses the capacity and allocator. A true flag selects an online search. Only callers
   that successfully open the search count toward its lifetime. */
bool __fastcall session_search_open(long count, c_data_allocator *allocator, bool flag);

/* The last caller to close the search releases the list and its allocator reference. */
void __fastcall session_search_close(void);

/* The menu can stop and restart the search without changing the number of callers that have it open. */
void __fastcall session_search_set_running(bool start);

extern s_online_search_globals g_online_search_globals;

#endif
