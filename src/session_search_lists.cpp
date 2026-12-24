// @flags /O2 /Gr
/* The session browser shares one search among its callers. System link searches refresh the
   list with broadcast replies. Online searches probe each host for its session description. */

#include "base_definitions.h"
#include "data_array.h"
#include "globals.h"
#include "network_session_records.h"
#include "online_attributes.h"
#include "network_address_checks.h"
#include "network_qos.h"
#include "session_search_results.h"
#include <xtl.h>
#include <string.h>

void online_task_close(long task_index);
void qos_release(long handle);
void transport_get_random_identifier(byte *buffer);
long online_match_search(s_range_input const *input);

struct s_system_link_globals
{
	bool active;
	byte query_state[7];
	s_session_id session_id;
};

#include "system_link_globals.h"

struct s_network_message_session_query
{
	word identifier;
	byte unknown02[2];
	s_session_id session_id;
};

bool __stdcall network_message_of_band_queue(void *link, long address, long type, long size, void *message);

PRIVATE __forceinline long search_time(void)
{
	return g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
}

struct s_online_search_globals
{
	bool active;
	byte unknown01[3];
	s_range_input input;
	long task_index;
	long qos_handle;
	long capacity;
	void *entries;
	long start_time;
};

s_online_search_globals g_online_search_globals = { 0 };


__declspec(noinline) void online_search_stop(void);

// The online search closes its task and probes here. session_search_end frees the shared list.
// @retail 0xb31b0
void online_search_stop(void)
{
	if (g_online_search_globals.task_index != NONE)
	{
		online_task_close(g_online_search_globals.task_index);
		g_online_search_globals.task_index = NONE;
	}
	if (g_online_search_globals.qos_handle != NONE)
	{
		qos_release(g_online_search_globals.qos_handle);
		g_online_search_globals.qos_handle = NONE;
	}
	g_online_search_globals.active = false;
	g_online_search_globals.capacity = 0;
	g_online_search_globals.entries = NULL;
}

// A new search clears the list and chooses a random ID that hosts echo in their replies.
// If a search is already active, it keeps its list and returns true.
// @retail 0xb2e30
bool system_link_search_start(void *entries, long count)
{
	if (!g_network_link_globals.system_link.active && g_transport_globals.initialized && g_transport_globals.started)
	{
		g_network_link_globals.system_link.active = true;
		g_network_link_globals.system_link.query_state[0] = 0;
		*(dword *)&g_network_link_globals.system_link.query_state[3] = 0;
		transport_get_random_identifier((byte *)&g_network_link_globals.system_link.session_id);
		g_network_link_globals.search_slot_count = count;
		g_network_link_globals.search_results = entries;
		// Reading the count back before clearing the entries matches the original's code.
		memset(entries, 0, (*(long const *)&g_network_link_globals.search_slot_count) * 0x784);
	}
	return g_network_link_globals.system_link.active;
}

// A running search keeps its list. A new search clears the list only if the online task starts.
// @retail 0xb3100
bool online_search_start(void *entries, long count)
{
	if (!g_online_search_globals.active)
	{
		memset(&g_online_search_globals.input, 0, sizeof(g_online_search_globals.input));
		g_online_search_globals.input.x = NONE;
		g_online_search_globals.task_index = online_match_search(&g_online_search_globals.input);
		if (g_online_search_globals.task_index != NONE)
		{
			g_online_search_globals.active = true;
			g_online_search_globals.capacity = count;
			g_online_search_globals.entries = entries;
			memset(entries, 0, count * 0x784);
		}
		g_online_search_globals.start_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	}
	return g_online_search_globals.active;
}

// The browser broadcasts again after more than 1.5 seconds and drops hosts silent for over 2 seconds.
// @retail 0xb2ea0
void system_link_search_update(void)
{
	if (g_network_link_globals.system_link.active)
	{
		long last_query = *(long const *)&g_network_link_globals.system_link.query_state[3];
		if ((long)(search_time() - last_query) > 1500)
		{
			s_network_message_session_query query;
			memset(&query, 0, sizeof(query));
			query.identifier = 2;
			query.session_id = g_network_link_globals.system_link.session_id;
			s_network_address_and_port address;
			address.address_length = 4;
			address.ipv4_address = 0xffffffff;
			address.port = 1001;
			network_message_of_band_queue(g_network_link_globals.gateway, (long)&address, 2, sizeof(query), &query);
			long now = search_time();
			*(long *)&g_network_link_globals.system_link.query_state[3] = now;
		}
		for (long i = 0; i < g_network_link_globals.search_slot_count; i++)
		{
			byte *entry = (byte *)g_network_link_globals.search_results + i * 0x784;
			if (entry[0])
            {
                long previous_time = *(long *)(entry + 4);
                long current_time = search_time();
                if ((long)(current_time - previous_time) > 2000)
                {
                    memset(entry, 0, 0x784);
                    g_network_link_globals.system_link.query_state[0] = 1;
                }
            }
		}
	}
}

// A reply refreshes the slot with the same host address or takes the first free slot.
// In a full list, a public game with a nonzero state can replace the last game with a higher state.
// @retail 0xb2fc0
void __stdcall system_link_search_store_reply(s_network_message_session_query const *message)
{
	if (g_network_link_globals.system_link.active)
	{
		byte const *reply = (byte const *)message;
		long free_index = NONE;
		long match = NONE;
		long replacement = NONE;
		for (long i = 0; i < g_network_link_globals.search_slot_count; i++)
		{
			byte *entry = (byte *)g_network_link_globals.search_results + i * 0x784;
			if (!entry[0])
			{
				if (free_index == NONE)
					free_index = i;
			}
			else if (memcmp(entry + 0xe0, reply + 0x7c, 0x24) == 0)
			{
				match = i;
				break;
			}
			else if (*(short const *)(reply + 0xaa) != 0 && *(short const *)(reply + 0x20) == 0 &&
				*(short const *)(reply + 0xaa) < *(short *)(entry + 0x10e))
				replacement = i;
		}
		long index = match != NONE ? match : (free_index != NONE ? free_index : (replacement != NONE ? replacement : NONE));
		if (index != NONE)
		{
			byte *entry = (byte *)g_network_link_globals.search_results + index * 0x784;
			if (index != match)
				memset(entry, 0, 0x784);
			if (memcmp(entry + 0x70, reply + 0xc, 0x714) != 0)
			{
				memcpy(entry + 0x70, reply + 0xc, 0x714);
				entry[0x6c] = 1;
				g_network_link_globals.system_link.query_state[0] = 1;
			}
			entry[0] = 1;
			*(long *)(entry + 4) = search_time();
			entry[0x44] = 1;
		}
	}
}

bool session_search_begin(void);
__declspec(noinline) void session_search_end(void);

// If the search fails to start after allocation, the next attempt reuses the list.
// @retail 0xb3610
bool session_search_begin(void)
{
	bool result = false;
	if (!g_session_search_globals.sessions)
		g_session_search_globals.sessions = (s_session_search_result *)g_session_search_globals.allocator->allocate(g_session_search_globals.session_capacity * 0x784);
	if (g_session_search_globals.sessions)
	{
		g_session_search_globals.entry_count = g_session_search_globals.session_capacity;
		if (g_session_search_globals.online)
			result = online_search_start(g_session_search_globals.sessions, g_session_search_globals.session_capacity);
		else
			result = system_link_search_start(g_session_search_globals.sessions, g_session_search_globals.session_capacity);
	}
	return result;
}

// @retail 0xb3670
void session_search_end(void)
{
	if (g_session_search_globals.online)
		online_search_stop();
	else if (g_network_link_globals.system_link.active)
		g_network_link_globals.system_link.active = false;
	if (g_session_search_globals.sessions)
	{
		g_session_search_globals.allocator->deallocate(g_session_search_globals.sessions);
		g_session_search_globals.sessions = NULL;
		g_session_search_globals.entry_count = 0;
	}
}

struct s_long7
{
	long values[7];
};

struct s_online_match_result
{
	XNKEY key;
	XNKID id;
	XNADDR address;
	DWORD public_filled;
	DWORD public_open;
	DWORD private_filled;
	DWORD private_open;
	s_long7 properties;
};

struct s_qos_target
{
	XNKID kid;
	XNKEY key;
	XNADDR xna;
};

struct s_qos_handle
{
	short salt;
	short state;
	XNQOS *qos;
};

struct s_online_match_session_info;
void session_search_result_initialize(s_online_match_session_info const *record, s_session_search_result *entry);
void online_match_search_get_results(long task_index, s_online_match_result *output, word *capacity);
long online_task_poll(long task_index);
long qos_lookup(long kind, long count, long bits_per_second, s_qos_target *targets);
long qos_target_status(long handle, long index);
bool session_description_decode_buffer(long size, byte const *data, void *description);
bool qos_is_complete(long handle);

// The low 16 bits select a probe slot. The salt in the high bits rejects a handle for an earlier
// lookup that used the same slot.
PRIVATE __forceinline s_qos_handle *search_qos_handle(long handle)
{
	s_qos_handle *result = NULL;
	if (g_transport_and_bandwidth_globals.are_qos_attempts_available && handle != NONE)
	{
		s_record_pool *data = g_transport_and_bandwidth_globals.qos_attempts;
		long index = handle & 0xffff;
		if (index < data->high_water_index)
		{
			s_qos_handle *element = (s_qos_handle *)(data->data + data->size * index);
			if (element->salt && element->salt == (handle >> 16))
				result = element;
		}
	}
	return result;
}

// Once the search returns, each result and its probe share the same index.
// The probe owns the reply data, so the search decodes each description before releasing the probes.
// @retail 0xb3200
void online_search_update(void)
{
	// Reusing the space for up to 64 results as the probe list matches the original's code.
	union
	{
		s_online_match_result results[64];
		s_qos_target targets[64];
	} buffer;
	byte description[0x714];
	if (g_online_search_globals.task_index != NONE)
	{
		switch (online_task_poll(g_online_search_globals.task_index))
		{
		case 0:
			break;
		case 1:
			break;
		case 2:
		{
			long capacity = g_online_search_globals.capacity;
			online_match_search_get_results(g_online_search_globals.task_index, buffer.results, (word *)&capacity);
			memset(g_online_search_globals.entries, 0, g_online_search_globals.capacity * 0x784);
			long count = (word)capacity;
			for (long i = 0; i < count; i++)
				session_search_result_initialize((s_online_match_session_info const *)&buffer.results[i],
					(s_session_search_result *)((byte *)g_online_search_globals.entries + i * 0x784));
			if (g_online_search_globals.qos_handle != NONE)
			{
				qos_release(g_online_search_globals.qos_handle);
				g_online_search_globals.qos_handle = NONE;
			}
			if ((word)capacity > 0)
			{
				for (long i = 0; i < count; i++)
				{
					byte *entry = (byte *)g_online_search_globals.entries + i * 0x784;
					buffer.targets[i].kid = *(XNKID *)(entry + 8);
					buffer.targets[i].key = *(XNKEY *)(entry + 0x10);
					buffer.targets[i].xna = *(XNADDR *)(entry + 0x20);
				}
				g_online_search_globals.qos_handle = qos_lookup(0, count, 65536, buffer.targets);
			}
		}
		default:
			if (g_online_search_globals.task_index != NONE)
			{
				online_task_close(g_online_search_globals.task_index);
				g_online_search_globals.task_index = NONE;
			}
			break;
		}
	}
	if (g_online_search_globals.qos_handle != NONE)
	{
		long count = 0;
		s_qos_handle *lookup = search_qos_handle(g_online_search_globals.qos_handle);
		if (lookup)
			count = lookup->qos->cxnqos;
		for (long i = 0; i < count; i++)
		{
			long status = qos_target_status(g_online_search_globals.qos_handle, i);
			s_session_search_result *entry = (s_session_search_result *)((byte *)g_online_search_globals.entries + i * 0x784);
			if (status != entry->qos_status)
			{
				entry->qos_status = status;
				// Status 2 gives partial results and 5 a complete reply.
				if (status == 2 || status == 5)
				{
					entry->reply_received = true;
					entry->qos_valid = qos_target_result(g_online_search_globals.qos_handle, i, &entry->qos);
					if (entry->qos_valid && entry->qos.data_size > 0)
					{
						if (session_description_decode_buffer(entry->qos.data_size, entry->qos.data, description))
						{
							memcpy(&entry->description, description, sizeof(description));
							entry->description_changed = true;
						}
						entry->qos.data_size = 0;
						entry->qos.data = NULL;
					}
				}
				// A disabled target counts as a reply and leaves any earlier measurements intact.
				else if (status == 4)
					entry->reply_received = true;
			}
		}
		if (qos_is_complete(g_online_search_globals.qos_handle))
		{
			if (g_online_search_globals.qos_handle != NONE)
			{
				qos_release(g_online_search_globals.qos_handle);
				g_online_search_globals.qos_handle = NONE;
			}
		}
	}
}

// The first caller chooses the capacity and allocator. A true flag selects an online search.
// Only callers that successfully open the search count toward its lifetime.
// @retail 0xb3570
bool session_search_open(long count, c_data_allocator *allocator, bool flag)
{
	bool result;

	if (g_session_search_globals.active_count <= 0)
	{
		g_session_search_globals.session_capacity = count;
		g_session_search_globals.online = flag;
		g_session_search_globals.allocator = allocator;
	}
	result = session_search_begin();
	if (result)
		g_session_search_globals.active_count++;
	return result;
}

// The last caller to close the search releases the list and its allocator reference.
// @retail 0xb35a0
void session_search_close(void)
{
	g_session_search_globals.active_count--;
	if (g_session_search_globals.active_count <= 0)
	{
		session_search_end();
		g_session_search_globals.session_capacity = 0;
		g_session_search_globals.allocator = NULL;
	}
}

// The menu can stop and restart the search without changing the number of callers that have it open.
// @retail 0xb35d0
void session_search_set_running(bool start)
{
	if (start)
		session_search_begin();
	else
		session_search_end();
}
