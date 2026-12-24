/* The session browser uses the same 0x784-byte slots for system link and online searches.
   A system link reply carries the description. An online search gets it later from a probe. */

#ifndef SESSION_SEARCH_RESULTS_H
#define SESSION_SEARCH_RESULTS_H

#include "base_definitions.h"
#include "network_qos.h"
#include <xtl.h>
#include <stddef.h>

/* session_search_result_initialize copies only the first three fields of this 0x68-byte result. */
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
	long time_found;           /* Each system link reply refreshes this time in milliseconds. */
	XNKID session_id;
	XNKEY key;
	XNADDR address;
	/* Every system link reply sets this flag. Online probes also set it for a disabled target. */
	bool reply_received;
	bool qos_valid;            /* The online probe returned measurements. */
	byte unknown46[2];
	long qos_status;           /* The search reads results only when the probe status changes. */
	s_qos_result qos;          /* The search clears the reply pointer after trying to decode the description. */
	/* A changed system link reply or a successful online decode sets this flag. */
	bool description_changed;
	byte unknown6d[3];
	struct
	{
		byte unknown00[2];
		short kind;            /* The unlisted flag is 0 for a listed game and 1 for a hidden game. */
		byte unknown04[0x714 - 4];
	} description;             /* session_description_decode fills this layout from an online reply. */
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

/* The first caller to open a search chooses the allocator, capacity and search type for all callers. */
struct s_network_search_globals
{
	long active_count;
	bool online;
	byte unknown05[3];
	long session_capacity;
	c_data_allocator *allocator;
	long entry_count;          /* This counts allocated slots, including empty ones. */
	s_session_search_result *sessions;
};
typedef char assert_network_search_globals_size[(sizeof(s_network_search_globals) == 0x18) ? 1 : -1];
extern s_network_search_globals g_session_search_globals;

#endif
