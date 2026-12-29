// @flags /O2 /arch:SSE /Gr
/* Matchmaking looks for a match in the hopper (the playlist) that the party chose. It asks the online service for
   sessions, probes their hosts to measure the connection and to get a description, and scores them. The search widens
   the level range until it finds a suitable match or reaches its limits. The service also lets the game remove a
   listing or look up a session by ID. Start at session_search_update, at the end.
   The game browser has a search of its own in session_search_lists.cpp. Some of its functions also start with
   session_search_. */

#include "transport_and_bandwidth.h"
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

// The two kinds of probe that a search sends to a host. The console's name for probing is quality of service, or QoS.
// The host has to answer both with a readable description of its session. Only the quality probe's round trip time
// counts in the score.
enum e_search_probe
{
	_search_probe_quality = _qos_lookup_eight_probes,          /* the round trip time */
	_search_probe_first_reply = _qos_lookup_default_probes,    /* the description of the session */

	k_search_probe_count = k_qos_lookup_kind_count
};

// What a host answered to a probe. These current values replace the estimates of the listing.
struct s_search_result_details
{
	bool valid;
	byte unknown01[3];
	s_session_description_payload description;
};
CHECK_SIZE(s_search_result_details, 0x150);
CHECK_OFFSET(s_search_result_details, description, 4);

// One session that the present query found. It retains its listing after a probe. The listing's session ID identifies
// results seen in earlier queries.
struct s_search_result
{
	bool valid;
	bool is_candidate;              /* the party may still choose it */
	bool seen;                      /* tried before, or its host gave no usable answer */
	byte unknown03;
	long original_index;            /* place in the query's results, set and never read here */
	bool has_listing;               /* set for each result and never tested here */
	byte unknown09[3];
	s_online_match_session_info listing;
	union
	{
		struct
		{
			bool has_latency_measurement;   /* the same byte as received_probe[_search_probe_quality] */
			bool has_initial_reply;         /* the same byte as received_probe[_search_probe_first_reply] */
		};
		bool received_probe[k_search_probe_count];
		word probe_flags;
	};
	byte unknown76[2];
	long probe_kind;                /* an e_search_probe */
	long qos_target_index;
	long qos_status;                /* an e_qos_target_status */
	s_qos_result qos;
	s_search_result_details details;
	long probe_time;                /* network time of last decoded reply, in milliseconds */
	long match_score;
	long average_level_gap;
	long capped_session_time;       /* the age that counted in the score, set and never read here */
};
CHECK_SIZE(s_search_result, 0x204);
CHECK_OFFSET(s_search_result, listing, 0xc);
CHECK_OFFSET(s_search_result, probe_flags, 0x74);
CHECK_OFFSET(s_search_result, details, 0xa4);
CHECK_OFFSET(s_search_result, probe_time, 0x1f4);

/* The clan that a party plays for. Hosts list the clans that are in their match already. */
#pragma pack(push, 1)
struct s_search_team_identity
{
	s_message_identity identity;
};
#pragma pack(pop)

/* One party's search runs across successive queries. rating_expansion counts the levels added
   at each end of the range, subject to the hopper's limits. NONE permits any level. */
struct s_session_search
{
	bool active;
	byte unknown01[3];
	dword query_start_time;          /* Network time in milliseconds when the current query started. */
	long state;                     /* an e_session_search_state */
	long total_result_count;        /* of queries the search has advanced past */
	long hopper_index;
	bool is_party_limited;          /* The hopper limits party size. Such a search never drops its level bounds. */
	bool matches_teams;             /* each party is a team of the match */
	byte unknown16[2];
	long maximum_party_size;        /* set and never read here */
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
	s_search_team_identity team_identity;
	byte unknown49[3];
	long average_level;
	long party_maximum_level;
	long party_minimum_level;       /* set and never read here */
	long downstream_bandwidth;
	long upstream_bandwidth;
	/* the levels that the hopper allows, and the lowest one that the first query asks for */
	long lowest_level;
	long highest_level;
	long first_minimum_level;
	long language;
	long task_index;                /* the running query, or NONE */
	long qos_handles[k_search_probe_count]; /* the open batch of each e_search_probe, or NONE */
	long qos_counts[k_search_probe_count]; /* hosts in the last batch of each kind, set and never read here */
	long result_count;
	long result_buffer_size;
	s_search_result *results;
	void *previous_results;         /* last sorted results, zero before this query's first sort */
	long seen_count;                /* number of saved session IDs that later queries exclude from consideration */
	long seen_capacity;
	long seen_buffer_size;
	XNKID *seen;
};
CHECK_SIZE(s_session_search, 0xa4);
CHECK_OFFSET(s_session_search, team_identity, 0x3d);
CHECK_OFFSET(s_session_search, task_index, 0x70);
CHECK_OFFSET(s_session_search, results, 0x8c);
CHECK_OFFSET(s_session_search, seen, 0xa0);

#define FLOOR(n, floor) ((n) < (floor) ? (floor) : (n))
#define CEILING(n, ceiling) ((n) > (ceiling) ? (ceiling) : (n))

// The search and scoring loops use byte offsets to match the original's code.
#define SEARCH_LONG(search, field) (*(long *)((byte *)(search) + offsetof(s_session_search, field)))
#define SEARCH_FLAG(search, field) (*(bool *)((byte *)(search) + offsetof(s_session_search, field)))

// Fields in the listing and the host's reply, including the party size masks, are read as signed longs
// to match the original's code.
#define RESULT_LISTING_OFFSET(field) ((long)offsetof(s_search_result, listing.field))
#define RESULT_DESCRIPTION_OFFSET(field) ((long)offsetof(s_search_result, details.description.field))
#define RESULT_HAS_DESCRIPTION(entry) (*(bool *)((byte *)(entry) + offsetof(s_search_result, details.valid)))
#define RESULT_LISTING_LONG(entry, field) (*(long *)((byte *)(entry) + RESULT_LISTING_OFFSET(field)))
#define RESULT_DESCRIPTION_LONG(entry, field) (*(long *)((byte *)(entry) + RESULT_DESCRIPTION_OFFSET(field)))
#define DETAILS_LONG(details, field) \
	(*(long *)((byte *)(details) + (long)offsetof(s_search_result_details, description.field)))

// Copies the first session that a finished lookup found and returns true if there was one to copy.
// Returns false without a connection, while the lookup runs or if its results cannot be read.
// The slot counts stand even if the seven properties cannot be read. Those then stay zero.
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
			result->advertised.public_filled_count = results[0]->dwPublicFilled;
			result->advertised.public_open_count = results[0]->dwPublicOpen;
			result->advertised.private_filled_count = results[0]->dwPrivateFilled;
			result->advertised.private_open_count = results[0]->dwPrivateOpen;
			success = true;
			if (results[0]->dwNumAttributes == k_online_match_property_count)
			{
				__int64 properties[k_online_match_property_count];
				if (SUCCEEDED(XOnlineMatchSearchParse(results[0], results[0]->dwNumAttributes,
					g_online_match_attribute_spec_table, properties)))
					online_match_properties_from_attributes(&result->advertised.received_properties, properties);
			}
		}
	}
	return success;
}

/* Sets the score that a session must reach. It moves from the initial score toward the final score as the range widens.
   An unrestricted search or a range with no room to expand uses the final score. */
static inline void session_search_set_minimum_score(s_session_search *search)
{
	if (search->rating_expansion != NONE && search->maximum_rating_expansion > 0)
		search->minimum_score = (long)((real)g_network_configuration.initial_minimum_search_score +
			((real)search->rating_expansion / (real)search->maximum_rating_expansion) *
			((real)g_network_configuration.final_minimum_search_score -
				(real)g_network_configuration.initial_minimum_search_score));
	else
		search->minimum_score = g_network_configuration.final_minimum_search_score;
}

// The compiler moves no memory access across this barrier, which emits no code. session_search_start uses it.
extern "C" void _ReadWriteBarrier(void);

// Asks the service for sessions in the party's level range, widened by rating_expansion levels at each end
// within the hopper's limits. A search without bounds (NONE) asks for any level.
// Clears both result buffers but keeps result_count, so a failed query can count results twice.
// @retail 0x90b30
void session_search_start_query(s_session_search *search)
{
	long expansion = search->rating_expansion;
	if (expansion != NONE)
	{
		SEARCH_LONG(search, minimum_level) = FLOOR(SEARCH_LONG(search, first_minimum_level) - expansion,
			SEARCH_LONG(search, lowest_level));
		SEARCH_FLAG(search, has_minimum_level) = true;
		SEARCH_FLAG(search, has_maximum_level) = true;
		SEARCH_LONG(search, maximum_level) = CEILING(SEARCH_LONG(search, party_maximum_level) + expansion,
			SEARCH_LONG(search, highest_level));
	}
	else
	{
		SEARCH_FLAG(search, has_minimum_level) = false;
		SEARCH_FLAG(search, has_maximum_level) = false;
	}
	session_search_set_minimum_score(search);
	s_online_match_search_input input;
	memset(&input, 0, sizeof(input));
	input.hopper_index = SEARCH_LONG(search, hopper_index);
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
		search->query_start_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
}

// Starts removing the host's session from the service. Returns the deletion task index or NONE. If the service does
// not know the session, unavailable tells the caller to discard the listing immediately.
// @retail 0x90020
long online_match_session_delete(s_online_match_session_info const *session, bool *unavailable)
{
	bool unknown_session = false;
	// The game checks for another deletion but ignores the answer.
	online_task_exists(_online_task_type_match_session_delete, k_online_task_any_controller);
	long task_index = online_task_new_if_logged_on();
	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_and_get(task_index);
		if (task)
		{
			HRESULT result = XOnlineMatchSessionDelete(session->session_id, NULL,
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
					unknown_session = true;
				online_task_close(task_index);
				task_index = NONE;
			}
		}
	}
	*unavailable = unknown_session;
	return task_index;
}

enum
{
	k_match_session_find_limit = 2
};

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

// Gives a buffer back to the network heap. The original asks for the block's size first and does nothing with it.
static inline void release_block(void *block, long *block_size)
{
	g_network_heap.allocator->allocator->get_info(block, block_size);
	s_allocator_globals *globals = g_network_heap.allocator;
	g_network_heap.allocator->allocator->release(block, NONE);
	if (block != 0)
		globals->count--;
}

/* Stops the search: closes the query and both sets of probes and frees all three buffers. */
// @retail 0x90c80
void __stdcall session_search_stop(byte *search_record)
{
	/* The original uses the place of the parameter again for the size of each block below. */
	s_session_search *search = (s_session_search *)search_record;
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
		release_block(search->previous_results, (long *)&search_record);
		search->previous_results = 0;
	}
	if (search->results)
	{
		release_block(search->results, (long *)&search_record);
		search->results = 0;
	}
	if (search->seen)
	{
		release_block(search->seen, (long *)&search_record);
		search->seen = 0;
	}
	search->active = false;
}

// Tells whether the list of seen sessions has this ID.
// @retail 0x91290
bool session_search_seen(s_session_search *search, XNKID const *id)
{
	bool seen = false;
	for (long seen_index = 0; seen_index < search->seen_count && !seen; seen_index++)
	{
		if (memcmp(&search->seen[seen_index], id, sizeof(XNKID)) == 0)
			seen = true;
	}
	return seen;
}

// Takes over the listings of a finished query, those with seven readable properties, and closes the query.
// Sessions on the seen list count as results but cannot become candidates.
// A query that failed or no longer exists is closed without changing result_count.
// @retail 0x902b0
void session_search_collect_results(s_session_search *search)
{
	s_online_match_session_info found_sessions[k_maximum_match_search_results];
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
			word found_count = k_maximum_match_search_results;
			online_match_search_get_results(query_task, found_sessions, &found_count);
			search->result_count = found_count;
			long result_index = 0;
			for (; result_index < search->result_count; result_index++)
			{
				search->results[result_index].valid = true;
				search->results[result_index].seen =
					session_search_seen(search, &found_sessions[result_index].session_id);
				search->results[result_index].is_candidate = !search->results[result_index].seen;
				search->results[result_index].has_listing = true;
				search->results[result_index].original_index = result_index;
				memcpy(&search->results[result_index].listing, &found_sessions[result_index],
					sizeof(found_sessions[result_index]));
				search->results[result_index].qos_target_index = NONE;
				search->results[result_index].probe_flags = 0;
			}
			for (; result_index < k_maximum_match_search_results; result_index++)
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

/* Returns a pointer to the listing's session ID, which identifies the same result across queries. */
static inline XNKID const *search_result_id(s_search_result const *result)
{
	return &result->listing.session_id;
}

// Marks a session as seen, so that the party no longer chooses it, and saves its listing ID for later queries.
// The list takes each ID once and only while it has room. A result already marked stays as it is.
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

// Reads the new replies to one kind of probe and saves each candidate's measurements and description.
// Partial replies wait for a later update. Unreachable or disabled hosts and unusable answers are marked as seen.
// Releases a finished batch and clears the remaining candidates' target indices for another probe.
// @retail 0x905a0
void __stdcall session_search_read_probes(s_session_search *search, long probe_kind)
{
	if (search->qos_handles[probe_kind] != NONE)
	{
		// A target may have answered since the previous update even if the batch is still running.
		bool complete = qos_is_complete(search->qos_handles[probe_kind]);
		for (long result_index = 0; result_index < k_maximum_match_search_results; result_index++)
		{
			s_search_result *entry = &search->results[result_index];
			if (entry->valid && entry->is_candidate && entry->qos_target_index != NONE &&
				entry->probe_kind == probe_kind)
			{
				long state = qos_target_status(search->qos_handles[probe_kind], entry->qos_target_index);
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

					// Both kinds of probe must supply a readable session description.
					case _qos_target_answered:
						if (!qos_target_result(search->qos_handles[probe_kind], entry->qos_target_index, &entry->qos))
							session_search_mark_seen(search, entry);
						else if (!entry->qos.data_size)
							session_search_mark_seen(search, entry);
						else
						{
							// The decoder writes a whole description into a dword array.
							dword description[sizeof(s_session_description_payload) / sizeof(dword)];
							if (matchmaking_session_decode_buffer(entry->qos.data, entry->qos.data_size,
								(s_session_description_payload *)description))
							{
								// Taking the destination by byte offset preserves the original copy code.
								memcpy((byte *)entry + offsetof(s_search_result, details.description),
									description, sizeof(description));
								RESULT_HAS_DESCRIPTION(entry) = true;
								entry->probe_time = network_clock_now();
								entry->received_probe[probe_kind] = true;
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

		// Remaining candidates lose their target indices when the batch ends.
		if (complete)
		{
			for (long result_index = 0; result_index < k_maximum_match_search_results; result_index++)
			{
				s_search_result *entry = &search->results[result_index];
				if (entry->valid && entry->is_candidate && entry->qos_target_index != NONE &&
					entry->probe_kind == probe_kind)
					entry->qos_target_index = NONE;
			}
			if (search->qos_handles[probe_kind] != NONE)
			{
				qos_release(search->qos_handles[probe_kind]);
				search->qos_handles[probe_kind] = NONE;
			}
		}
	}
}

// Marks as seen the first valid, measured result of an active search whose reply gives this session ID.
// Later queries exclude the listing ID if the search can save it.
// @retail 0x91320
void session_search_mark_session(s_session_search *search, s_search_session const *session)
{
	if (search->active)
	{
		for (s_search_result *result = search->results;
			result < search->results + k_maximum_match_search_results; result++)
		{
			if (result->valid && result->has_latency_measurement && memcmp(&session->id,
				result->details.description.session_id, sizeof(XNKID)) == 0)
			{
				session_search_mark_seen(search, result);
				return;
			}
		}
	}
}

// Reports how far the search has widened, and counts all valid results and their public players, including
// sessions already seen. last_step is the widest expansion, plus one if the search can drop its level bounds
// after that. A query without bounds still reports the widest expansion as its step.
// An inactive search leaves all four outputs unchanged.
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
			long maximum_expansion = search->maximum_rating_expansion;
			long expansion = search->rating_expansion;
			widest_step = maximum_expansion + 1;
			if (expansion != NONE)
				current_step = expansion;
			else
				current_step = maximum_expansion;
		}
		long valid_count = 0;
		long filled_count = 0;
		for (s_search_result *result = search->results;
			result < search->results + k_maximum_match_search_results; result++)
		{
			if (result->valid)
			{
				valid_count++;
				filled_count += RESULT_LISTING_LONG(result, advertised.public_filled_count);
			}
		}
		*step = current_step;
		*last_step = widest_step;
		*session_count = valid_count;
		*player_count = filled_count;
	}
}

/* Tells whether the first of two results belongs after the second. Higher scores come first. Ties favor shorter
   round trips when the first has a measurement, then closer average levels and fewer open slots in the replies.
   The sort requires context, which this comparison does not use. */
// @retail 0x90f10
bool __stdcall session_search_result_follows(void const *first_result, void const *second_result, void const *context)
{
	s_search_result const *first = (s_search_result const *)first_result;
	s_search_result const *second = (s_search_result const *)second_result;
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
	if (first->average_level_gap > second->average_level_gap)
		return true;
	if (first->average_level_gap < second->average_level_gap)
		return false;
	if (first->details.description.available_slot_count > second->details.description.available_slot_count)
		return true;
	if (first->details.description.available_slot_count < second->details.description.available_slot_count)
		return false;
	return false;
}

/* Tells whether this game can join a host with these versions. */
static inline bool session_search_version_allowed(long protocol, long build, long compatible_build)
{
	return protocol == k_network_session_protocol && build >= k_game_build_number &&
		compatible_build <= k_game_build_number;
}

// Returns true if the party can play in this session. The host must accept a party of this size, and the
// session's adjusted minimum and maximum levels must fit the query's bounds.
// The search excludes sessions on this console when it knows its own address.
// Size and levels come from the listing until a probe reply replaces them. The reply also gives the host's
// versions, which must fit, and the clans in the match, which must not include the party's if each party is a team.
// Bit zero in the size mask represents one player.
// @retail 0x90d90
bool __stdcall session_search_result_allowed(s_session_search *search, s_search_result *entry)
{
	bool result = true;
	// The session's lowest level, raised if needed to the lowest that can play with its highest.
	long adjusted_minimum_level;
	long party_size_mask;
	long maximum_level;
	if (RESULT_HAS_DESCRIPTION(entry))
	{
		party_size_mask = RESULT_DESCRIPTION_LONG(entry, signed_party_size_mask);
		adjusted_minimum_level = RESULT_DESCRIPTION_LONG(entry, adjusted_minimum_level);
		maximum_level = RESULT_DESCRIPTION_LONG(entry, maximum_level);
	}
	else
	{
		party_size_mask = RESULT_LISTING_LONG(entry, advertised.properties.party_size_mask);
		adjusted_minimum_level = RESULT_LISTING_LONG(entry, advertised.properties.adjusted_minimum_level);
		maximum_level = RESULT_LISTING_LONG(entry, advertised.properties.maximum_level);
	}
	if (RESULT_HAS_DESCRIPTION(entry))
	{
		long protocol = RESULT_DESCRIPTION_LONG(entry, protocol);
		// The compatible build is read first to match the original's code.
		long compatible_build = *(volatile long *)((byte *)entry + RESULT_DESCRIPTION_OFFSET(compatible_build));
		dword build = *(volatile long *)((byte *)entry + RESULT_DESCRIPTION_OFFSET(build));
		if (!session_search_version_allowed(protocol, build, compatible_build))
			return false;
	}

	// The search excludes a session that this console hosts, once the console knows its own address.
	if (g_transport_globals.initialized && g_transport_globals.started)
		transport_title_address_update();
	bool address_valid = g_transport_and_bandwidth_globals.has_own_address;
	// The transport keeps the local XNADDR as bytes.
	XNADDR address = (*(XNADDR *)g_transport_and_bandwidth_globals.title_xnet_address);
	if (address_valid && memcmp(&address, &entry->listing.address, sizeof(address)) == 0)
		return false;

	// A match that already lists the party's clan is refused. As in the original, has_team_identity is not tested,
	// so a clan ID left over from an earlier search counts too.
	if (RESULT_HAS_DESCRIPTION(entry) && SEARCH_FLAG(search, matches_teams) != 0)
	{
		long group_count = RESULT_DESCRIPTION_LONG(entry, group_count);
		if (group_count > 0)
		{
			for (long group_index = 0; group_index < group_count; group_index++)
			{
				if (memcmp(entry->details.description.identities[group_index],
					&search->team_identity, sizeof(s_message_identity)) == 0)
					result = false;
			}
			if (!result)
				goto done;
		}
	}

	// The host must accept the party size and fall within the search's level limits.
	if (!(party_size_mask & (1 << (SEARCH_LONG(search, party_size) - 1))))
		result = false;
	if (SEARCH_FLAG(search, has_minimum_level) && adjusted_minimum_level < SEARCH_LONG(search, minimum_level))
		result = false;
	if (SEARCH_FLAG(search, has_maximum_level) && maximum_level > SEARCH_LONG(search, maximum_level))
		return false;
done:
	return result;
}

/* The ten latency scores are for round trip times of 0, 100, 200 and so on up to 900 milliseconds. Each step of
   100 milliseconds leads to the next score. */
#define k_latency_score_steps_per_millisecond 0.01f
#define k_last_latency_score_step 9.0f
enum
{
	k_last_latency_score_index = (long)NUMBEROF(g_network_configuration.latency_scores) - 1,
	k_partial_results_quarter_shift = 2
};

// Scores the candidates and sorts the results from best to worst, if anything in them has changed since the last time.
// Scores use the level gap, exact party fit, capped age in seconds, language pair and median round trip time.
// A session earns a bonus if its best host falls below either bandwidth threshold and the party meets both.
// @retail 0x91000
void __stdcall session_search_score_and_sort(s_session_search *search)
{
	if (memcmp(search->previous_results, search->results, search->result_buffer_size) == 0)
		return;

	// Recheck eligibility as replies replace listing estimates.
	s_search_result *entry = search->results;
	s_search_result *results_end = entry + k_maximum_match_search_results;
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
				open_slots = details->description.available_slot_count;
				session_time = DETAILS_LONG(details, elapsed_time);
			}
			else
			{
				open_slots = RESULT_LISTING_LONG(entry, advertised.properties.available_slot_count);
				average_level = RESULT_LISTING_LONG(entry, advertised.properties.average_level);
				session_time = RESULT_LISTING_LONG(entry, advertised.properties.session_age);
			}

			// Closer average levels score higher. A gap beyond rewarded_level_gap earns nothing.
			entry->average_level_gap = abs(average_level - SEARCH_LONG(search, average_level));
			if (entry->average_level_gap <= g_network_configuration.rewarded_level_gap)
				entry->match_score += g_network_configuration.equal_level_bonus -
					((g_network_configuration.equal_level_bonus - g_network_configuration.level_bonus_baseline) /
						(g_network_configuration.rewarded_level_gap + 1)) * entry->average_level_gap;

			// The session earns a bonus if the party exactly fills its open slots.
			// The session's age in seconds counts up to a cap.
			if (open_slots == SEARCH_LONG(search, party_size))
				entry->match_score += g_network_configuration.exact_fit_bonus;
			long scored_time = session_time < 0 ? 0 :
				(session_time > g_network_configuration.maximum_scored_session_time ?
					g_network_configuration.maximum_scored_session_time : session_time);
			entry->capped_session_time = scored_time;
			entry->match_score = (long)(entry->match_score + scored_time * g_network_configuration.session_age_weight);

			// Only a host reply supplies bandwidth and language.
			if (has_details)
			{
				if ((DETAILS_LONG(details, host_downstream_bandwidth) < g_network_configuration.search_download_threshold ||
					DETAILS_LONG(details, host_upstream_bandwidth) < g_network_configuration.search_upload_threshold) &&
					SEARCH_LONG(search, downstream_bandwidth) >= g_network_configuration.search_download_threshold &&
					SEARCH_LONG(search, upstream_bandwidth) >= g_network_configuration.search_upload_threshold)
					entry->match_score += g_network_configuration.host_upgrade_bonus;
				entry->match_score += g_network_configuration.language_scores[SEARCH_LONG(search, language)]
					[DETAILS_LONG(details, language)];
			}

			// The score lies between the two latency scores around the round trip time.
			// From 900 ms on the last one counts.
			if (entry->has_latency_measurement)
			{
				real step = entry->qos.rtt_median * k_latency_score_steps_per_millisecond;
				step = step < 0.0f ? 0.0f : (step > k_last_latency_score_step ? k_last_latency_score_step : step);
				long index = (long)step;
				long score;
				if (index < k_last_latency_score_index)
				{
					real lower = (real)g_network_configuration.latency_scores[index];
					real upper = (real)g_network_configuration.latency_scores[index + 1];
					score = (long)(lower + (step - index) * (upper - lower));
				}
				else
					score = g_network_configuration.latency_scores[k_last_latency_score_index];
				entry->match_score += score;
			}
		}
	}

	// Save the sorted order so an unchanged batch can skip scoring on the next update.
	array_quicksort(search->results, k_maximum_match_search_results, sizeof(s_search_result),
		session_search_result_follows, 0);
	memcpy(search->previous_results, search->results, search->result_buffer_size);
}

// Gives the milliseconds since a query started or a reply arrived, on the same clock as the network update.
static inline long session_search_elapsed(dword start_time)
{
	return (long)((g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount()) - start_time);
}

// Returns true when a measured candidate meets the minimum score and enough measurements are ready to choose it.
// The first measured candidate at or above the minimum score wins, which is the best one in the sorted results.
// The search waits for measurements from all candidates. After the partial results delay, a quarter of the
// candidates rounded down suffices.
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
		for (s_search_result *entry = search->results;
			entry < search->results + k_maximum_match_search_results; entry++)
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
			(ready_count >= (candidate_count >> k_partial_results_quarter_shift) &&
				session_search_elapsed(search->query_start_time) > g_network_configuration.partial_results_wait_time));
		if (ready)
		{
			if (session)
			{
				memset(session, 0, sizeof(*session));
				session->uses_local_addresses = selected->details.description.uses_local_transport;
				// The reply carries the session ID, key and address as byte arrays.
				session->id = *(XNKID const *)selected->details.description.session_id;
				session->key = *(XNKEY const *)selected->details.description.session_key;
				session->address = *(XNADDR const *)selected->details.description.host_address;
				session->median_round_trip_time = selected->qos.rtt_median;
			}
			result = true;
		}
	}
	return result;
}

// Sends a batch of probes of the requested kind to candidates that need them, unless an earlier batch of that
// kind is still open. Measures latency after the first reply and again when the measurement gets too old.
// The original tests for a zero handle, although qos_lookup returns NONE on failure.
// @retail 0x90420
void __stdcall session_search_start_probes(s_session_search *search, long probe_kind)
{
	if (search->qos_handles[probe_kind] == NONE)
	{
		long target_count = 0;
		s_qos_target targets[k_maximum_match_search_results];
		for (long result_index = 0; result_index < k_maximum_match_search_results; result_index++)
		{
			s_search_result *entry = &search->results[result_index];
			if (entry->valid && entry->is_candidate)
			{
				bool should_probe = false;
				if (!entry->received_probe[probe_kind])
					should_probe = true;
				if (probe_kind == _search_probe_quality)
				{
					if (entry->has_latency_measurement &&
						session_search_elapsed(entry->probe_time) > g_network_configuration.search_probe_expiry_time)
						should_probe = true;
					should_probe = should_probe && entry->has_initial_reply;
				}
				if (should_probe)
				{
					targets[target_count].session_id = entry->listing.session_id;
					targets[target_count].key = entry->listing.key;
					targets[target_count].address = entry->listing.address;
					entry->probe_kind = probe_kind;
					entry->qos_target_index = target_count;
					target_count++;
					entry->qos_status = _qos_target_waiting;
				}
			}
		}
		if (target_count > 0)
		{
			search->qos_handles[probe_kind] =
				qos_lookup(probe_kind, target_count, g_network_configuration.search_probe_bandwidth, targets);
			// As in the original, NONE passes this test even when the probe failed.
			if (search->qos_handles[probe_kind])
				search->qos_counts[probe_kind] = target_count;
			else
				search->state = _session_search_state_probe_failed;
		}
	}
}

// Starts the next query or ends the search, once no query or probe is running and session_search_select finds
// no session to join. Widens the range one level at a time, then drops the bounds if allowed.
// The search repeats an unchanged range only if result_count equals the maximum batch size.
// A failed query can leave that count from an earlier query.
// The overall result limit always ends the search.
// @retail 0x90f70
void session_search_advance(s_session_search *search)
{
	if (search->state != _session_search_state_ended && search->task_index == NONE &&
		search->qos_handles[_search_probe_quality] == NONE &&
		search->qos_handles[_search_probe_first_reply] == NONE && !session_search_select(search, 0))
	{
		bool has_widened = false;
		// As in the original, a failed query can count the previous results again.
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
			if (found_count == k_maximum_match_search_results)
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

/* Returns the bottom of the unbroken range of levels that the hopper matches with the party's highest level. */
static __forceinline long session_search_get_lowest_level(s_matchmaking_hopper *hopper, long maximum_level)
{
	return matchmaking_hopper_lowest_matched_level(maximum_level, hopper);
}

/* Inlining is off here to match the original's code. */
#pragma intrinsic(_ReadWriteBarrier)
#pragma inline_depth(0)
// Starts searching for a match for the party and returns the search's active flag. The first query uses the
// party's levels within the hopper's limits. The flag is set even if the query fails to start and stays
// unchanged if buffer allocation fails. Both probe handles must be NONE before the call.
// @retail 0x90880
bool session_search_start(s_session_search *search, long hopper_index, long party_size, long average_level,
	long maximum_level, long minimum_level, long downstream_bandwidth, long upstream_bandwidth,
	s_search_team_identity const *team_identity, long language)
{
	// The three buffers. The original writes out the calls of the heap for each, and below it uses the place of
	// hopper_index again for the sizes of the blocks that it gives back.
	s_matchmaking_hopper *hopper = matchmaking_hopper_get(hopper_index);
	// The lookup precedes the heap accesses to match the original's code.
	_ReadWriteBarrier();
	search->result_buffer_size = k_maximum_match_search_results * sizeof(s_search_result);
	{
		long buffer_size = search->result_buffer_size;
		c_allocator *allocation_interface = g_network_heap.allocator->allocator;
		s_allocator_globals *globals = g_network_heap.allocator;
		void *buffer = allocation_interface->allocate(buffer_size, 0, 0);
		if (!buffer)
		{
			globals->allocator->compact(0);
			buffer = globals->allocator->allocate(buffer_size, 0, 0);
		}
		if (buffer)
			globals->count++;
		search->results = (s_search_result *)buffer;
	}

	// The previous results let the search skip scoring and sorting when nothing has changed.
	{
		long buffer_size = search->result_buffer_size;
		c_allocator *allocation_interface = g_network_heap.allocator->allocator;
		s_allocator_globals *globals = g_network_heap.allocator;
		void *buffer = allocation_interface->allocate(buffer_size, 0, 0);
		if (!buffer)
		{
			globals->allocator->compact(0);
			buffer = globals->allocator->allocate(buffer_size, 0, 0);
		}
		if (buffer)
			globals->count++;
		search->previous_results = buffer;
	}

	// The seen list holds the IDs of sessions that the party tried or whose hosts gave no usable answer to a probe.
	// A session that fails only the eligibility check stays off the list and can qualify in a later query.
	search->seen_capacity = g_network_configuration.maximum_search_result_count;
	search->seen_buffer_size = search->seen_capacity * sizeof(XNKID);
	{
		long buffer_size = search->seen_buffer_size;
		c_allocator *allocation_interface = g_network_heap.allocator->allocator;
		s_allocator_globals *globals = g_network_heap.allocator;
		void *buffer = allocation_interface->allocate(buffer_size, 0, 0);
		if (!buffer)
		{
			globals->allocator->compact(0);
			buffer = globals->allocator->allocate(buffer_size, 0, 0);
		}
		if (buffer)
			globals->count++;
		search->seen = (XNKID *)buffer;
	}

	// The party and the levels that the hopper allows for it.
	if (search->results && search->previous_results && search->seen)
	{
		SEARCH_LONG(search, language) = language;
		SEARCH_LONG(search, average_level) = average_level;
		SEARCH_LONG(search, party_maximum_level) = maximum_level;
		SEARCH_LONG(search, party_minimum_level) = minimum_level;
		SEARCH_LONG(search, hopper_index) = *(long volatile *)&hopper_index;
		// A second pointer supplies the hopper fields between calls to match the original's code.
		s_matchmaking_hopper *hopper_view = hopper;
		search->is_party_limited = hopper_view->type == _matchmaking_hopper_type_teams_party_of_team ||
			hopper_view->type == _matchmaking_hopper_type_players_alone ||
			hopper_view->type == _matchmaking_hopper_type_teams_party_limits;
		SEARCH_FLAG(search, matches_teams) = hopper_view->type == _matchmaking_hopper_type_teams_party_of_team;
		SEARCH_LONG(search, maximum_party_size) = matchmaking_hopper_maximum_party_size(hopper);

		// Each end of the level range stops at its own limit. The end with more room sets the number of steps.
		// The upper limit is the highest level that can play with the lowest level of the first query.
		long lowest = session_search_get_lowest_level(hopper, maximum_level);
		long clamped_minimum = lowest;
		if (minimum_level >= lowest)
			clamped_minimum = minimum_level;
		SEARCH_LONG(search, lowest_level) = lowest;
		SEARCH_LONG(search, first_minimum_level) = clamped_minimum;
		long highest = hopper_view->highest_matched_level[clamped_minimum];
		long steps_down = clamped_minimum - lowest;
		long steps_up = highest - maximum_level;
		long span = steps_up;
		if (steps_down > steps_up)
			span = steps_down;
		SEARCH_LONG(search, highest_level) = highest;
		search->maximum_rating_expansion = span;

		// Start without widening the level range. A null team identity clears the flag
		// but leaves the stored clan ID in use for the team check.
		SEARCH_LONG(search, party_size) = party_size;
		search->rating_expansion = 0;
		bool has_team_identity = team_identity != 0;
		SEARCH_FLAG(search, has_team_identity) = has_team_identity;
		if (has_team_identity)
			search->team_identity = *team_identity;
		SEARCH_LONG(search, downstream_bandwidth) = downstream_bandwidth;
		SEARCH_LONG(search, upstream_bandwidth) = upstream_bandwidth;

		// The first query.
		SEARCH_LONG(search, total_result_count) = 0;
		search->seen_count = 0;
		search->active = true;
		search->state = _session_search_state_running;
		session_search_start_query(search);
	}

	// If one allocation failed, the search releases the other buffers.
	else
	{
		if (search->results)
		{
			void *block = search->results;
			g_network_heap.allocator->allocator->get_info(block, &hopper_index);
			c_allocator *allocation_interface = g_network_heap.allocator->allocator;
			s_allocator_globals *globals = g_network_heap.allocator;
			allocation_interface->release(block, NONE);
			if (block)
				globals->count--;
			search->results = 0;
		}
		if (search->previous_results)
		{
			void *block = search->previous_results;
			g_network_heap.allocator->allocator->get_info(block, &hopper_index);
			c_allocator *allocation_interface = g_network_heap.allocator->allocator;
			s_allocator_globals *globals = g_network_heap.allocator;
			allocation_interface->release(block, NONE);
			if (block)
				globals->count--;
			search->previous_results = 0;
		}
		if (search->seen)
		{
			void *block = search->seen;
			g_network_heap.allocator->allocator->get_info(block, &hopper_index);
			c_allocator *allocation_interface = g_network_heap.allocator->allocator;
			s_allocator_globals *globals = g_network_heap.allocator;
			allocation_interface->release(block, NONE);
			if (block)
				globals->count--;
			search->seen = 0;
		}
	}
	return search->active;
}
#pragma inline_depth(255)
#pragma function(_ReadWriteBarrier)

// Runs one step of an active search. Scores the latest replies before starting more probes or widening the search.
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
