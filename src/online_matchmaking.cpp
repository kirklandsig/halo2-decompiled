// @flags /O2 /Gr
/* The online tasks of matchmaking: searching for sessions (task type 6), listing a session of this machine
   with the online service (type 7), keeping its listing up to date (type 10), and reading their results. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "online_tasks.h"
#include "online_attributes.h"

long online_match_search_build_parameters(s_entry_pair *out, const s_range_input *in);
long online_match_session_build_attributes(long count, s_property_entry *out, const s_property_input *in);

/* The playlist cache and download share a filename. The descriptions use a separate path. */
extern char const g_matchmaking_hopper_cache_filename[] = "multiplayer_hopper.dat";
extern char const g_matchmaking_hopper_descriptions_path_literal[] = "multiplayer\\matchmaking_hopper_descriptions";
extern wchar_t const g_matchmaking_hopper_download_filename[] = L"multiplayer_hopper.dat";

/* a session as its host lists it with the online service */
struct s_online_match_session
{
	byte unknown00[0x10];
	XNKID session_id;
	byte unknown18[0x3c - 0x18];
	DWORD public_filled;
	DWORD public_open;
	DWORD private_filled;
	DWORD private_open;
	s_property_input properties;
};

/* the key, id and address of a session that was just listed */
struct s_online_match_session_info
{
	XNKEY key;
	XNKID session_id;
	XNADDR address;
	byte unknown3c[0x68 - 0x3c];
};

/* the seven properties of a found session */
struct s_long7
{
	long values[7];
};
void online_match_properties_from_attributes(s_long7 *out, const __int64 *in);

/* one session that a search found */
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

// Examines at most the first *capacity search results. Only sessions with exactly seven attributes
// that parse successfully count toward the returned *capacity. A rejected result can leave its key,
// ID, host address and slot counts in the first unused output slot.
// @retail 0x8fb30
void online_match_search_get_results(long task_index, s_online_match_result *output, word *capacity)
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
			s_online_match_result *found_session = output;
			for (DWORD i = 0; i < count; i++)
			{
				found_session->key = results[i]->KeyExchangeKey;
				found_session->id = results[i]->SessionID;
				found_session->address = results[i]->HostAddress;
				found_session->public_filled = results[i]->dwPublicFilled;
				found_session->public_open = results[i]->dwPublicOpen;
				found_session->private_filled = results[i]->dwPrivateFilled;
				found_session->private_open = results[i]->dwPrivateOpen;
				if (results[i]->dwNumAttributes == 7)
				{
					__int64 properties[7];
					if (SUCCEEDED(XOnlineMatchSearchParse(results[i], results[i]->dwNumAttributes, g_online_match_attribute_spec_table, properties)))
					{
						online_match_properties_from_attributes(&found_session->properties, properties);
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

// Starts a search for up to 50 sessions and returns its task, or NONE. online_task_exists returns at most 1,
// so the limit on tasks at the same time never applies, here and when a session is created or updated.
// @retail 0x8fa80
long online_match_search(const s_range_input *input)
{
	if (online_task_exists(6, 0xff) > 2)
		return NONE;

	long task_index = online_task_new_if_logged_on();
	s_online_operation_record *task = online_task_from_index(task_index);
	if (task)
	{
		s_entry_pair attributes[12];
		long attribute_count = online_match_search_build_parameters(attributes, input);
		DWORD results_size = XOnlineMatchSearchResultsLen(50, 7, g_online_match_attribute_spec_table);
		if (SUCCEEDED(XOnlineMatchSearch(1, 50, attribute_count, (PXONLINE_ATTRIBUTE)attributes, results_size, NULL, (PXONLINETASK_HANDLE)&task->handle)))
		{
			task->flags = 1;
			task->type = 6;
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
long online_match_session_create(const s_online_match_session *session)
{
	long created_task_index = NONE;

	if (online_task_exists(7, 0xff) > 2) goto done;
	{
		long task_index = online_task_new_if_logged_on();
		created_task_index = task_index;
		s_online_operation_record *task = online_task_from_index(task_index);
		if (task)
		{
			s_property_entry attributes[15];
			long attribute_count = online_match_session_build_attributes(15, attributes, &session->properties);
			if (SUCCEEDED(XOnlineMatchSessionCreate(session->public_filled, session->public_open, session->private_filled, session->private_open,
				attribute_count, (PXONLINE_ATTRIBUTE)attributes, NULL, (PXONLINETASK_HANDLE)&task->handle)))
			{
				/* Written this way to match the original's code. */
				long started_task_index = *(volatile long *)&task_index;
				task->flags = 1;
				task->type = 7;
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
		if (flags & 4)
		{
			if (!(flags & 0x20) && online_logon_connected() &&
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
long online_match_session_update(const s_online_match_session *session)
{
	long update_task_index = NONE;

	if (*(const __int64 *)&session->session_id == 0 || online_task_exists(10, 0xff) > 2) goto done;
	{
		long task_index = online_task_new_if_logged_on();
		update_task_index = task_index;
		s_online_operation_record *task = online_task_from_index(task_index);
		if (task)
		{
			s_property_entry attributes[15];
			long attribute_count = online_match_session_build_attributes(15, attributes, &session->properties);
			if (SUCCEEDED(XOnlineMatchSessionUpdate(session->session_id, session->public_filled, session->public_open, session->private_filled, session->private_open,
				attribute_count, (PXONLINE_ATTRIBUTE)attributes, NULL, (PXONLINETASK_HANDLE)&task->handle)))
			{
				/* Written this way to match the original's code. */
				long started_task_index = *(volatile long *)&task_index;
				task->flags = 1;
				task->type = 10;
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

HRESULT online_task_continue(s_online_operation_record *task);

// Continues a task and tells whether it failed, except with the error 0x80155100, which is let pass.
// @retail 0x8ffc0
bool online_task_continue_failed(long task_index)
{
	bool result = false;
	s_online_operation_record *task = online_task_try_get(task_index);
	HRESULT hr = online_task_continue(task);

	if (FAILED(hr) && hr != 0x80155100)
		result = true;
	return result;
}
