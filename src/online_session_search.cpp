// @flags /O2 /arch:SSE /Gr
/* Matchmaking probes and scores sessions from the online service. The search widens the level
   range until it finds a suitable match or reaches its limits. The service also lets the game
   remove a listing or look up a session by ID. */

#include "transport_and_player_cache.h"
#include "base_definitions.h"
#include "globals.h"
#include "online_tasks.h"
#include "online_attributes.h"
#include "network_configuration_records.h"
#include "network_qos.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include <stdlib.h>

#define MAXIMUM_SEARCH_RESULTS 50

void online_task_close(long task_index);
long online_task_new_if_logged_on(void);
void qos_release(long handle);

/* This block belongs to the network heap. */
static inline void free_block(void *block)
{
	long info;
	g_network_heap.allocator->allocator->get_info(block, &info);
	s_allocator_globals *globals = g_network_heap.allocator;
	globals->allocator->release(block, NONE);
	if (block != 0)
		globals->count--;
}

static inline s_online_operation_record *online_task_try_and_get(long task_index)
{
	s_online_operation_record *task = 0;
	if (task_index != NONE)
	{
		s_record_pool *data = g_online_tasks;
		long absolute_index = task_index & 0xffff;
		if (absolute_index < data->high_water_index)
		{
			s_online_operation_record *candidate = (s_online_operation_record *)(data->data + data->size * absolute_index);
			if (candidate->salt != 0 && candidate->salt == (task_index >> 16))
				task = candidate;
		}
	}
	return task;
}

/* A decoded probe reply fills the 0x14c bytes after the validity flag and padding. */
struct s_search_result_details
{
	bool valid;
	byte unknown01[5];
	short session_kind;
	byte unknown08[0x18 - 0x8];
	XNKID session_id;
	XNKEY session_key;
	XNADDR session_address;
	byte unknown54[0x68 - 0x54];
	long open_slot_count;
	byte unknown6c[0x150 - 0x6c];
};

/* The online query supplies s_match_result_data in search_result. A seen session has already been
   tried or rejected. Only candidates remain eligible for selection. Probe kind 1 requests the first
   reply and kind 0 measures connection quality. */
struct s_search_result
{
	bool valid;
	bool is_candidate;
	bool seen;
	byte unknown03;
	long original_index;
	bool unknown08;
	byte unknown09[3];
	byte search_result[0x68];
	bool has_latency_measurement;
	bool has_initial_reply;
	byte unknown76[2];
	long probe_kind;
	long qos_target_index;
	long qos_status;
	s_qos_result qos;
	s_search_result_details details;
	long unknown1f4;
	long match_score;
	long rating_difference;
	long capped_session_time;
};

/* State 0 means the search ended, 1 means it is running and 2 means it was stopped.
   State 4 records a query that failed to start. State 5 records a zero probe handle.
   rating_expansion counts levels added to each end of the range. NONE permits any level. */
struct s_session_search
{
	bool active;
	byte unknown01[3];
	dword start_time;
	long state;
	byte unknown0c[8];
	bool is_party_limited;
	byte unknown15[7];
	long rating_expansion;
	long maximum_rating_expansion;
	byte unknown24[0x34 - 0x24];
	long minimum_score;
	byte unknown38[0x70 - 0x38];
	long task_index;
	long qos_handles[2];
	long qos_counts[2];
	long result_count;
	long result_buffer_size;
	s_search_result *results;
	void *previous_results;
	long seen_count;
	long seen_capacity;
	long seen_buffer_size;
	XNKID *seen;
};

/* The selected session carries the median round trip time in value. */
struct s_search_session
{
	long kind;
	XNKID id;
	XNKEY key;
	XNADDR address;
	long value;
};

bool transport_title_address_update(void);

#define FLOOR(n, floor) ((n) < (floor) ? (floor) : (n))
#define CEILING(n, ceiling) ((n) > (ceiling) ? (ceiling) : (n))
#define SEARCH_LONG(object, offset) (*(long *)((byte *)(object) + (offset)))
#define SEARCH_FLAG(object, offset) (*(bool *)((byte *)(object) + (offset)))

typedef bool (__stdcall *t_search_compare)(void const *, void const *, void const *);
void array_quicksort(void *elements, unsigned long count, unsigned long element_size, t_search_compare compare, void const *context);

struct s_long7
{
	long v[7];
};

struct s_match_result_data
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

void online_match_properties_from_attributes(s_long7 *out, const __int64 *in);
long online_match_search(s_range_input const *input);

// A lookup returns the first session and its slot counts even if the seven properties cannot be read.
// @retail 0x90160
bool online_match_get_found_session(long task_index, s_match_result_data *result)
{
	s_online_operation_record *task = online_task_try_and_get(task_index);
	bool success = false;
	if (task && online_logon_connected() && (task->flags & 4))
	{
		PXONLINE_MATCH_SEARCHRESULT *results;
		DWORD count;
		if (SUCCEEDED(XOnlineMatchSearchGetResults((XONLINETASK_HANDLE)task->handle, &results, &count)) && count > 0)
		{
			memset(result, 0, sizeof(*result));
			result->address = results[0]->HostAddress;
			result->key = results[0]->KeyExchangeKey;
			result->id = results[0]->SessionID;
			result->public_filled = results[0]->dwPublicFilled;
			result->public_open = results[0]->dwPublicOpen;
			result->private_filled = results[0]->dwPrivateFilled;
			result->private_open = results[0]->dwPrivateOpen;
			success = true;
			if (results[0]->dwNumAttributes == 7)
			{
				__int64 properties[7];
				if (SUCCEEDED(XOnlineMatchSearchParse(results[0], results[0]->dwNumAttributes, g_online_match_attribute_spec_table, properties)))
					online_match_properties_from_attributes(&result->properties, properties);
			}
		}
	}
	return success;
}

/* The minimum score moves from the initial score toward the final score as the range widens.
   An unrestricted search or a range with no room to expand uses the final score. */
static inline void session_search_set_minimum_score(s_session_search *search)
{
	if (search->rating_expansion != NONE && search->maximum_rating_expansion > 0)
		search->minimum_score = (long)((real)g_network_configuration.initial_search_score + ((real)search->rating_expansion / (real)search->maximum_rating_expansion) * ((real)g_network_configuration.final_search_score - (real)g_network_configuration.initial_search_score));
	else
		search->minimum_score = g_network_configuration.final_search_score;
}

extern "C" void _ReadWriteBarrier(void);

// The query widens both ends of the level range within the hopper's limits.
// An unrestricted search omits both bounds.
// @retail 0x90b30
void session_search_start_query(s_session_search *search)
{
	long current = search->rating_expansion;
	if (current != NONE)
	{
		SEARCH_LONG(search, 0x30) = FLOOR(SEARCH_LONG(search, 0x68) - current, SEARCH_LONG(search, 0x60));
		SEARCH_FLAG(search, 0x2c) = true;
		SEARCH_FLAG(search, 0x24) = true;
		SEARCH_LONG(search, 0x28) = CEILING(SEARCH_LONG(search, 0x50) + current, SEARCH_LONG(search, 0x64));
	}
	else
	{
		SEARCH_FLAG(search, 0x2c) = false;
		SEARCH_FLAG(search, 0x24) = false;
	}
	session_search_set_minimum_score(search);
	s_range_input input;
	memset(&input, 0, sizeof(input));
	input.x = SEARCH_LONG(search, 0x10);
	input.y = SEARCH_LONG(search, 0x4c);
	input.count = SEARCH_LONG(search, 0x38);
	input.has_max = SEARCH_FLAG(search, 0x24);
	input.max = SEARCH_LONG(search, 0x28);
	input.has_min = SEARCH_FLAG(search, 0x2c);
	input.min = SEARCH_LONG(search, 0x30);
	memset(search->results, 0, search->result_buffer_size);
	memset(search->previous_results, 0, search->result_buffer_size);
	input.has_count = true;
	search->task_index = online_match_search(&input);
	if (search->task_index == NONE)
		search->state = 4;
	else
		search->start_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
}

struct s_qos_target
{
	XNKID kid;
	XNKEY key;
	XNADDR xna;
};

long qos_lookup(long kind, long count, long bits_per_second, s_qos_target *targets);

struct s_match_session_id_view
{
	byte field_0[0x10];
	XNKID session_id;
};

// Returns the deletion task index or NONE. If starting the task fails with 0x80155100,
// unavailable tells the caller to discard the listing immediately.
// @retail 0x90020
long online_match_session_delete(s_search_session const *session, bool *unavailable)
{
	bool service_unavailable = false;
	online_task_exists(8, 0xff);
	long task_index = online_task_new_if_logged_on();
	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_and_get(task_index);
		if (task)
		{
			HRESULT result = XOnlineMatchSessionDelete(((s_match_session_id_view const *)session)->session_id, NULL, (PXONLINETASK_HANDLE)&task->handle);
			if (SUCCEEDED(result))
			{
				task->flags = 1;
				task->type = 8;
				task->controller_index = NONE;
			}
			else
			{
				if (result == 0x80155100)
					service_unavailable = true;
				online_task_close(task_index);
				task_index = NONE;
			}
		}
	}
	*unavailable = service_unavailable;
	return task_index;
}

// Starts looking up a listed session by its id. Returns the task index, or NONE. The limit on running lookups
// never applies, because online_task_exists counts no further than 1.
// @retail 0x900e0
long online_match_session_find(XNKID const *session_id)
{
	if (online_task_exists(9, 0xff) > 2)
		return NONE;
	long task_index = online_task_new_if_logged_on();
	s_online_operation_record *task = online_task_from_index(task_index);
	if (task)
	{
		if (SUCCEEDED(XOnlineMatchSessionFindFromID(*session_id, NULL, (PXONLINETASK_HANDLE)&task->handle)))
		{
			task->flags = 1;
			task->type = 9;
			task->controller_index = NONE;
			return task_index;
		}
		online_task_close(task_index);
		return NONE;
	}
	return task_index;
}

/* The network heap reports the block size through info before releasing the block. */
static inline void release_block(void *block, long *info)
{
	g_network_heap.allocator->allocator->get_info(block, info);
	s_allocator_globals *globals = g_network_heap.allocator;
	g_network_heap.allocator->allocator->release(block, NONE);
	if (block != 0)
		globals->count--;
}

/* Stopping the search closes the query and both sets of probes and frees all three buffers. */
// @retail 0x90c80
void __stdcall session_search_stop(byte *p)
{
	/* The parameter also takes each block's size below. Written this way to match the original's code. */
	s_session_search *search = (s_session_search *)p;
	if (search->state == 1)
		search->state = 2;
	if (search->task_index != NONE)
	{
		online_task_close(search->task_index);
		search->task_index = NONE;
	}
	if (search->qos_handles[0] != NONE)
	{
		qos_release(search->qos_handles[0]);
		search->qos_handles[0] = NONE;
	}
	if (search->qos_handles[1] != NONE)
	{
		qos_release(search->qos_handles[1]);
		search->qos_handles[1] = NONE;
	}
	if (search->previous_results)
	{
		release_block(search->previous_results, (long *)&p);
		search->previous_results = 0;
	}
	if (search->results)
	{
		release_block(search->results, (long *)&p);
		search->results = 0;
	}
	if (search->seen)
	{
		release_block(search->seen, (long *)&p);
		search->seen = 0;
	}
	search->active = false;
}

// @retail 0x91290
bool session_search_seen(s_session_search *search, XNKID const *id)
{
	bool seen = false;
	for (long i = 0; i < search->seen_count && !seen; i++)
	{
		if (memcmp(&search->seen[i], id, sizeof(XNKID)) == 0)
			seen = true;
	}
	return seen;
}

struct s_online_match_result;
void online_match_search_get_results(long task_index, s_online_match_result *output, word *capacity);

// Sessions seen in earlier queries still count toward the total but cannot become candidates.
// @retail 0x902b0
void session_search_collect_results(s_session_search *search)
{
	s_match_result_data found_sessions[50];
	long query_task = search->task_index;
	if (query_task != NONE)
	{
		long status = online_task_poll(query_task);
		if (status < 0)
			goto close_query;
		if (status <= 1)
			return;
		if (status == 2)
		{
			word found_count = 50;
			online_match_search_get_results(query_task, (s_online_match_result *)found_sessions, &found_count);
			search->result_count = found_count;
			long result_index = 0;
			for (; result_index < search->result_count; result_index++)
			{
				search->results[result_index].valid = true;
				search->results[result_index].seen = session_search_seen(search, &found_sessions[result_index].id);
				search->results[result_index].is_candidate = !search->results[result_index].seen;
				search->results[result_index].unknown08 = true;
				search->results[result_index].original_index = result_index;
				memcpy(search->results[result_index].search_result, &found_sessions[result_index], sizeof(found_sessions[result_index]));
				search->results[result_index].qos_target_index = NONE;
				*(word *)&search->results[result_index].has_latency_measurement = 0;
			}
			for (; result_index < 50; result_index++)
				search->results[result_index].valid = false;
		}
close_query:
		if (search->task_index != NONE)
		{
			online_task_close(search->task_index);
			search->task_index = NONE;
		}
	}
}

static inline XNKID const *search_result_id(s_search_result const *result)
{
	return (XNKID const *)(result->search_result + 0x10);
}

// The search drops this candidate and saves its ID for later queries if the list has room.
// @retail 0x912d0
void session_search_mark_seen(s_session_search *search, s_search_result *result)
{
	if (!result->seen)
	{
		XNKID const *id = search_result_id(result);
		result->seen = true;
		result->is_candidate = false;
		if (!session_search_seen(search, id) && search->seen_count < search->seen_capacity)
		{
			search->seen[search->seen_count] = *id;
			search->seen_count++;
		}
	}
}

struct s_session_message_values;
bool matchmaking_session_decode_buffer(byte const *data, long size, s_session_message_values *values);
long network_clock_now(void);
bool qos_is_complete(long handle);
long qos_target_status(long handle, long index);

// A failed probe or unreadable reply marks the session as seen. When the batch finishes,
// the search clears any outstanding target indices so those candidates can be probed again.
// @retail 0x905a0
void __stdcall session_search_read_probes(s_session_search *search, long kind)
{
	if (search->qos_handles[kind] != NONE)
	{
		bool complete = qos_is_complete(search->qos_handles[kind]);
		for (long i = 0; i < MAXIMUM_SEARCH_RESULTS; i++)
		{
			s_search_result *entry = &search->results[i];
			if (entry->valid && entry->is_candidate && entry->qos_target_index != NONE && entry->probe_kind == kind)
			{
				long state = qos_target_status(search->qos_handles[kind], entry->qos_target_index);
				if (state != entry->qos_status)
				{
					entry->qos_status = state;
					switch (state)
					{
					case 0: break;
					case 1: break;
					case 2: break;
					case 3: session_search_mark_seen(search, entry); break;
					case 4: session_search_mark_seen(search, entry); break;
					case 5:
						{
							if (!qos_target_result(search->qos_handles[kind], entry->qos_target_index, &entry->qos))
								session_search_mark_seen(search, entry);
							else if (!entry->qos.data_size)
								session_search_mark_seen(search, entry);
							else
							{
								dword values[0x53];
								if (matchmaking_session_decode_buffer(entry->qos.data, entry->qos.data_size, (s_session_message_values *)values))
								{
									memcpy((byte *)entry + 0xa8, values, sizeof(values));
									SEARCH_FLAG(entry, 0xa4) = true;
									SEARCH_LONG(entry, 0x1f4) = network_clock_now();
									((bool *)&entry->has_latency_measurement)[kind] = true;
									entry->qos_target_index = NONE;
								}
								else
									session_search_mark_seen(search, entry);
								entry->qos.data_size = 0;
								entry->qos.data = 0;
							}
						}
						break;
					default: __assume(0);
					}
				}
			}
		}
		if (complete)
		{
			for (long i = 0; i < MAXIMUM_SEARCH_RESULTS; i++)
			{
				s_search_result *entry = &search->results[i];
				if (entry->valid && entry->is_candidate && entry->qos_target_index != NONE && entry->probe_kind == kind)
					entry->qos_target_index = NONE;
			}
			if (search->qos_handles[kind] != NONE)
			{
				qos_release(search->qos_handles[kind]);
				search->qos_handles[kind] = NONE;
			}
		}
	}
}

// Marks as seen the result that belongs to a session, so that the search does not choose it again.
// @retail 0x91320
void session_search_mark_session(s_session_search *search, s_search_session const *session)
{
	if (search->active)
	{
		for (s_search_result *result = search->results; result < search->results + MAXIMUM_SEARCH_RESULTS; result++)
		{
			if (result->valid && result->has_latency_measurement && memcmp(&session->id, (byte *)result + 0xbc, sizeof(XNKID)) == 0)
			{
				session_search_mark_seen(search, result);
				return;
			}
		}
	}
}

// Counts all valid results and their public players, including sessions already seen.
// An unrestricted query reports the maximum expansion as its step and one more as the limit.
// @retail 0x91380
void session_search_get_progress(s_session_search *search, long *first, long *last, long *count, long *total)
{
	if (search->active)
	{
		long start;
		long end;
		if (search->is_party_limited)
		{
			end = search->maximum_rating_expansion;
			start = search->rating_expansion;
		}
		else
		{
			long current = search->maximum_rating_expansion;
			long previous = search->rating_expansion;
			end = current + 1;
			if (previous != NONE)
				start = previous;
			else
				start = current;
		}
		long result_count = 0;
		long result_total = 0;
		for (s_search_result *result = search->results; result < search->results + MAXIMUM_SEARCH_RESULTS; result++)
		{
			if (result->valid)
			{
				result_count++;
				result_total += *(long *)((byte *)result + 0x48);
			}
		}
		*first = start;
		*last = end;
		*count = result_count;
		*total = result_total;
	}
}

/* The comparison returns true when a belongs after b. Higher scores come first. Ties favor shorter
   round trips when a has a measurement, then closer average levels and fewer open slots. */
// @retail 0x90f10
bool __stdcall session_search_result_precedes(void const *a, void const *b, void const *context)
{
	s_search_result const *first = (s_search_result const *)a;
	s_search_result const *second = (s_search_result const *)b;
	if (first->match_score < second->match_score)
		return true;
	if (first->match_score > second->match_score)
		return false;
	if (first->has_latency_measurement)
	{
		if (first->qos.rtt_median > second->qos.rtt_median)
			return true;
		if (first->qos.rtt_median < second->qos.rtt_median)
			return false;
	}
	if (first->rating_difference > second->rating_difference)
		return true;
	if (first->rating_difference < second->rating_difference)
		return false;
	if (first->details.open_slot_count > second->details.open_slot_count)
		return true;
	if (first->details.open_slot_count < second->details.open_slot_count)
		return false;
	return false;
}

static inline bool session_search_version_allowed(long type, long lower, long upper)
{
	return type == 4 && lower >= 0x2651 && upper <= 0x2651;
}

// The search excludes the local host and checks party size and levels against the listing until a
// probe supplies those values. The reply also allows protocol and build checks and rules out a
// duplicate team identity in team hoppers. Bit zero in the size mask represents one player.
// @retail 0x90d90
bool __stdcall session_search_result_allowed(s_session_search *search, s_search_result *entry)
{
	bool result = true;
	long minimum;
	long mask;
	long maximum;
	if (SEARCH_FLAG(entry, 0xa4))
	{
		mask = SEARCH_LONG(entry, 0x110);
		minimum = SEARCH_LONG(entry, 0x12c);
		maximum = SEARCH_LONG(entry, 0x124);
	}
	else
	{
		mask = SEARCH_LONG(entry, 0x70);
		minimum = SEARCH_LONG(entry, 0x64);
		maximum = SEARCH_LONG(entry, 0x68);
	}
	if (SEARCH_FLAG(entry, 0xa4))
	{
		long protocol = SEARCH_LONG(entry, 0xac);
		long upper = *(volatile long *)((byte *)entry + 0xb4);
		dword lower = *(volatile long *)((byte *)entry + 0xb0);
		if (!session_search_version_allowed(protocol, lower, upper))
			return false;
	}
	if (g_transport_globals.initialized && g_transport_globals.started)
		transport_title_address_update();
	bool address_valid = g_transport_and_bandwidth_globals.has_own_address;
	XNADDR address = (*(XNADDR *)g_transport_and_bandwidth_globals.title_xnet_address);
	if (address_valid && memcmp(&address, (byte *)entry + 0x24, sizeof(address)) == 0)
		return false;
	if (SEARCH_FLAG(entry, 0xa4) && SEARCH_FLAG(search, 0x15) != 0)
	{
		long count = SEARCH_LONG(entry, 0x130);
		if (count > 0)
		{
			for (long i = 0; i < count; i++)
			{
				if (memcmp((byte *)entry + 0x134 + i * 12, 0x3d + (byte *)search, 12) == 0)
					result = false;
			}
			if (!result)
				goto done;
		}
	}
	if (!(mask & (1 << (SEARCH_LONG(search, 0x38) - 1))))
		result = false;
	if (SEARCH_FLAG(search, 0x2c) && minimum < SEARCH_LONG(search, 0x30))
		result = false;
	if (SEARCH_FLAG(search, 0x24) && maximum > SEARCH_LONG(search, 0x28))
		return false;
done:
	return result;
}

// A change anywhere in the results triggers a full rescore and sort. Scores use the level gap,
// exact party fit, capped age in seconds, language pair and median round trip time.
// A party meeting both bandwidth thresholds earns a bonus if the host falls below either one.
// @retail 0x91000
void __stdcall session_search_score_and_sort(s_session_search *search)
{
	if (memcmp(search->previous_results, search->results, search->result_buffer_size) == 0)
		return;
	s_search_result *entry = search->results;
	s_search_result *results_end = entry + MAXIMUM_SEARCH_RESULTS;
	for (; entry < results_end; entry++)
	{
		s_search_result_details *details = &entry->details;
		entry->match_score = 0;
		if (entry->valid && entry->is_candidate && !session_search_result_allowed(search, entry))
			entry->is_candidate = false;
		if (entry->valid && entry->is_candidate)
		{
			bool has_details = details->valid;
			long kind;
			long value;
			long count;
			if (has_details)
			{
				value = SEARCH_LONG(details, 0x7c);
				kind = details->open_slot_count;
				count = SEARCH_LONG(details, 0x78);
			}
			else
			{
				kind = SEARCH_LONG(entry, 0x60);
				value = SEARCH_LONG(entry, 0x5c);
				count = SEARCH_LONG(entry, 0x6c);
			}
			entry->rating_difference = abs(value - SEARCH_LONG(search, 0x4c));
			if (entry->rating_difference <= g_network_configuration.rewarded_level_gap)
				entry->match_score += g_network_configuration.equal_level_bonus - ((g_network_configuration.equal_level_bonus -
					g_network_configuration.level_bonus_baseline) / (g_network_configuration.rewarded_level_gap + 1)) * entry->rating_difference;
			if (kind == SEARCH_LONG(search, 0x38))
				entry->match_score += g_network_configuration.exact_fit_bonus;
			long bounded = count < 0 ? 0 : (count > g_network_configuration.maximum_scored_session_time ? g_network_configuration.maximum_scored_session_time : count);
			entry->capped_session_time = bounded;
			entry->match_score = (long)(entry->match_score + bounded * g_network_configuration.session_age_weight);
			if (has_details)
			{
				if ((SEARCH_LONG(details, 0x54) < g_network_configuration.search_download_threshold ||
					SEARCH_LONG(details, 0x58) < g_network_configuration.search_upload_threshold) &&
					SEARCH_LONG(search, 0x58) >= g_network_configuration.search_download_threshold &&
					SEARCH_LONG(search, 0x5c) >= g_network_configuration.search_upload_threshold)
					entry->match_score += g_network_configuration.host_upgrade_bonus;
				entry->match_score += g_network_configuration.language_scores[SEARCH_LONG(search, 0x6c)][SEARCH_LONG(details, 0x14)];
			}
			if (entry->has_latency_measurement)
			{
				real value = entry->qos.rtt_median * 0.01f;
				value = value < 0.0f ? 0.0f : (value > 9.0f ? 9.0f : value);
				long index = (long)value;
				long score;
				if (index < 9)
				{
					real lower = (real)g_network_configuration.latency_scores[index];
					real upper = (real)g_network_configuration.latency_scores[index + 1];
					score = (long)(lower + (value - index) * (upper - lower));
				}
				else
					score = g_network_configuration.latency_scores[9];
				entry->match_score += score;
			}
		}
	}
	array_quicksort(search->results, MAXIMUM_SEARCH_RESULTS, sizeof(s_search_result), session_search_result_precedes, 0);
	memcpy(search->previous_results, search->results, search->result_buffer_size);
}

static inline long session_search_elapsed(dword start_time)
{
	return (long)((g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount()) - start_time);
}

// The first measured candidate at or above the minimum score wins once all candidates have measurements.
// After the partial results delay, a quarter of the candidates rounded down suffices.
// A null session lets the caller test readiness without copying the winner.
// @retail 0x91400
bool session_search_select(s_session_search *search, s_search_session *session)
{
	bool result = false;
	s_search_result *selected = 0;
	long candidate_count = 0;
	long ready_count = 0;
	if (search->active)
	{
		for (s_search_result *entry = search->results; entry < search->results + MAXIMUM_SEARCH_RESULTS; entry++)
		{
			if (entry->valid && entry->is_candidate)
			{
				candidate_count++;
				if (entry->has_latency_measurement)
				{
					ready_count++;
					if (entry->match_score >= search->minimum_score && selected == 0)
						selected = entry;
				}
			}
		}
		bool ready = selected && (ready_count == candidate_count ||
			(ready_count >= (candidate_count >> 2) && session_search_elapsed(search->start_time) > g_network_configuration.partial_results_wait_time));
		if (ready)
		{
			if (session)
			{
				memset(session, 0, sizeof(*session));
				session->kind = selected->details.session_kind;
				session->id = selected->details.session_id;
				session->key = selected->details.session_key;
				session->address = selected->details.session_address;
				session->value = selected->qos.rtt_median;
			}
			result = true;
		}
	}
	return result;
}

// Kind 1 requests the initial reply. Kind 0 then measures connection quality when the measurement
// is missing or expired. The original tests for a zero handle here, although qos_lookup returns
// NONE on failure.
// @retail 0x90420
void __stdcall session_search_start_probes(s_session_search *search, long kind)
{
	if (search->qos_handles[kind] == NONE)
	{
		long target_count = 0;
		s_qos_target targets[MAXIMUM_SEARCH_RESULTS];
		for (long i = 0; i < MAXIMUM_SEARCH_RESULTS; i++)
		{
			s_search_result *entry = &search->results[i];
			if (entry->valid && entry->is_candidate)
			{
				bool should_probe = false;
				if (!((bool *)&entry->has_latency_measurement)[kind])
					should_probe = true;
				if (kind == 0)
				{
					if (entry->has_latency_measurement && session_search_elapsed(SEARCH_LONG(entry, 0x1f4)) > g_network_configuration.search_probe_expiry_time)
						should_probe = true;
					should_probe = should_probe && entry->has_initial_reply;
				}
				if (should_probe)
				{
					targets[target_count].kid = *(XNKID *)(entry->search_result + 0x10);
					targets[target_count].key = *(XNKEY *)entry->search_result;
					targets[target_count].xna = *(XNADDR *)(entry->search_result + 0x18);
					entry->probe_kind = kind;
					entry->qos_target_index = target_count;
					target_count++;
					entry->qos_status = 0;
				}
			}
		}
		if (target_count > 0)
		{
			search->qos_handles[kind] = qos_lookup(kind, target_count, g_network_configuration.search_probe_bandwidth, targets);
			if (search->qos_handles[kind])
				search->qos_counts[kind] = target_count;
			else
				search->state = 5;
		}
	}
}

// If no session qualifies, the search widens by one level and eventually drops the level limits
// where the hopper allows it. At the widest range only a full batch warrants another query.
// The overall result limit ends the search even after a full batch.
// @retail 0x90f70
void session_search_advance(s_session_search *search)
{
	if (search->state != 0 && search->task_index == NONE && search->qos_handles[0] == NONE &&
		search->qos_handles[1] == NONE && !session_search_select(search, 0))
	{
		bool has_widened = false;
		long found_count = search->result_count;
		long total_count = SEARCH_LONG(search, 0xc) + found_count;
		SEARCH_LONG(search, 0xc) = total_count;
		if (SEARCH_LONG(search, 0xc) >= g_network_configuration.maximum_search_result_count)
			goto end_search;
		{
			if (search->rating_expansion != NONE)
			{
				if (search->rating_expansion < search->maximum_rating_expansion)
				{
					search->rating_expansion++;
					has_widened = true;
				}
				else if (search->rating_expansion == search->maximum_rating_expansion && !search->is_party_limited)
				{
					search->rating_expansion = NONE;
					has_widened = true;
				}
			}
			if (found_count == MAXIMUM_SEARCH_RESULTS)
				goto start_query;
			if (!has_widened)
				goto end_search;
		}
start_query:
		session_search_start_query(search);
	}
	return;
end_search:
	search->state = 0;
}

struct s_surface_description;
s_surface_description *matchmaking_hopper_get(long index);
long matchmaking_hopper_maximum_party_size(s_surface_description *variant);
long matchmaking_hopper_lowest_matched_rating(long count, s_surface_description *variant);

/* The search reads these fields of s_surface_description from matchmaking_hopper.h. */
struct s_matchmaking_hopper_view
{
	long party_rule;
	byte field_4[0x518];
	char highest_matched_rating[128];
};

struct s_search_team_identity
{
	dword field_0[3];
};

/* If the first allocation fails, the search compacts the network heap and tries once more. */
PRIVATE inline void *session_search_allocate_block(long size)
{
	s_allocator_globals *globals = g_network_heap.allocator;
	void *block = globals->allocator->allocate(size, 0, 0);
	if (!block)
	{
		globals->allocator->compact(0);
		block = globals->allocator->allocate(size, 0, 0);
	}
	if (block)
		globals->count++;
	return block;
}

static __forceinline long session_search_get_lowest_level(s_surface_description *description, long limit)
{
	return matchmaking_hopper_lowest_matched_rating(limit, description);
}

#pragma intrinsic(_ReadWriteBarrier)
#pragma inline_depth(0)
// The first query uses the party's levels within the hopper's limits. The return value is the active
// flag, which stays set if the query fails to start and stays unchanged if buffer allocation fails.
// The repeated heap calls and reuse of hopper_index for block sizes match the original's code.
// @retail 0x90880
bool session_search_start(s_session_search *search, long hopper_index, long party_size, long average_level, long maximum_level, long minimum_level, long downstream_bandwidth, long upstream_bandwidth, s_search_team_identity const *team_identity, long language)
{
	s_surface_description *hopper = matchmaking_hopper_get(hopper_index);
	_ReadWriteBarrier();
	search->result_buffer_size = 50 * sizeof(s_search_result);
	{
		long block_or_size = search->result_buffer_size;
		c_allocator *allocation_interface = g_network_heap.allocator->allocator;
		s_allocator_globals *globals = g_network_heap.allocator;
		void *buffer_or_heap = allocation_interface->allocate(block_or_size, 0, 0);
		if (!buffer_or_heap)
		{
			globals->allocator->compact(0);
			buffer_or_heap = globals->allocator->allocate(block_or_size, 0, 0);
		}
		if (buffer_or_heap)
			globals->count++;
		search->results = (s_search_result *)buffer_or_heap;
	}
	{
		long block_or_size = search->result_buffer_size;
		c_allocator *allocation_interface = g_network_heap.allocator->allocator;
		s_allocator_globals *globals = g_network_heap.allocator;
		void *buffer_or_heap = allocation_interface->allocate(block_or_size, 0, 0);
		if (!buffer_or_heap)
		{
			globals->allocator->compact(0);
			buffer_or_heap = globals->allocator->allocate(block_or_size, 0, 0);
		}
		if (buffer_or_heap)
			globals->count++;
		search->previous_results = buffer_or_heap;
	}
	search->seen_capacity = g_network_configuration.maximum_search_result_count;
	search->seen_buffer_size = search->seen_capacity * sizeof(XNKID);
	{
		long block_or_size = search->seen_buffer_size;
		c_allocator *allocation_interface = g_network_heap.allocator->allocator;
		s_allocator_globals *globals = g_network_heap.allocator;
		void *buffer_or_heap = allocation_interface->allocate(block_or_size, 0, 0);
		if (!buffer_or_heap)
		{
			globals->allocator->compact(0);
			buffer_or_heap = globals->allocator->allocate(block_or_size, 0, 0);
		}
		if (buffer_or_heap)
			globals->count++;
		search->seen = (XNKID *)buffer_or_heap;
	}
	if (search->results && search->previous_results && search->seen)
	{
		SEARCH_LONG(search, 0x6c) = language;
		SEARCH_LONG(search, 0x4c) = average_level;
		SEARCH_LONG(search, 0x50) = maximum_level;
		SEARCH_LONG(search, 0x54) = minimum_level;
		SEARCH_LONG(search, 0x10) = *(long volatile *)&hopper_index;
		s_matchmaking_hopper_view *hopper_view = (s_matchmaking_hopper_view *)hopper;
		search->is_party_limited = hopper_view->party_rule == 5 || hopper_view->party_rule == 2 || hopper_view->party_rule == 4;
		SEARCH_FLAG(search, 0x15) = hopper_view->party_rule == 5;
		SEARCH_LONG(search, 0x18) = matchmaking_hopper_maximum_party_size(hopper);
		long lowest = session_search_get_lowest_level(hopper, maximum_level);
		long highest = lowest;
		if (minimum_level >= lowest)
			highest = minimum_level;
		SEARCH_LONG(search, 0x60) = lowest;
		SEARCH_LONG(search, 0x68) = highest;
		long rating = hopper_view->highest_matched_rating[highest];
		long steps_down = highest - lowest;
		long steps_up = rating - maximum_level;
		long span = steps_up;
		if (steps_down > steps_up)
			span = steps_down;
		SEARCH_LONG(search, 0x64) = rating;
		search->maximum_rating_expansion = span;
		SEARCH_LONG(search, 0x38) = party_size;
		search->rating_expansion = 0;
		bool has_extra = team_identity != 0;
		SEARCH_FLAG(search, 0x3c) = has_extra;
		if (has_extra)
			*(s_search_team_identity *)((byte *)search + 0x3d) = *team_identity;
		SEARCH_LONG(search, 0x58) = downstream_bandwidth;
		SEARCH_LONG(search, 0x5c) = upstream_bandwidth;
		SEARCH_LONG(search, 0xc) = 0;
		search->seen_count = 0;
		search->active = true;
		search->state = 1;
		session_search_start_query(search);
	}
	else
	{
		if (search->results)
		{
			void *block_or_size = search->results;
			g_network_heap.allocator->allocator->get_info(block_or_size, &hopper_index);
			c_allocator *release_interface = g_network_heap.allocator->allocator;
			s_allocator_globals *buffer_or_heap = g_network_heap.allocator;
			release_interface->release(block_or_size, NONE);
			if (block_or_size)
				buffer_or_heap->count--;
			search->results = 0;
		}
		if (search->previous_results)
		{
			void *block_or_size = search->previous_results;
			g_network_heap.allocator->allocator->get_info(block_or_size, &hopper_index);
			c_allocator *release_interface = g_network_heap.allocator->allocator;
			s_allocator_globals *buffer_or_heap = g_network_heap.allocator;
			release_interface->release(block_or_size, NONE);
			if (block_or_size)
				buffer_or_heap->count--;
			search->previous_results = 0;
		}
		if (search->seen)
		{
			void *block_or_size = search->seen;
			g_network_heap.allocator->allocator->get_info(block_or_size, &hopper_index);
			c_allocator *release_interface = g_network_heap.allocator->allocator;
			s_allocator_globals *buffer_or_heap = g_network_heap.allocator;
			release_interface->release(block_or_size, NONE);
			if (block_or_size)
				buffer_or_heap->count--;
			search->seen = 0;
		}
	}
	return search->active;
}
#pragma inline_depth(255)
#pragma function(_ReadWriteBarrier)

// Each update scores the latest replies before starting more probes or widening the search.
// @retail 0x90840
void session_search_update(s_session_search *search)
{
	if (search->active)
	{
		session_search_collect_results(search);
		session_search_read_probes(search, 0);
		session_search_read_probes(search, 1);
		session_search_score_and_sort(search);
		session_search_start_probes(search, 0);
		session_search_start_probes(search, 1);
		session_search_advance(search);
	}
}
