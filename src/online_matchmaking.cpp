// @flags /O2 /Gr
/* The online tasks of matchmaking: searching for sessions, listing a session of this machine with the online
   service, keeping its listing up to date, and reading their results. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "online_tasks.h"
#include "online_attributes.h"
#include "online_matchmaking.h"
#include "online_match_attributes.h"

/* The playlist cache and download share a filename. The descriptions use a separate path. */
extern char const g_matchmaking_hopper_cache_filename[] = "multiplayer_hopper.dat";
extern char const g_matchmaking_hopper_descriptions_path_literal[] = "multiplayer\\matchmaking_hopper_descriptions";
extern wchar_t const g_matchmaking_hopper_download_filename[] = L"multiplayer_hopper.dat";

#include "session_search_results.h"
// Examines at most the first *capacity search results. Only sessions with exactly seven attributes
// that parse successfully count toward the returned *capacity. A rejected result can leave its key,
// ID, host address and slot counts in the first unused output slot.
// @retail 0x8fb30
void online_match_search_get_results(long task_index, s_online_match_session_info *output, word *capacity)
{
	s_online_operation_record *task = online_task_try_get(task_index);
	if (task && online_logon_connected())
	{
		PXONLINE_MATCH_SEARCHRESULT *results;
		DWORD count;
		if (SUCCEEDED(XOnlineMatchSearchGetResults((XONLINETASK_HANDLE)task->handle, &results, &count)))
		{
			if (*capacity <= count)
				count = *capacity;
			long written = 0;
			s_online_match_session_info *found_session = output;
			for (DWORD i = 0; i < count; i++)
			{
				found_session->key = results[i]->KeyExchangeKey;
				found_session->session_id = results[i]->SessionID;
				found_session->address = results[i]->HostAddress;
				found_session->output.public_filled_count = results[i]->dwPublicFilled;
				found_session->output.public_open_count = results[i]->dwPublicOpen;
				found_session->output.private_filled_count = results[i]->dwPrivateFilled;
				found_session->output.private_open_count = results[i]->dwPrivateOpen;
				if (results[i]->dwNumAttributes == k_online_match_property_count)
				{
					__int64 properties[k_online_match_property_count];
					if (SUCCEEDED(XOnlineMatchSearchParse(results[i], results[i]->dwNumAttributes,
						g_online_match_attribute_spec_table, properties)))
					{
						online_match_properties_from_attributes(&found_session->output.received_properties, properties);
						written++;
						found_session++;
					}
				}
			}
			*capacity = (word)written;
		}
		else
			*capacity = 0;
	}
	else
		*capacity = 0;
}

// Starts a search for up to k_maximum_match_search_results sessions and returns its task, or NONE. online_task_exists returns at most 1,
// so the limit on tasks at the same time never applies, here and when a session is created or updated.
// @retail 0x8fa80
long online_match_search(const s_range_input *input)
{
	if (online_task_exists(_online_task_type_match_search, k_online_task_any_controller) > 2)
		return NONE;

	long task_index = online_task_new_if_logged_on();
	s_online_operation_record *task = online_task_from_index(task_index);
	if (task)
	{
		s_online_search_parameter attributes[k_online_match_parameter_count];
		long attribute_count = online_match_search_build_parameters(attributes, input);
		DWORD results_size = XOnlineMatchSearchResultsLen(k_maximum_match_search_results,
			k_online_match_property_count, g_online_match_attribute_spec_table);
		if (SUCCEEDED(XOnlineMatchSearch(1, k_maximum_match_search_results, attribute_count,
			(PXONLINE_ATTRIBUTE)attributes, results_size, NULL, (PXONLINETASK_HANDLE)&task->handle)))
		{
			task->flags = _online_task_started_flag;
			task->type = _online_task_type_match_search;
			task->controller_index = NONE;
		}
		else
		{
			online_task_close(task_index);
			return NONE;
		}
	}
	return task_index;
}

// Starts listing a session with the online service and returns the task, or NONE.
// online_match_session_get_info reads the key and id that the service gives it.
// @retail 0x8fcc0
long online_match_session_create(const s_online_match_session_info *session)
{
	long created_task_index = NONE;

	if (online_task_exists(_online_task_type_match_session_create, k_online_task_any_controller) > 2)
		goto done;
	{
		long task_index = online_task_new_if_logged_on();
		created_task_index = task_index;
		s_online_operation_record *task = online_task_from_index(task_index);
		if (task)
		{
			s_online_session_attribute attributes[k_online_match_attribute_count];
			long attribute_count = online_match_session_build_attributes(k_online_match_attribute_count, attributes,
				&session->output.properties);
			if (SUCCEEDED(XOnlineMatchSessionCreate(session->output.public_filled_count,
				session->output.public_open_count, session->output.private_filled_count,
				session->output.private_open_count,
				attribute_count, (PXONLINE_ATTRIBUTE)attributes, NULL, (PXONLINETASK_HANDLE)&task->handle)))
			{
				/* Written this way to match the original's code. */
				long started_task_index = *(volatile long *)&task_index;
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_match_session_create;
				task->controller_index = NONE;
				created_task_index = started_task_index;
			}
			else
			{
				online_task_close(task_index);
				created_task_index = NONE;
			}
		}
	}
done:
	return created_task_index;
}

// Reads the key and id of a session once the task that lists it has ended, and adds this machine's address.
// Returns false while the task still runs. A failed task clears info; without a task info is left as it is,
// and both return true.
// @retail 0x8fd90
bool online_match_session_get_info(long task_index, s_online_match_session_info *info)
{
	s_online_operation_record *task = online_task_try_get(task_index);

	if (task)
	{
		word flags = task->flags;
		if (flags & _online_task_finished_flag)
		{
			if (!(flags & _online_task_failed_flag) && online_logon_connected() &&
				SUCCEEDED(XOnlineMatchSessionGetInfo((XONLINETASK_HANDLE)task->handle, &info->session_id, &info->key)))
			{
				XNetGetTitleXnAddr(&info->address);
			}
			else
			{
				memset(info, 0, sizeof(*info));
			}
		}
		else
		{
			return false;
		}
	}
	return true;
}

// Starts sending the player counts and properties of a listed session to the online service. Returns the
// task, or NONE; a session without an id is not listed and gets none.
// @retail 0x8fe20
long online_match_session_update(const s_online_match_session_info *session)
{
	long update_task_index = NONE;

	if (*(const __int64 *)&session->session_id == 0 || online_task_exists(_online_task_type_match_session_update,
		k_online_task_any_controller) > 2)
		goto done;
	{
		long task_index = online_task_new_if_logged_on();
		update_task_index = task_index;
		s_online_operation_record *task = online_task_from_index(task_index);
		if (task)
		{
			s_online_session_attribute attributes[k_online_match_attribute_count];
			long attribute_count = online_match_session_build_attributes(k_online_match_attribute_count, attributes,
				&session->output.properties);
			if (SUCCEEDED(XOnlineMatchSessionUpdate(session->session_id, session->output.public_filled_count,
				session->output.public_open_count, session->output.private_filled_count,
				session->output.private_open_count,
				attribute_count, (PXONLINE_ATTRIBUTE)attributes, NULL, (PXONLINETASK_HANDLE)&task->handle)))
			{
				/* Written this way to match the original's code. */
				long started_task_index = *(volatile long *)&task_index;
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_match_session_update;
				task->controller_index = NONE;
				update_task_index = started_task_index;
			}
			else
			{
				online_task_close(task_index);
				update_task_index = NONE;
			}
		}
	}
done:
	return update_task_index;
}

/* Tells whether a task has ended, and in succeeded whether it did so without an error. A task that is gone,
   or a lost logon, counts as ended without success. */
// @retail 0x8ff20
bool online_task_get_finished(long task_index, bool *succeeded)
{
	s_online_operation_record *task = online_task_try_get(task_index);
	bool success = false;

	bool result;
	if (task && online_logon_connected())
	{
		if (task->flag_bits.finished)
		{
			success = !task->flag_bits.failed;
			result = true;
		}
		else
		{
			result = false;
		}
	}
	else
	{
		result = true;
	}
	*succeeded = success;
	return result;
}

// Continues a task and tells whether it failed. That the service does not know the session is no failure.
// @retail 0x8ffc0
bool online_task_continue_failed(long task_index)
{
	bool result = false;
	s_online_operation_record *task = online_task_try_get(task_index);
	HRESULT hr = online_task_continue(task);

	if (FAILED(hr) && hr != k_online_error_unknown_session)
		result = true;
	return result;
}
