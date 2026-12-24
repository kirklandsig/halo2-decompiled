#include "transport_and_player_cache.h"
// @flags /O2 /arch:SSE /Gr
/* ONLINE_SESSION_SEARCH.CPP: the Xbox Live matchmaking session searches: the
   online tasks that create, find and delete match sessions, the results of a
   search, and the session identifiers already seen. */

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

/* the release routine retail inlines here */
static inline void free_block(void *block)
{
	long info;
	g_network_heap_allocator->allocator->get_info(block, &info);
	s_allocator_globals *globals = g_network_heap_allocator;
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

/* the details a session's qos reply carries (at +0xa4 of a search result): whether
   they arrived, then the values the reply holds (0x14c bytes) */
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
	long unknown68;
	byte unknown6c[0x150 - 0x6c];
};

/* a session a search found (0x204 bytes) */
struct s_search_result
{
	bool valid;
	bool unknown01;
	bool seen;
	byte unknown03;
	long unknown04;
	bool unknown08;
	byte unknown09[3];
	byte search_result[0x68];
	bool unknown74;
	bool unknown75;
	byte unknown76[2];
	long unknown78;
	long unknown7c;
	long unknown80;
	s_qos_result qos;
	s_search_result_details details;
	long unknown1f4;
	long field1f8;
	long field1fc;
	long field200;
};

/* a session search */
struct s_session_search
{
	bool active;
	byte unknown01[3];
	dword start_time;
	long state;
	byte unknown0c[8];
	bool flag14;
	byte unknown15[7];
	long unknown1c;
	long unknown20;
	byte unknown24[0x34 - 0x24];
	long minimum_score;
	byte unknown38[0x70 - 0x38];
	long task_index;
	long qos_handles[2];
	long qos_counts[2];
	long result_count;
	long unknown88;
	s_search_result *results;
	void *unknown90;
	long seen_count;
	long seen_capacity;
	long unknown9c;
	XNKID *seen;
};

/* the parts of a session a search compares */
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

// Gets the first session that a finished lookup found: ids, address, open slots and properties.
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

/* sets the lowest score a session must reach: it falls from the strictest
   score to the loosest as the search widens */
static inline void session_search_set_minimum_score(s_session_search *search)
{
	if (search->unknown1c != NONE && search->unknown20 > 0)
		search->minimum_score = (long)((real)g_network_configuration.value1e8 + ((real)search->unknown1c / (real)search->unknown20) * ((real)g_network_configuration.value1ec - (real)g_network_configuration.value1e8));
	else
		search->minimum_score = g_network_configuration.value1ec;
}

extern "C" void _ReadWriteBarrier(void);
// Sets the level range and lowest score for the present width of the search and starts an online query.
// @retail 0x90b30
void session_search_start_query(s_session_search *search)
{
	long current = search->unknown1c;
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
	memset(search->results, 0, search->unknown88);
	memset(search->unknown90, 0, search->unknown88);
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
	XNKID field_10;
};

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
			HRESULT result = XOnlineMatchSessionDelete(((s_match_session_id_view const *)session)->field_10, NULL, (PXONLINETASK_HANDLE)&task->handle);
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

/* the release routine, with the block's size written to *info */
static inline void release_block(void *block, long *info)
{
	g_network_heap_allocator->allocator->get_info(block, info);
	s_allocator_globals *globals = g_network_heap_allocator;
	g_network_heap_allocator->allocator->release(block, NONE);
	if (block != 0)
		globals->count--;
}

/* stops a session search: cancels its online task and its QoS lookups and
   releases its buffers */
// @retail 0x90c80
void __stdcall session_search_stop(byte *p)
{
	/* retail writes each block's size over the parameter, which is dead by
	   then */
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
	if (search->unknown90)
	{
		release_block(search->unknown90, (long *)&p);
		search->unknown90 = 0;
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

// Takes over the sessions that the online query found, and marks those that were seen before.
// @retail 0x902b0
void session_search_collect_results(s_session_search *arg_0)
{
	s_match_result_data local_0[50];
	long local_1 = arg_0->task_index;
	if (local_1 != NONE)
	{
		long local_2 = online_task_poll(local_1);
		if (local_2 < 0)
			goto local_5;
		if (local_2 <= 1)
			return;
		if (local_2 == 2)
		{
			word local_3 = 50;
			online_match_search_get_results(local_1, (s_online_match_result *)local_0, &local_3);
			arg_0->result_count = local_3;
			long local_4 = 0;
			for (; local_4 < arg_0->result_count; local_4++)
			{
				arg_0->results[local_4].valid = true;
				arg_0->results[local_4].seen = session_search_seen(arg_0, &local_0[local_4].id);
				arg_0->results[local_4].unknown01 = !arg_0->results[local_4].seen;
				arg_0->results[local_4].unknown08 = true;
				arg_0->results[local_4].unknown04 = local_4;
				memcpy(arg_0->results[local_4].search_result, &local_0[local_4], sizeof(local_0[local_4]));
				arg_0->results[local_4].unknown7c = NONE;
				*(word *)&arg_0->results[local_4].unknown74 = 0;
			}
			for (; local_4 < 50; local_4++)
				arg_0->results[local_4].valid = false;
		}
local_5:
		if (arg_0->task_index != NONE)
		{
			online_task_close(arg_0->task_index);
			arg_0->task_index = NONE;
		}
	}
}


/* the session identifier in a result */
static inline XNKID const *search_result_id(s_search_result const *result)
{
	return (XNKID const *)(result->search_result + 0x10);
}

// @retail 0x912d0
void session_search_mark_seen(s_session_search *search, s_search_result *result)
{
	if (!result->seen)
	{
		XNKID const *id = search_result_id(result);
		result->seen = true;
		result->unknown01 = false;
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

// Stores the replies of the probed sessions, and marks as seen those that failed or sent nothing useful.
// @retail 0x905a0
void __stdcall session_search_read_probes(s_session_search *search, long kind)
{
	if (search->qos_handles[kind] != NONE)
	{
		bool complete = qos_is_complete(search->qos_handles[kind]);
		for (long i = 0; i < MAXIMUM_SEARCH_RESULTS; i++)
		{
			s_search_result *entry = &search->results[i];
			if (entry->valid && entry->unknown01 && entry->unknown7c != NONE && entry->unknown78 == kind)
			{
				long state = qos_target_status(search->qos_handles[kind], entry->unknown7c);
				if (state != entry->unknown80)
				{
					entry->unknown80 = state;
					switch (state)
					{
					case 0: break;
					case 1: break;
					case 2: break;
					case 3: session_search_mark_seen(search, entry); break;
					case 4: session_search_mark_seen(search, entry); break;
					case 5:
						{
							if (!qos_target_result(search->qos_handles[kind], entry->unknown7c, &entry->qos))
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
									((bool *)&entry->unknown74)[kind] = true;
									entry->unknown7c = NONE;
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
				if (entry->valid && entry->unknown01 && entry->unknown7c != NONE && entry->unknown78 == kind)
					entry->unknown7c = NONE;
			}
			if (search->qos_handles[kind] != NONE)
			{
				qos_release(search->qos_handles[kind]);
				search->qos_handles[kind] = NONE;
			}
		}
	}
}

// @retail 0x91320
void session_search_mark_session(s_session_search *search, s_search_session const *session)
{
	if (search->active)
	{
		for (s_search_result *result = search->results; result < search->results + MAXIMUM_SEARCH_RESULTS; result++)
		{
			if (result->valid && result->unknown74 && memcmp(&session->id, (byte *)result + 0xbc, sizeof(XNKID)) == 0)
			{
				session_search_mark_seen(search, result);
				return;
			}
		}
	}
}

// @retail 0x91380
void session_search_get_progress(s_session_search *search, long *first, long *last, long *count, long *total)
{
	if (search->active)
	{
		long start;
		long end;
		if (search->flag14)
		{
			end = search->unknown20;
			start = search->unknown1c;
		}
		else
		{
			long current = search->unknown20;
			long previous = search->unknown1c;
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

/* the order of the search results: whether a sorts before b */
// @retail 0x90f10
bool __stdcall session_search_result_precedes(void const *a, void const *b, void const *context)
{
	s_search_result const *first = (s_search_result const *)a;
	s_search_result const *second = (s_search_result const *)b;
	if (first->field1f8 < second->field1f8)
		return true;
	if (first->field1f8 > second->field1f8)
		return false;
	if (first->unknown74)
	{
		if (first->qos.rtt_median > second->qos.rtt_median)
			return true;
		if (first->qos.rtt_median < second->qos.rtt_median)
			return false;
	}
	if (first->field1fc > second->field1fc)
		return true;
	if (first->field1fc < second->field1fc)
		return false;
	if (first->details.unknown68 > second->details.unknown68)
		return true;
	if (first->details.unknown68 < second->details.unknown68)
		return false;
	return false;
}

static inline bool session_search_version_allowed(long type, long lower, long upper)
{
	return type == 4 && lower >= 0x2651 && upper <= 0x2651;
}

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
		long local_0 = SEARCH_LONG(entry, 0xac);
		long upper = *(volatile long *)((byte *)entry + 0xb4);
		dword lower = *(volatile long *)((byte *)entry + 0xb0);
		if (!session_search_version_allowed(local_0, lower, upper))
			return false;
	}
	if (g_transport_globals.initialized && g_transport_globals.started)
		transport_title_address_update();
	bool address_valid = g_transport_has_own_address;
	XNADDR address = g_transport_title_xnet_address;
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

// @retail 0x91000
void __stdcall session_search_score_and_sort(s_session_search *search)
{
	if (memcmp(search->unknown90, search->results, search->unknown88) == 0)
		return;
	s_search_result *entry = search->results;
	s_search_result *local_0 = entry + MAXIMUM_SEARCH_RESULTS;
	for (; entry < local_0; entry++)
	{
		s_search_result_details *details = &entry->details;
		entry->field1f8 = 0;
		if (entry->valid && entry->unknown01 && !session_search_result_allowed(search, entry))
			entry->unknown01 = false;
		if (entry->valid && entry->unknown01)
		{
			bool has_details = details->valid;
			long kind;
			long value;
			long count;
			if (has_details)
			{
				value = SEARCH_LONG(details, 0x7c);
				kind = details->unknown68;
				count = SEARCH_LONG(details, 0x78);
			}
			else
			{
				kind = SEARCH_LONG(entry, 0x60);
				value = SEARCH_LONG(entry, 0x5c);
				count = SEARCH_LONG(entry, 0x6c);
			}
			entry->field1fc = abs(value - SEARCH_LONG(search, 0x4c));
			if (entry->field1fc <= g_network_configuration.value1f0)
				entry->field1f8 += g_network_configuration.value1f4 - ((g_network_configuration.value1f4 -
					g_network_configuration.value1f8) / (g_network_configuration.value1f0 + 1)) * entry->field1fc;
			if (kind == SEARCH_LONG(search, 0x38))
				entry->field1f8 += g_network_configuration.value340;
			long bounded = count < 0 ? 0 : (count > g_network_configuration.value344 ? g_network_configuration.value344 : count);
			entry->field200 = bounded;
			entry->field1f8 = (long)(entry->field1f8 + bounded * g_network_configuration.value348);
			if (has_details)
			{
				if ((SEARCH_LONG(details, 0x54) < g_network_configuration.valuedc ||
					SEARCH_LONG(details, 0x58) < g_network_configuration.valued8) &&
					SEARCH_LONG(search, 0x58) >= g_network_configuration.valuedc &&
					SEARCH_LONG(search, 0x5c) >= g_network_configuration.valued8)
					entry->field1f8 += g_network_configuration.value350;
				entry->field1f8 += g_network_configuration.value1fc[SEARCH_LONG(search, 0x6c)][SEARCH_LONG(details, 0x14)];
			}
			if (entry->unknown74)
			{
				real value = entry->qos.rtt_median * 0.01f;
				value = value < 0.0f ? 0.0f : (value > 9.0f ? 9.0f : value);
				long index = (long)value;
				long score;
				if (index < 9)
				{
					real lower = (real)g_network_configuration.value1c0[index];
					real upper = (real)g_network_configuration.value1c0[index + 1];
					score = (long)(lower + (value - index) * (upper - lower));
				}
				else
					score = g_network_configuration.value1c0[9];
				entry->field1f8 += score;
			}
		}
	}
	array_quicksort(search->results, MAXIMUM_SEARCH_RESULTS, sizeof(s_search_result), session_search_result_precedes, 0);
	memcpy(search->unknown90, search->results, search->unknown88);
}

static inline long session_search_elapsed(dword start_time)
{
	return (long)((g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount()) - start_time);
}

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
			if (entry->valid && entry->unknown01)
			{
				candidate_count++;
				if (entry->unknown74)
				{
					ready_count++;
					if (entry->field1f8 >= search->minimum_score && selected == 0)
						selected = entry;
				}
			}
		}
		bool ready = selected && (ready_count == candidate_count ||
			(ready_count >= (candidate_count >> 2) && session_search_elapsed(search->start_time) > g_network_configuration.value354));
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

// Starts probing the found sessions whose connection quality is unknown or too old.
// @retail 0x90420
void __stdcall session_search_start_probes(s_session_search *arg_0, long arg_1)
{
	if (arg_0->qos_handles[arg_1] == NONE)
	{
		long local_0 = 0;
		s_qos_target local_1[MAXIMUM_SEARCH_RESULTS];
		for (long local_2 = 0; local_2 < MAXIMUM_SEARCH_RESULTS; local_2++)
		{
			s_search_result *local_3 = &arg_0->results[local_2];
			if (local_3->valid && local_3->unknown01)
			{
				bool local_4 = false;
				if (!((bool *)&local_3->unknown74)[arg_1])
					local_4 = true;
				if (arg_1 == 0)
				{
					if (local_3->unknown74 && session_search_elapsed(SEARCH_LONG(local_3, 0x1f4)) > g_network_configuration.value35c)
						local_4 = true;
					local_4 = local_4 && local_3->unknown75;
				}
				if (local_4)
				{
					local_1[local_0].kid = *(XNKID *)(local_3->search_result + 0x10);
					local_1[local_0].key = *(XNKEY *)local_3->search_result;
					local_1[local_0].xna = *(XNADDR *)(local_3->search_result + 0x18);
					local_3->unknown78 = arg_1;
					local_3->unknown7c = local_0;
					local_0++;
					local_3->unknown80 = 0;
				}
			}
		}
		if (local_0 > 0)
		{
			arg_0->qos_handles[arg_1] = qos_lookup(arg_1, local_0, g_network_configuration.value358, local_1);
			if (arg_0->qos_handles[arg_1])
				arg_0->qos_counts[arg_1] = local_0;
			else
				arg_0->state = 5;
		}
	}
}

// Starts a wider query when the last one gave no fit session, or ends the search at its limit.
// @retail 0x90f70
void session_search_advance(s_session_search *arg_0)
{
	if (arg_0->state != 0 && arg_0->task_index == NONE && arg_0->qos_handles[0] == NONE &&
		arg_0->qos_handles[1] == NONE && !session_search_select(arg_0, 0))
	{
		bool local_1 = false;
		long local_0 = arg_0->result_count;
		long local_2 = SEARCH_LONG(arg_0, 0xc) + local_0;
		SEARCH_LONG(arg_0, 0xc) = local_2;
		if (SEARCH_LONG(arg_0, 0xc) >= g_network_configuration.value1b8)
			goto local_3;
		{
			if (arg_0->unknown1c != NONE)
			{
				if (arg_0->unknown1c < arg_0->unknown20)
				{
					arg_0->unknown1c++;
					local_1 = true;
				}
				else if (arg_0->unknown1c == arg_0->unknown20 && !arg_0->flag14)
				{
					arg_0->unknown1c = NONE;
					local_1 = true;
				}
			}
			if (local_0 == MAXIMUM_SEARCH_RESULTS)
				goto local_4;
			if (!local_1)
				goto local_3;
		}
local_4:
		session_search_start_query(arg_0);
	}
	return;
local_3:
	arg_0->state = 0;
}


struct s_surface_description;
s_surface_description *matchmaking_hopper_get(long arg_0);
long matchmaking_hopper_maximum_party_size(s_surface_description *arg_0);
long matchmaking_hopper_lowest_matched_rating(long arg_0, s_surface_description *arg_1);

struct s_matchmaking_hopper_view
{
	long field_0;
	byte field_4[0x518];
	char field_51c[128];
};

struct s_search_team_identity
{
	dword field_0[3];
};

PRIVATE inline void *session_search_allocate_block(long arg_0)
{
	s_allocator_globals *local_0 = g_network_heap_allocator;
	void *local_1 = local_0->allocator->allocate(arg_0, 0, 0);
	if (!local_1)
	{
		local_0->allocator->compact(0);
		local_1 = local_0->allocator->allocate(arg_0, 0, 0);
	}
	if (local_1)
		local_0->count++;
	return local_1;
}

static __forceinline long session_search_get_lowest_level(s_surface_description *description, long limit)
{
	return matchmaking_hopper_lowest_matched_rating(limit, description);
}

#pragma intrinsic(_ReadWriteBarrier)
#pragma inline_depth(0)
// Allocates the buffers of a search, sets its level range from the playlist and starts the first query.
// @retail 0x90880
bool session_search_start(s_session_search *arg_0, long arg_1, long arg_2, long arg_3, long arg_4, long arg_5, long arg_6, long arg_7, s_search_team_identity const *arg_8, long arg_9)
{
	s_surface_description *local_0 = matchmaking_hopper_get(arg_1);
	_ReadWriteBarrier();
	arg_0->unknown88 = 50 * sizeof(s_search_result);
	{
		long local_12 = arg_0->unknown88;
		c_allocator *allocation_interface = g_network_heap_allocator->allocator;
		s_allocator_globals *local_10 = g_network_heap_allocator;
		void *local_11 = allocation_interface->allocate(local_12, 0, 0);
		if (!local_11)
		{
			local_10->allocator->compact(0);
			local_11 = local_10->allocator->allocate(local_12, 0, 0);
		}
		if (local_11)
			local_10->count++;
		arg_0->results = (s_search_result *)local_11;
	}
	{
		long local_12 = arg_0->unknown88;
		c_allocator *allocation_interface = g_network_heap_allocator->allocator;
		s_allocator_globals *local_10 = g_network_heap_allocator;
		void *local_11 = allocation_interface->allocate(local_12, 0, 0);
		if (!local_11)
		{
			local_10->allocator->compact(0);
			local_11 = local_10->allocator->allocate(local_12, 0, 0);
		}
		if (local_11)
			local_10->count++;
		arg_0->unknown90 = local_11;
	}
	arg_0->seen_capacity = g_network_configuration.value1b8;
	arg_0->unknown9c = arg_0->seen_capacity * sizeof(XNKID);
	{
		long local_12 = arg_0->unknown9c;
		c_allocator *allocation_interface = g_network_heap_allocator->allocator;
		s_allocator_globals *local_10 = g_network_heap_allocator;
		void *local_11 = allocation_interface->allocate(local_12, 0, 0);
		if (!local_11)
		{
			local_10->allocator->compact(0);
			local_11 = local_10->allocator->allocate(local_12, 0, 0);
		}
		if (local_11)
			local_10->count++;
		arg_0->seen = (XNKID *)local_11;
	}
	if (arg_0->results && arg_0->unknown90 && arg_0->seen)
	{
		SEARCH_LONG(arg_0, 0x6c) = arg_9;
		SEARCH_LONG(arg_0, 0x4c) = arg_3;
		SEARCH_LONG(arg_0, 0x50) = arg_4;
		SEARCH_LONG(arg_0, 0x54) = arg_5;
		SEARCH_LONG(arg_0, 0x10) = *(long volatile *)&arg_1;
		s_matchmaking_hopper_view *local_1 = (s_matchmaking_hopper_view *)local_0;
		arg_0->flag14 = local_1->field_0 == 5 || local_1->field_0 == 2 || local_1->field_0 == 4;
		SEARCH_FLAG(arg_0, 0x15) = local_1->field_0 == 5;
		SEARCH_LONG(arg_0, 0x18) = matchmaking_hopper_maximum_party_size(local_0);
		long local_2 = session_search_get_lowest_level(local_0, arg_4);
		long highest = local_2;
		if (arg_5 >= local_2)
			highest = arg_5;
		SEARCH_LONG(arg_0, 0x60) = local_2;
		SEARCH_LONG(arg_0, 0x68) = highest;
		long rating = local_1->field_51c[highest];
		long local_3 = highest - local_2;
		long local_4 = rating - arg_4;
		long span = local_4;
		if (local_3 > local_4)
			span = local_3;
		SEARCH_LONG(arg_0, 0x64) = rating;
		arg_0->unknown20 = span;
		SEARCH_LONG(arg_0, 0x38) = arg_2;
		arg_0->unknown1c = 0;
		bool has_extra = arg_8 != 0;
		SEARCH_FLAG(arg_0, 0x3c) = has_extra;
		if (has_extra)
			*(s_search_team_identity *)((byte *)arg_0 + 0x3d) = *arg_8;
		SEARCH_LONG(arg_0, 0x58) = arg_6;
		SEARCH_LONG(arg_0, 0x5c) = arg_7;
		SEARCH_LONG(arg_0, 0xc) = 0;
		arg_0->seen_count = 0;
		arg_0->active = true;
		arg_0->state = 1;
		session_search_start_query(arg_0);
	}
	else
	{
		if (arg_0->results)
		{
			void *local_12 = arg_0->results;
			g_network_heap_allocator->allocator->get_info(local_12, &arg_1);
			c_allocator *release_interface = g_network_heap_allocator->allocator;
			s_allocator_globals *local_11 = g_network_heap_allocator;
			release_interface->release(local_12, NONE);
			if (local_12)
				local_11->count--;
			arg_0->results = 0;
		}
		if (arg_0->unknown90)
		{
			void *local_12 = arg_0->unknown90;
			g_network_heap_allocator->allocator->get_info(local_12, &arg_1);
			c_allocator *release_interface = g_network_heap_allocator->allocator;
			s_allocator_globals *local_11 = g_network_heap_allocator;
			release_interface->release(local_12, NONE);
			if (local_12)
				local_11->count--;
			arg_0->unknown90 = 0;
		}
		if (arg_0->seen)
		{
			void *local_12 = arg_0->seen;
			g_network_heap_allocator->allocator->get_info(local_12, &arg_1);
			c_allocator *release_interface = g_network_heap_allocator->allocator;
			s_allocator_globals *local_11 = g_network_heap_allocator;
			release_interface->release(local_12, NONE);
			if (local_12)
				local_11->count--;
			arg_0->seen = 0;
		}
	}
	return arg_0->active;
}
#pragma inline_depth(255)
#pragma function(_ReadWriteBarrier)

// Runs a session search for a frame: results, probes, scores and the next query.
// @retail 0x90840
void session_search_update(s_session_search *arg_0)
{
	if (arg_0->active)
	{
		session_search_collect_results(arg_0);
		session_search_read_probes(arg_0, 0);
		session_search_read_probes(arg_0, 1);
		session_search_score_and_sort(arg_0);
		session_search_start_probes(arg_0, 0);
		session_search_start_probes(arg_0, 1);
		session_search_advance(arg_0);
	}
}
