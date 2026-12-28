// @flags /O2 /Gr
/* The session browser shares one search among its callers. Searches over System Link, the local network, refresh
   the list with broadcast replies. Online searches probe each host for its session description.
   Start with session_search_open near the end. Stopping the search frees the results but keeps the callers and
   their settings for a restart. Only the last close ends it for good. */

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
#include "online_tasks.h"
#include "network_session_codecs.h"
#include "online_matchmaking.h"
#include "out_of_band_packets.h"
#include "network_session_description.h"
#include "network_connection_messages.h"
#include "network_message_types.h"
#include "session_search_lists.h"
#include "system_link_globals.h"
#include "session_states.h"

enum
{
	// System link times are in milliseconds.
	k_system_link_query_interval = 1500,
	k_system_link_reply_timeout = 2000
};

// Entries in the shared search list are addressed by byte offset to match the original's code.
#define SEARCH_RESULT(entries, index) TABLE_ENTRY(s_session_search_result, entries, index)

// Returns the network tick in milliseconds, fixed for the duration of a network update.
PRIVATE __forceinline long search_time(void)
{
	return g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
}

s_online_search_globals g_online_search_globals = { 0 };

// Ends the online search and closes its task and probes.
// session_search_end calls online_search_stop out of line to match the original's code.
__declspec(noinline) void online_search_stop(void);

// Ends the online search and closes its task and probes. session_search_end frees the shared list.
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

// Starts a System Link search and returns true if one is active. A new search clears the list and chooses
// a random ID that hosts echo in their replies. A search that is already active keeps its list.
// @retail 0xb2e30
bool system_link_search_start(s_session_search_result *entries, long count)
{
	if (!g_network_link_globals.system_link.active && g_transport_globals.initialized && g_transport_globals.started)
	{
		g_network_link_globals.system_link.active = true;
		g_network_link_globals.system_link.has_list_changed = false;
		g_network_link_globals.system_link.last_query_time = 0;
		transport_get_random_identifier((byte *)&g_network_link_globals.system_link.search_id);
		g_network_link_globals.search_slot_count = count;
		g_network_link_globals.search_results = entries;
		// Reading the count back before clearing the entries matches the original's code.
		memset(entries, 0, (*(long const *)&g_network_link_globals.search_slot_count) * sizeof(s_session_search_result));
	}
	return g_network_link_globals.system_link.active;
}

// Starts an online search and returns true if one is active. The search stays active after the query
// and probes finish until online_search_stop ends it. Starting an active search keeps its list and
// sends no new query. A new search clears the list only if the online task starts.
// @retail 0xb3100
bool online_search_start(s_session_search_result *entries, long count)
{
	if (!g_online_search_globals.active)
	{
		memset(&g_online_search_globals.input, 0, sizeof(g_online_search_globals.input));
		g_online_search_globals.input.hopper_index = NONE;
		g_online_search_globals.task_index = online_match_search(&g_online_search_globals.input);
		if (g_online_search_globals.task_index != NONE)
		{
			g_online_search_globals.active = true;
			g_online_search_globals.capacity = count;
			g_online_search_globals.entries = entries;
			memset(entries, 0, count * sizeof(s_session_search_result));
		}
		g_online_search_globals.start_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	}
	return g_online_search_globals.active;
}

// Repeats the System Link broadcast and drops the hosts that have been silent for too long.
// @retail 0xb2ea0
void system_link_search_update(void)
{
	if (g_network_link_globals.system_link.active)
	{
		long last_query = g_network_link_globals.system_link.last_query_time;
		if ((long)(search_time() - last_query) > k_system_link_query_interval)
		{
			s_network_message_session_query query;
			memset(&query, 0, sizeof(query));
			query.version = k_session_query_version;
			query.session_id = g_network_link_globals.system_link.search_id;
			s_network_address_and_port address;
			address.address_length = k_ipv4_address_length;
			address.ipv4_address = NONE;	/* every machine */
			address.port = k_message_gateway_port;
			network_message_out_of_band_queue(g_network_link_globals.gateway, (long)&address,
				_network_message_type_broadcast_search, sizeof(query), &query);
			long now = search_time();
			g_network_link_globals.system_link.last_query_time = now;
		}
		for (long i = 0; i < g_network_link_globals.search_slot_count; i++)
		{
			s_session_search_result *entry = SEARCH_RESULT(g_network_link_globals.search_results, i);
			if (entry->used)
			{
				long last_reply_time = entry->time_found;
				long current_time = search_time();
				if ((long)(current_time - last_reply_time) > k_system_link_reply_timeout)
				{
					memset(entry, 0, sizeof(*entry));
					g_network_link_globals.system_link.has_list_changed = true;
				}
			}
		}
	}
}

// Stores a host's reply in the list. It refreshes the slot with the same host address or takes the first free slot.
// With no match or free slot, the host's stage in the game determines which entry it can replace.
// e_session_manager_state numbers these stages, with pre-game before in-game.
// A public game with a nonzero state can replace the last slot with a higher state number.
// @retail 0xb2fc0
void __stdcall system_link_search_store_reply(s_network_message_search_reply const *message)
{
	if (g_network_link_globals.system_link.active)
	{
		long free_index = NONE;
		long match = NONE;
		long replacement = NONE;
		for (long i = 0; i < g_network_link_globals.search_slot_count; i++)
		{
			s_session_search_result *entry = SEARCH_RESULT(g_network_link_globals.search_results, i);
			if (!entry->used)
			{
				if (free_index == NONE)
					free_index = i;
			}
			else if (memcmp(&entry->description.host_address, &message->description.host_address,
				sizeof(entry->description.host_address)) == 0)
			{
				match = i;
				break;
			}
			else if (message->description.state != _session_manager_state_none &&
				message->description.privacy == _network_session_privacy_public &&
				message->description.state < entry->description.state)
				replacement = i;
		}
		long index = match != NONE ? match : (free_index != NONE ? free_index : (replacement != NONE ? replacement : NONE));
		if (index != NONE)
		{
			s_session_search_result *entry = SEARCH_RESULT(g_network_link_globals.search_results, index);
			if (index != match)
				memset(entry, 0, sizeof(*entry));
			if (memcmp(&entry->description, &message->description, sizeof(entry->description)) != 0)
			{
				memcpy(&entry->description, &message->description, sizeof(entry->description));
				entry->description_changed = true;
				g_network_link_globals.system_link.has_list_changed = true;
			}
			entry->used = true;
			entry->time_found = search_time();
			entry->reply_received = true;
		}
	}
}

// Stops the search and frees the shared list. The number of callers stays unchanged.
// Closing or stopping a search calls session_search_end out of line to match the original's code.
__declspec(noinline) void session_search_end(void);

// Starts the online or System Link search and returns true if the search is active.
// Allocates the shared list if there is none. If the search fails to start after allocation,
// the next attempt reuses the list.
// @retail 0xb3610
bool session_search_begin(void)
{
	bool result = false;
	if (!g_session_search_globals.sessions)
		g_session_search_globals.sessions = (s_session_search_result *)g_session_search_globals.allocator->allocate(
			g_session_search_globals.session_capacity * sizeof(s_session_search_result));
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

// Stops the running search and frees the list for all callers. They stay counted for a restart.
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

// Finds the record of a probe by its handle, or returns NULL. The low 16 bits select a slot. The salt in the high bits,
// a number that changes with each use of the slot, rejects the handle of an earlier probe.
PRIVATE __forceinline s_qos_lookup *search_qos_lookup_get(long handle)
{
	s_qos_lookup *result = NULL;
	if (g_transport_and_bandwidth_globals.are_qos_attempts_available && handle != NONE)
	{
		s_record_pool *pool = g_transport_and_bandwidth_globals.qos_attempts;
		long index = handle & k_record_pool_index_mask;
		if (index < pool->high_water_index)
		{
			s_qos_lookup *element = (s_qos_lookup *)(pool->data + pool->size * index);
			if (element->salt && element->salt == (handle >> k_record_pool_salt_shift))
				result = element;
		}
	}
	return result;
}

// Collects the results of the online search and then the descriptions from the probes of their hosts.
// Once the search returns, each result and its probe share the same index.
// The probe owns the reply data, so the search decodes each description before releasing the probes.
// @retail 0xb3200
void online_search_update(void)
{
	// The sessions found give their space to the list of machines to probe, as in the original.
	union
	{
		s_online_match_session_info results[k_qos_maximum_targets];
		s_qos_target targets[k_qos_maximum_targets];
	} buffer;
	byte description[sizeof(s_session_description)];

	// The search itself. When it is done, ask each session found for its description.
	if (g_online_search_globals.task_index != NONE)
	{
		switch (online_task_poll(g_online_search_globals.task_index))
		{
		case _online_task_started:
			break;
		case _online_task_has_first_results:
			break;
		case _online_task_finished:
		{
			// The low word goes in as the slot limit and comes back as the number of results written.
			long capacity_then_count = g_online_search_globals.capacity;
			online_match_search_get_results(g_online_search_globals.task_index, buffer.results, (word *)&capacity_then_count);
			memset(g_online_search_globals.entries, 0, g_online_search_globals.capacity * sizeof(s_session_search_result));
			long count = (word)capacity_then_count;
			for (long i = 0; i < count; i++)
				session_search_result_initialize(&buffer.results[i],
					SEARCH_RESULT(g_online_search_globals.entries, i));

			// Replace the previous probes with one target per new list entry.
			if (g_online_search_globals.qos_handle != NONE)
			{
				qos_release(g_online_search_globals.qos_handle);
				g_online_search_globals.qos_handle = NONE;
			}
			if ((word)capacity_then_count > 0)
			{
				for (long i = 0; i < count; i++)
				{
					s_session_search_result *entry = SEARCH_RESULT(g_online_search_globals.entries, i);
					buffer.targets[i].session_id = entry->session_id;
					buffer.targets[i].key = entry->key;
					buffer.targets[i].address = entry->address;
				}
				g_online_search_globals.qos_handle = qos_lookup(_qos_lookup_eight_probes, count,
					k_session_probe_bits_per_second, buffer.targets);
			}
		}
		// Fall through after starting the probes. They can run after the search task closes.
		default:
			if (g_online_search_globals.task_index != NONE)
			{
				online_task_close(g_online_search_globals.task_index);
				g_online_search_globals.task_index = NONE;
			}
			break;
		}
	}

	// Changes in probe status can update a row while other hosts are still being probed.
	if (g_online_search_globals.qos_handle != NONE)
	{
		long count = 0;
		s_qos_lookup *lookup = search_qos_lookup_get(g_online_search_globals.qos_handle);
		if (lookup)
			count = lookup->qos->cxnqos;
		for (long i = 0; i < count; i++)
		{
			long status = qos_target_status(g_online_search_globals.qos_handle, i);
			s_session_search_result *entry = SEARCH_RESULT(g_online_search_globals.entries, i);
			if (status != entry->qos_status)
			{
				entry->qos_status = status;
				if (status == _qos_target_partial || status == _qos_target_answered)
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
				else if (status == _qos_target_disabled)
					entry->reply_received = true;
			}
		}

		// Once all targets finish, release the buffers that held their replies.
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

// Opens the shared search for one caller and returns true if the caller must later close it.
// An online search stays open to new callers even after its query and probes finish.
// Later callers share the first caller's capacity, allocator and search type. Only successful opens count.
// A failed first open can leave the list allocated. The next open then uses that list even with another
// capacity or allocator.
// @retail 0xb3570
bool session_search_open(long count, c_data_allocator *allocator, bool online)
{
	bool result;

	if (g_session_search_globals.active_count <= 0)
	{
		g_session_search_globals.session_capacity = count;
		g_session_search_globals.online = online;
		g_session_search_globals.allocator = allocator;
	}
	result = session_search_begin();
	if (result)
		g_session_search_globals.active_count++;
	return result;
}

// Closes the search for one caller. The last one releases the list and its allocator reference.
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

// Starts or stops the search without changing the number of callers that have it open.
// Stopping frees the results for all callers.
// @retail 0xb35d0
void session_search_set_running(bool start)
{
	if (start)
		session_search_begin();
	else
		session_search_end();
}
