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
#include "online_session_search.h"
#include "network_session_codecs.h"
#include "array_sort.h"
#include "online_match_attributes.h"
#include "online_matchmaking.h"
#include "session_channel_observer.h"
#include "matchmaking_hopper.h"
#include "matchmaking_hopper_list.h"
#include "network_session_records.h"
#include "session_search_results.h"
#include <stddef.h>

#define MAXIMUM_SEARCH_RESULTS k_maximum_match_search_results

/* What a probe of the found sessions is for. The kinds of qos_lookup are the same. */
enum e_search_probe
{
	_search_probe_quality = _qos_lookup_eight_probes,          /* the round trip time */
	_search_probe_first_reply = _qos_lookup_default_probes,    /* the description of the session */

	k_search_probe_count = k_qos_lookup_kind_count
};

static inline s_online_operation_record *online_task_try_and_get(long task_index)
{
	s_online_operation_record *task = 0;
	if (task_index != NONE)
	{
		s_record_pool *data = g_online_tasks;
		long absolute_index = task_index & 0xffff;
		if (absolute_index < data->high_water_index)
		{
			s_online_operation_record *candidate =
				(s_online_operation_record *)(data->data + data->size * absolute_index);
			if (candidate->salt != 0 && candidate->salt == (task_index >> 16))
				task = candidate;
		}
	}
	return task;
}

/* A decoded probe reply (s_session_description_payload) lies here from k_search_description_offset on. */
enum { k_search_description_offset = 4 };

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

/* The online query supplies s_online_match_session_info in search_result. A seen session has already been
   tried or rejected. Only candidates remain eligible for selection. */
struct s_search_result
{
	bool valid;
	bool is_candidate;
	bool seen;
	byte unknown03;
	long original_index;
	bool unknown08;
	byte unknown09[3];
	byte search_result[sizeof(s_online_match_session_info)];
	bool has_latency_measurement;
	bool has_initial_reply;
	byte unknown76[2];
	long probe_kind;                /* an e_search_probe */
	long qos_target_index;
	long qos_status;                /* an e_qos_target_status */
	s_qos_result qos;
	s_search_result_details details;
	long probe_time;                /* when the last reply came */
	long match_score;
	long rating_difference;
	long capped_session_time;
};

/* an XUID: the id of a clan */
enum { k_team_identity_size = 12 };

/* rating_expansion counts levels added to each end of the range. NONE permits any level. */
struct s_session_search
{
	bool active;
	byte unknown01[3];
	dword start_time;
	long state;                     /* an e_session_search_state */
	long total_result_count;        /* of all queries */
	long hopper_index;
	bool is_party_limited;
	bool matches_teams;             /* each party is a team of the match */
	byte unknown16[2];
	long maximum_party_size;
	long rating_expansion;
	long maximum_rating_expansion;
	/* the levels that the present query asks for */
	bool has_maximum_level;
	byte unknown25[3];
	long maximum_level;
	bool has_minimum_level;
	byte unknown2d[3];
	long minimum_level;
	long minimum_score;
	/* the party */
	long party_size;
	bool has_team_identity;
	byte team_identity[k_team_identity_size];
	byte unknown49[3];
	long average_level;
	long party_maximum_level;
	long party_minimum_level;
	long downstream_bandwidth;
	long upstream_bandwidth;
	/* the levels that the hopper allows, and the lowest one that the first query asks for */
	long lowest_level;
	long highest_level;
	long first_minimum_level;
	long language;
	long task_index;
	long qos_handles[k_search_probe_count];
	long qos_counts[k_search_probe_count];
	long result_count;
	long result_buffer_size;
	s_search_result *results;
	void *previous_results;
	long seen_count;
	long seen_capacity;
	long seen_buffer_size;
	XNKID *seen;
};

/* The selected session. */
struct s_search_session
{
	long kind;
	XNKID id;
	XNKEY key;
	XNADDR address;
	long median_round_trip_time;    /* milliseconds */
};

#define FLOOR(n, floor) ((n) < (floor) ? (floor) : (n))
#define CEILING(n, ceiling) ((n) > (ceiling) ? (ceiling) : (n))
/* The fields of an s_session_search as the original reaches them, by their offsets. */
#define SEARCH_LONG(search, field) (*(long *)((byte *)(search) + offsetof(s_session_search, field)))
#define SEARCH_FLAG(search, field) (*(bool *)((byte *)(search) + offsetof(s_session_search, field)))

/* The place in an s_search_result of a field of what the online service told of the session
   (s_online_match_session_info), and of the description that the session's host sent. */
#define RESULT_LISTING_OFFSET(field) \
	((long)(offsetof(s_search_result, search_result) + offsetof(s_online_match_session_info, field)))
#define RESULT_DESCRIPTION_OFFSET(field) \
	((long)(offsetof(s_search_result, details) + k_search_description_offset + \
		offsetof(s_session_description_payload, field)))
#define RESULT_HAS_DESCRIPTION(entry) (*(bool *)((byte *)(entry) + offsetof(s_search_result, details)))
#define RESULT_LISTING_LONG(entry, field) (*(long *)((byte *)(entry) + RESULT_LISTING_OFFSET(field)))
#define RESULT_DESCRIPTION_LONG(entry, field) (*(long *)((byte *)(entry) + RESULT_DESCRIPTION_OFFSET(field)))
#define DETAILS_LONG(details, field) \
	(*(long *)((byte *)(details) + (long)(k_search_description_offset + \
		offsetof(s_session_description_payload, field))))

typedef bool (__stdcall *t_search_compare)(void const *, void const *, void const *);

// A lookup returns the first session and its slot counts even if the seven properties cannot be read.
// @retail 0x90160
bool online_match_get_found_session(long task_index, s_online_match_session_info *result)
{
	s_online_operation_record *task = online_task_try_and_get(task_index);
	bool success = false;
	if (task && online_logon_connected() && (task->flags & _online_task_finished_flag))
	{
		PXONLINE_MATCH_SEARCHRESULT *results;
		DWORD count;
		if (SUCCEEDED(XOnlineMatchSearchGetResults((XONLINETASK_HANDLE)task->handle, &results, &count)) && count > 0)
		{
			memset(result, 0, sizeof(*result));
			result->address = results[0]->HostAddress;
			result->key = results[0]->KeyExchangeKey;
			result->session_id = results[0]->SessionID;
			result->output.public_filled_count = results[0]->dwPublicFilled;
			result->output.public_open_count = results[0]->dwPublicOpen;
			result->output.private_filled_count = results[0]->dwPrivateFilled;
			result->output.private_open_count = results[0]->dwPrivateOpen;
			success = true;
			if (results[0]->dwNumAttributes == k_online_match_property_count)
			{
				__int64 properties[k_online_match_property_count];
				if (SUCCEEDED(XOnlineMatchSearchParse(results[0], results[0]->dwNumAttributes,
					g_online_match_attribute_spec_table, properties)))
					online_match_properties_from_attributes(&result->output.received_properties, properties);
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
		search->minimum_score = (long)((real)g_network_configuration.initial_search_score +
			((real)search->rating_expansion / (real)search->maximum_rating_expansion) *
			((real)g_network_configuration.final_search_score - (real)g_network_configuration.initial_search_score));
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
		SEARCH_LONG(search, minimum_level) = FLOOR(SEARCH_LONG(search, first_minimum_level) - current,
			SEARCH_LONG(search, lowest_level));
		SEARCH_FLAG(search, has_minimum_level) = true;
		SEARCH_FLAG(search, has_maximum_level) = true;
		SEARCH_LONG(search, maximum_level) = CEILING(SEARCH_LONG(search, party_maximum_level) + current,
			SEARCH_LONG(search, highest_level));
	}
	else
	{
		SEARCH_FLAG(search, has_minimum_level) = false;
		SEARCH_FLAG(search, has_maximum_level) = false;
	}
	session_search_set_minimum_score(search);
	s_range_input input;
	memset(&input, 0, sizeof(input));
	input.hopper_identifier = SEARCH_LONG(search, hopper_index);
	input.average_level = SEARCH_LONG(search, average_level);
	input.party_size = SEARCH_LONG(search, party_size);
	input.has_maximum_level = SEARCH_FLAG(search, has_maximum_level);
	input.maximum_level = SEARCH_LONG(search, maximum_level);
	input.has_minimum_level = SEARCH_FLAG(search, has_minimum_level);
	input.minimum_level = SEARCH_LONG(search, minimum_level);
	memset(search->results, 0, search->result_buffer_size);
	memset(search->previous_results, 0, search->result_buffer_size);
	input.has_party_size = true;
	search->task_index = online_match_search(&input);
	if (search->task_index == NONE)
		search->state = _session_search_state_query_failed;
	else
		search->start_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
}

struct s_match_session_id_view
{
	byte unknown00[0x10];
	XNKID session_id;
};

// Returns the deletion task index or NONE. If the service does not know the
// session, unavailable tells the caller to discard the listing immediately.
// @retail 0x90020
long online_match_session_delete(s_search_session const *session, bool *unavailable)
{
	bool service_unavailable = false;
	online_task_exists(_online_task_type_match_session_delete, k_online_task_any_controller);
	long task_index = online_task_new_if_logged_on();
	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_and_get(task_index);
		if (task)
		{
			HRESULT result = XOnlineMatchSessionDelete(((s_match_session_id_view const *)session)->session_id, NULL,
				(PXONLINETASK_HANDLE)&task->handle);
			if (SUCCEEDED(result))
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_match_session_delete;
				task->controller_index = NONE;
			}
			else
			{
				if (result == k_online_error_unknown_session)
					service_unavailable = true;
				online_task_close(task_index);
				task_index = NONE;
			}
		}
	}
	*unavailable = service_unavailable;
	return task_index;
}

enum { k_match_session_find_limit = 2 };

// Starts looking up a listed session by its id. Returns the task index, or NONE. The limit on running lookups
// never applies, because online_task_exists counts no further than 1.
// @retail 0x900e0
long online_match_session_find(XNKID const *session_id)
{
	if (online_task_exists(_online_task_type_match_session_find,
		k_online_task_any_controller) > k_match_session_find_limit)
		return NONE;
	long task_index = online_task_new_if_logged_on();
	s_online_operation_record *task = online_task_from_index(task_index);
	if (task)
	{
		if (SUCCEEDED(XOnlineMatchSessionFindFromID(*session_id, NULL, (PXONLINETASK_HANDLE)&task->handle)))
		{
			task->flags = _online_task_started_flag;
			task->type = _online_task_type_match_session_find;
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
void __stdcall session_search_stop(byte *search_or_size)
{
	/* The original uses the place of the parameter again for the size of each block below. */
	s_session_search *search = (s_session_search *)search_or_size;
	if (search->state == _session_search_state_running)
		search->state = _session_search_state_stopped;
	if (search->task_index != NONE)
	{
		online_task_close(search->task_index);
		search->task_index = NONE;
	}
	if (search->qos_handles[_search_probe_quality] != NONE)
	{
		qos_release(search->qos_handles[_search_probe_quality]);
		search->qos_handles[_search_probe_quality] = NONE;
	}
	if (search->qos_handles[_search_probe_first_reply] != NONE)
	{
		qos_release(search->qos_handles[_search_probe_first_reply]);
		search->qos_handles[_search_probe_first_reply] = NONE;
	}
	if (search->previous_results)
	{
		release_block(search->previous_results, (long *)&search_or_size);
		search->previous_results = 0;
	}
	if (search->results)
	{
		release_block(search->results, (long *)&search_or_size);
		search->results = 0;
	}
	if (search->seen)
	{
		release_block(search->seen, (long *)&search_or_size);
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

// Sessions seen in earlier queries still count toward the total but cannot become candidates.
// @retail 0x902b0
void session_search_collect_results(s_session_search *search)
{
	s_online_match_session_info found_sessions[MAXIMUM_SEARCH_RESULTS];
	long query_task = search->task_index;
	if (query_task != NONE)
	{
		long status = online_task_poll(query_task);
		if (status < 0)
			goto close_query;
		if (status <= _online_task_has_first_results)
			return;
		if (status == _online_task_finished)
		{
			word found_count = MAXIMUM_SEARCH_RESULTS;
			online_match_search_get_results(query_task, (s_online_match_session_info *)found_sessions, &found_count);
			search->result_count = found_count;
			long result_index = 0;
			for (; result_index < search->result_count; result_index++)
			{
				search->results[result_index].valid = true;
				search->results[result_index].seen =
					session_search_seen(search, &found_sessions[result_index].session_id);
				search->results[result_index].is_candidate = !search->results[result_index].seen;
				search->results[result_index].unknown08 = true;
				search->results[result_index].original_index = result_index;
				memcpy(search->results[result_index].search_result, &found_sessions[result_index],
					sizeof(found_sessions[result_index]));
				search->results[result_index].qos_target_index = NONE;
				*(word *)&search->results[result_index].has_latency_measurement = 0;
			}
			for (; result_index < MAXIMUM_SEARCH_RESULTS; result_index++)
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
	return (XNKID const *)(result->search_result + offsetof(s_online_match_session_info, session_id));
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
					case _qos_target_waiting:
						break;
					case _qos_target_probing:
						break;
					case _qos_target_partial:
						break;
					case _qos_target_no_contact:
						session_search_mark_seen(search, entry);
						break;
					case _qos_target_disabled:
						session_search_mark_seen(search, entry);
						break;
					case _qos_target_answered:
						if (!qos_target_result(search->qos_handles[kind], entry->qos_target_index, &entry->qos))
							session_search_mark_seen(search, entry);
						else if (!entry->qos.data_size)
							session_search_mark_seen(search, entry);
						else
						{
							dword description[sizeof(s_session_description_payload) / sizeof(dword)];
							if (matchmaking_session_decode_buffer(entry->qos.data, entry->qos.data_size,
								(s_session_description_payload *)description))
							{
								memcpy((byte *)entry + offsetof(s_search_result, details) + k_search_description_offset,
									description, sizeof(description));
								RESULT_HAS_DESCRIPTION(entry) = true;
								*(long *)((byte *)entry + offsetof(s_search_result, probe_time)) = network_clock_now();
								((bool *)&entry->has_latency_measurement)[kind] = true;
								entry->qos_target_index = NONE;
							}
							else
								session_search_mark_seen(search, entry);
							entry->qos.data_size = 0;
							entry->qos.data = 0;
						}
						break;
					default:
						__assume(0);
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
			if (result->valid && result->has_latency_measurement && memcmp(&session->id,
				(byte *)result + RESULT_DESCRIPTION_OFFSET(session_id), sizeof(XNKID)) == 0)
			{
				session_search_mark_seen(search, result);
				return;
			}
		}
	}
}

// Gets how far the search has widened, and counts all valid results and their public players, including
// sessions already seen. An unrestricted query reports the maximum expansion as its step and one more as the
// last step.
// @retail 0x91380
void session_search_get_progress(
	s_session_search *search, long *step, long *last_step, long *session_count, long *player_count)
{
	if (search->active)
	{
		long current_step;
		long widest_step;
		if (search->is_party_limited)
		{
			widest_step = search->maximum_rating_expansion;
			current_step = search->rating_expansion;
		}
		else
		{
			long maximum = search->maximum_rating_expansion;
			long current = search->rating_expansion;
			widest_step = maximum + 1;
			if (current != NONE)
				current_step = current;
			else
				current_step = maximum;
		}
		long valid_count = 0;
		long filled_count = 0;
		for (s_search_result *result = search->results; result < search->results + MAXIMUM_SEARCH_RESULTS; result++)
		{
			if (result->valid)
			{
				valid_count++;
				filled_count += RESULT_LISTING_LONG(result, output.public_filled_count);
			}
		}
		*step = current_step;
		*last_step = widest_step;
		*session_count = valid_count;
		*player_count = filled_count;
	}
}

/* The comparison returns true when a belongs after b. Higher scores come first. Ties favor shorter
   round trips when a has a measurement, then closer average levels and fewer open slots. */
// @retail 0x90f10
bool __stdcall session_search_result_follows(void const *a, void const *b, void const *context)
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

static inline bool session_search_version_allowed(long protocol, long build, long compatible_build)
{
	return protocol == k_network_session_protocol && build >= k_game_build_number &&
		compatible_build <= k_game_build_number;
}

// The search excludes the local host and checks party size and levels against the listing until a
// probe supplies those values. The reply also allows protocol and build checks and rules out a
// team that is in the match already. Bit zero in the size mask represents one player.
// @retail 0x90d90
bool __stdcall session_search_result_allowed(s_session_search *search, s_search_result *entry)
{
	bool result = true;
	long minimum_level;
	long party_size_mask;
	long maximum_level;
	if (RESULT_HAS_DESCRIPTION(entry))
	{
		party_size_mask = RESULT_DESCRIPTION_LONG(entry, party_size_mask);
		minimum_level = RESULT_DESCRIPTION_LONG(entry, adjusted_minimum_level);
		maximum_level = RESULT_DESCRIPTION_LONG(entry, maximum_level);
	}
	else
	{
		party_size_mask = RESULT_LISTING_LONG(entry, output.properties.party_size_mask);
		minimum_level = RESULT_LISTING_LONG(entry, output.properties.adjusted_minimum_level);
		maximum_level = RESULT_LISTING_LONG(entry, output.properties.maximum_level);
	}
	if (RESULT_HAS_DESCRIPTION(entry))
	{
		long protocol = RESULT_DESCRIPTION_LONG(entry, protocol);
		long compatible_build = *(volatile long *)((byte *)entry + RESULT_DESCRIPTION_OFFSET(compatible_build));
		dword build = *(volatile long *)((byte *)entry + RESULT_DESCRIPTION_OFFSET(build));
		if (!session_search_version_allowed(protocol, build, compatible_build))
			return false;
	}
	if (g_transport_globals.initialized && g_transport_globals.started)
		transport_title_address_update();
	bool address_valid = g_transport_and_bandwidth_globals.has_own_address;
	XNADDR address = (*(XNADDR *)g_transport_and_bandwidth_globals.title_xnet_address);
	if (address_valid && memcmp(&address, (byte *)entry + RESULT_LISTING_OFFSET(address), sizeof(address)) == 0)
		return false;
	if (RESULT_HAS_DESCRIPTION(entry) && SEARCH_FLAG(search, matches_teams) != 0)
	{
		long count = RESULT_DESCRIPTION_LONG(entry, group_count);
		if (count > 0)
		{
			for (long i = 0; i < count; i++)
			{
				if (memcmp((byte *)entry + RESULT_DESCRIPTION_OFFSET(identities) + i * k_team_identity_size,
					offsetof(s_session_search, team_identity) + (byte *)search, k_team_identity_size) == 0)
					result = false;
			}
			if (!result)
				goto done;
		}
	}
	if (!(party_size_mask & (1 << (SEARCH_LONG(search, party_size) - 1))))
		result = false;
	if (SEARCH_FLAG(search, has_minimum_level) && minimum_level < SEARCH_LONG(search, minimum_level))
		result = false;
	if (SEARCH_FLAG(search, has_maximum_level) && maximum_level > SEARCH_LONG(search, maximum_level))
		return false;
done:
	return result;
}

/* The latency scores are for round trip times of 0, 100, 200 and more milliseconds. */
#define k_latency_score_steps_per_millisecond 0.01f
#define k_last_latency_score_step 9.0f
enum { k_last_latency_score = 9 };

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
			long open_slots;
			long average_level;
			long session_time;
			if (has_details)
			{
				average_level = DETAILS_LONG(details, average_level);
				open_slots = details->open_slot_count;
				session_time = DETAILS_LONG(details, elapsed_time);
			}
			else
			{
				open_slots = RESULT_LISTING_LONG(entry, output.properties.available_slot_count);
				average_level = RESULT_LISTING_LONG(entry, output.properties.average_level);
				session_time = RESULT_LISTING_LONG(entry, output.properties.session_age);
			}

			// The closer the levels, the better.
			entry->rating_difference = abs(average_level - SEARCH_LONG(search, average_level));
			if (entry->rating_difference <= g_network_configuration.rewarded_level_gap)
				entry->match_score += g_network_configuration.equal_level_bonus -
					((g_network_configuration.equal_level_bonus - g_network_configuration.level_bonus_baseline) /
						(g_network_configuration.rewarded_level_gap + 1)) * entry->rating_difference;

			// A session that the party fills, and one that has waited long.
			if (open_slots == SEARCH_LONG(search, party_size))
				entry->match_score += g_network_configuration.exact_fit_bonus;
			long scored_time = session_time < 0 ? 0 :
				(session_time > g_network_configuration.maximum_scored_session_time ?
					g_network_configuration.maximum_scored_session_time : session_time);
			entry->capped_session_time = scored_time;
			entry->match_score = (long)(entry->match_score + scored_time * g_network_configuration.session_age_weight);

			// A host that this party could replace with a better one, and the language.
			if (has_details)
			{
				if ((DETAILS_LONG(details,
					host_downstream_bandwidth) < g_network_configuration.search_download_threshold ||
					DETAILS_LONG(details, host_upstream_bandwidth) < g_network_configuration.search_upload_threshold) &&
					SEARCH_LONG(search, downstream_bandwidth) >= g_network_configuration.search_download_threshold &&
					SEARCH_LONG(search, upstream_bandwidth) >= g_network_configuration.search_upload_threshold)
					entry->match_score += g_network_configuration.host_upgrade_bonus;
				entry->match_score += g_network_configuration.language_scores[SEARCH_LONG(search, language)]
					[DETAILS_LONG(details, language)];
			}

			// The round trip time, between two entries of the table.
			if (entry->has_latency_measurement)
			{
				real step = entry->qos.rtt_median * k_latency_score_steps_per_millisecond;
				step = step < 0.0f ? 0.0f : (step > k_last_latency_score_step ? k_last_latency_score_step : step);
				long index = (long)step;
				long score;
				if (index < k_last_latency_score)
				{
					real lower = (real)g_network_configuration.latency_scores[index];
					real upper = (real)g_network_configuration.latency_scores[index + 1];
					score = (long)(lower + (step - index) * (upper - lower));
				}
				else
					score = g_network_configuration.latency_scores[k_last_latency_score];
				entry->match_score += score;
			}
		}
	}
	array_quicksort(search->results, MAXIMUM_SEARCH_RESULTS, sizeof(s_search_result), session_search_result_follows, 0);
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
			(ready_count >= (candidate_count >> 2) &&
				session_search_elapsed(search->start_time) > g_network_configuration.partial_results_wait_time));
		if (ready)
		{
			if (session)
			{
				memset(session, 0, sizeof(*session));
				session->kind = selected->details.session_kind;
				session->id = selected->details.session_id;
				session->key = selected->details.session_key;
				session->address = selected->details.session_address;
				session->median_round_trip_time = selected->qos.rtt_median;
			}
			result = true;
		}
	}
	return result;
}

// Probes the candidates that still need this e_search_probe. The quality is measured after the first reply, and
// again when the measurement is too old. The original tests for a zero handle here, although qos_lookup returns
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
				if (kind == _search_probe_quality)
				{
					if (entry->has_latency_measurement &&
						session_search_elapsed(*(long *)((byte *)entry + offsetof(s_search_result, probe_time))) >
							g_network_configuration.search_probe_expiry_time)
						should_probe = true;
					should_probe = should_probe && entry->has_initial_reply;
				}
				if (should_probe)
				{
					targets[target_count].session_id =
						*(XNKID *)(entry->search_result + offsetof(s_online_match_session_info, session_id));
					targets[target_count].key = *(XNKEY *)entry->search_result;
					targets[target_count].address =
						*(XNADDR *)(entry->search_result + offsetof(s_online_match_session_info, address));
					entry->probe_kind = kind;
					entry->qos_target_index = target_count;
					target_count++;
					entry->qos_status = _qos_target_waiting;
				}
			}
		}
		if (target_count > 0)
		{
			search->qos_handles[kind] =
				qos_lookup(kind, target_count, g_network_configuration.search_probe_bandwidth, targets);
			if (search->qos_handles[kind])
				search->qos_counts[kind] = target_count;
			else
				search->state = _session_search_state_probe_failed;
		}
	}
}

// If no session qualifies, the search widens by one level and eventually drops the level limits
// where the hopper allows it. At the widest range only a full batch warrants another query.
// The overall result limit ends the search even after a full batch.
// @retail 0x90f70
void session_search_advance(s_session_search *search)
{
	if (search->state != _session_search_state_ended && search->task_index == NONE &&
		search->qos_handles[_search_probe_quality] == NONE &&
		search->qos_handles[_search_probe_first_reply] == NONE && !session_search_select(search, 0))
	{
		bool has_widened = false;
		long found_count = search->result_count;
		long total_count = SEARCH_LONG(search, total_result_count) + found_count;
		SEARCH_LONG(search, total_result_count) = total_count;
		if (SEARCH_LONG(search, total_result_count) >= g_network_configuration.maximum_search_result_count)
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
	search->state = _session_search_state_ended;
}

/* The search reads these fields of s_matchmaking_hopper from matchmaking_hopper.h. */
struct s_matchmaking_hopper_view
{
	long type;                      /* an e_matchmaking_hopper_type */
	byte unknown004[0x518];
	char highest_matched_rating[k_matchmaking_hopper_rating_count];
};

struct s_search_team_identity
{
	dword words[3];
};

static __forceinline long session_search_get_lowest_level(s_matchmaking_hopper *description, long limit)
{
	return matchmaking_hopper_lowest_matched_rating(limit, description);
}

#pragma intrinsic(_ReadWriteBarrier)
#pragma inline_depth(0)
// Starts a search for a party. The first query uses the party's levels within the hopper's limits. The return
// value is the active flag, which stays set if the query fails to start and stays unchanged if buffer allocation
// fails.
// @retail 0x90880
bool session_search_start(s_session_search *search, long hopper_index, long party_size, long average_level,
	long maximum_level, long minimum_level, long downstream_bandwidth, long upstream_bandwidth,
	s_search_team_identity const *team_identity, long language)
{
	// The three buffers. The original writes out the calls of the heap for each, and below it uses the place of
	// hopper_index again for the sizes of the blocks that it gives back.
	s_matchmaking_hopper *hopper = matchmaking_hopper_get(hopper_index);
	_ReadWriteBarrier();
	search->result_buffer_size = MAXIMUM_SEARCH_RESULTS * sizeof(s_search_result);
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

	// The party and the levels that the hopper allows for it.
	if (search->results && search->previous_results && search->seen)
	{
		SEARCH_LONG(search, language) = language;
		SEARCH_LONG(search, average_level) = average_level;
		SEARCH_LONG(search, party_maximum_level) = maximum_level;
		SEARCH_LONG(search, party_minimum_level) = minimum_level;
		SEARCH_LONG(search, hopper_index) = *(long volatile *)&hopper_index;
		s_matchmaking_hopper_view *hopper_view = (s_matchmaking_hopper_view *)hopper;
		search->is_party_limited = hopper_view->type == _matchmaking_hopper_type_teams_party_of_team ||
			hopper_view->type == _matchmaking_hopper_type_players_alone ||
			hopper_view->type == _matchmaking_hopper_type_teams_party_limits;
		SEARCH_FLAG(search, matches_teams) = hopper_view->type == _matchmaking_hopper_type_teams_party_of_team;
		SEARCH_LONG(search, maximum_party_size) = matchmaking_hopper_maximum_party_size(hopper);
		long lowest = session_search_get_lowest_level(hopper, maximum_level);
		long clamped_minimum = lowest;
		if (minimum_level >= lowest)
			clamped_minimum = minimum_level;
		SEARCH_LONG(search, lowest_level) = lowest;
		SEARCH_LONG(search, first_minimum_level) = clamped_minimum;
		long highest = hopper_view->highest_matched_rating[clamped_minimum];
		long steps_down = clamped_minimum - lowest;
		long steps_up = highest - maximum_level;
		long span = steps_up;
		if (steps_down > steps_up)
			span = steps_down;
		SEARCH_LONG(search, highest_level) = highest;
		search->maximum_rating_expansion = span;
		SEARCH_LONG(search, party_size) = party_size;
		search->rating_expansion = 0;
		bool has_team_identity = team_identity != 0;
		SEARCH_FLAG(search, has_team_identity) = has_team_identity;
		if (has_team_identity)
			*(s_search_team_identity *)((byte *)search + offsetof(s_session_search, team_identity)) = *team_identity;
		SEARCH_LONG(search, downstream_bandwidth) = downstream_bandwidth;
		SEARCH_LONG(search, upstream_bandwidth) = upstream_bandwidth;
		SEARCH_LONG(search, total_result_count) = 0;
		search->seen_count = 0;
		search->active = true;
		search->state = _session_search_state_running;
		session_search_start_query(search);
	}

	// Without room for all three, give back those that there are.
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
		session_search_read_probes(search, _search_probe_quality);
		session_search_read_probes(search, _search_probe_first_reply);
		session_search_score_and_sort(search);
		session_search_start_probes(search, _search_probe_quality);
		session_search_start_probes(search, _search_probe_first_reply);
		session_search_advance(search);
	}
}
