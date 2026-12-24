/* SESSION_SEARCH_RESULTS.H: one session found by a search (0x784 bytes), the
   element of the search lists of src/session_search_lists.cpp (system link replies
   and Live match results) and of the list src/session_search_results.cpp
   reads. The type keeps its old name, s_session_search_result, because other files
   declare it under that name */

#ifndef SESSION_SEARCH_RESULTS_H
#define SESSION_SEARCH_RESULTS_H

#include "base_definitions.h"
#include "network_qos.h"
#include <xtl.h>
#include <stddef.h>

/* the part of a Live match search result 0xb3500 copies (0x68 bytes) */
struct s_online_match_session_info
{
	XNKEY key;
	XNKID session_id;
	XNADDR address;
	byte unknown3c[0x68 - 0x3c];
};
typedef char assert_online_match_session_info_size[(sizeof(s_online_match_session_info) == 0x68) ? 1 : -1];

struct s_session_search_result
{
	bool used;
	byte unknown01[3];
	long time_found;           /* the tick count when it was found or last heard from */
	XNKID session_id;
	XNKEY key;
	XNADDR address;
	bool reply_received;       /* set on every system link reply */
	bool qos_valid;            /* the QoS probe of a Live result gave its result */
	byte unknown46[2];
	long qos_status;           /* the last status of the Live result's QoS probe */
	s_qos_result qos;          /* that result (its data is the session description) */
	bool description_changed;  /* set when a reply brings a different description */
	byte unknown6d[3];
	struct
	{
		byte unknown00[2];
		short kind;            /* 0 or 1 (0x7c110 checks it); only kind 0 entries are offered */
		byte unknown04[0x714 - 4];
	} description;             /* the session description of the reply (read by 0x7c110) */
};
typedef char assert_0b35e0_entry_size[(sizeof(s_session_search_result) == 0x784) ? 1 : -1];
typedef char assert_0b35e0_entry_time_found[(offsetof(s_session_search_result, time_found) == 4) ? 1 : -1];
typedef char assert_0b35e0_entry_session_id[(offsetof(s_session_search_result, session_id) == 8) ? 1 : -1];
typedef char assert_0b35e0_entry_key[(offsetof(s_session_search_result, key) == 0x10) ? 1 : -1];
typedef char assert_0b35e0_entry_address[(offsetof(s_session_search_result, address) == 0x20) ? 1 : -1];
typedef char assert_0b35e0_entry_qos[(offsetof(s_session_search_result, qos) == 0x4c) ? 1 : -1];
typedef char assert_0b35e0_entry_description[(offsetof(s_session_search_result, description) == 0x70) ? 1 : -1];
typedef char assert_0b35e0_entry_kind[(offsetof(s_session_search_result, description.kind) == 0x72) ? 1 : -1];

void session_search_result_initialize(s_online_match_session_info const *match, s_session_search_result *entry);
s_session_search_result *session_search_results_get(long index);

class c_data_allocator;

/* the session search globals block at 0x4d8f04 (0x18 bytes) */
struct s_network_search_globals
{
	long active_count;
	bool online;
	byte unknown05[3];
	long session_capacity;
	c_data_allocator *allocator;
	long entry_count;
	s_session_search_result *sessions;
};
typedef char assert_network_search_globals_size[(sizeof(s_network_search_globals) == 0x18) ? 1 : -1];
extern s_network_search_globals g_4d8f04_globals;
#define g_4d8f04 (g_4d8f04_globals.active_count)
#define g_4d8f08 (g_4d8f04_globals.online)
#define g_4d8f0c (g_4d8f04_globals.session_capacity)
#define g_4d8f10 (g_4d8f04_globals.allocator)
#define g_4d8f14 (g_4d8f04_globals.entry_count)
#define g_4d8f18 (g_4d8f04_globals.sessions)

#endif
