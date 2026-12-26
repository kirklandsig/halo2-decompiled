// @flags /O2 /Ob1 /Gr
/* Sends feedback about another player, asks the online service whether it has new content to download, and
   walks through the downloaded content on the hard disk. */

#include "base_definitions.h"
#include "window_channels.h"
#include "level_catalog.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include <wchar.h>
#include "online_tasks.h"
#include "online_feedback.h"
#include "multiplayer_map_packages.h"

// The final menu rows follow e_feedback_kind in settings_and_options_screens.cpp.
// Their service codes run in descending order.
enum
{
	_online_feedback_bad_clan = 12,
	_online_feedback_message_1 = 11,
	_online_feedback_message_2 = 10
};

/* set when the online service has new content; online_tasks.cpp does so when the check has finished */
bool g_online_offering_has_unseen_downloads;

// Requests feedback delivery about the player identified by xuid. The feedback kind selects a service code.
// The task closes itself when it finishes, even on failure.
// @retail 0x8d3d0
void online_feedback_send(const XUID *xuid, DWORD controller_index, long feedback_kind)
{
	XONLINE_FEEDBACK_TYPE types[] =
	{
		XONLINE_FEEDBACK_POS_ATTITUDE,
		XONLINE_FEEDBACK_POS_SESSION,
		XONLINE_FEEDBACK_NEG_NICKNAME,
		XONLINE_FEEDBACK_NEG_GAMEPLAY,
		XONLINE_FEEDBACK_NEG_SCREAMING,
		XONLINE_FEEDBACK_NEG_HARASSMENT,
		XONLINE_FEEDBACK_NEG_LEWDNESS,
		(XONLINE_FEEDBACK_TYPE)_online_feedback_bad_clan,
		(XONLINE_FEEDBACK_TYPE)_online_feedback_message_1,
		(XONLINE_FEEDBACK_TYPE)_online_feedback_message_2,
	};
	long task_index = online_task_new_if_logged_on();
	s_online_operation_record *task = online_task_try_get(task_index);

	if (task)
	{
		XONLINE_FEEDBACK_PARAMS params;
		params.lpStringParam = NULL;
		if (SUCCEEDED(XOnlineFeedbackSend(controller_index, *xuid, types[feedback_kind], &params, NULL,
			(PXONLINETASK_HANDLE)&task->handle)))
		{
			task->flags = _online_task_started_flag | _online_task_closes_itself_flag;
			task->type = _online_task_type_feedback;
			task->controller_index = controller_index;
		}
		else
		{
			online_task_close(task_index);
		}
	}
}

// Starts the online task that asks for new content; the task or NONE.
// @retail 0x8d4d0
long online_offering_check_new_content(void)
{
	long task_index = online_task_new_if_logged_on();

	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_get(task_index);
		if (task)
		{
			g_online_offering_has_unseen_downloads = false;
			if (SUCCEEDED(XOnlineOfferingIsNewContentAvailable(0xffffffff, NULL,
				(PXONLINETASK_HANDLE)&task->handle)))
			{
				task->flags = _online_task_started_flag | _online_task_closes_itself_flag;
				task->type = _online_task_type_check_new_content;
				task->controller_index = NONE;
			}
			else
			{
				online_task_close(task_index);
				task_index = NONE;
			}
		}
	}
	return task_index;
}

// Terminate both names even when the directory entry fills the entire buffer.
// @retail 0x8d550
void content_item_from_find_data(const XCONTENT_FIND_DATA *find_data, s_content_item *item)
{
	strncpy(item->directory, find_data->szContentDirectory, MAX_PATH);
	item->directory[MAX_PATH - 1] = 0;
	wchar_t *display_name = item->display_name;
	wcsncpy(display_name, find_data->szDisplayName, MAX_CONTENT_DISPLAY_NAME - 1);
	display_name[MAX_CONTENT_DISPLAY_NAME - 1] = 0;
}

// Finds the first content package and returns a handle through find_handle. An empty search returns false.
// Only unexpected errors raise the main menu warning in either search function.
// @retail 0x8d5a0
bool content_find_first(s_content_item *item, HANDLE *find_handle)
{
	XCONTENT_FIND_DATA find_data;
	SetLastError(0);
	HANDLE handle = XFindFirstContent("t:\\", 0, &find_data);
	*find_handle = 0;
	memset(item, 0, sizeof(*item));
	if (handle == INVALID_HANDLE_VALUE)
	{
		if (GetLastError() != ERROR_FILE_NOT_FOUND)
			g_window_manager.music_and_content_status[k_content_failed_status] = true;
		return false;
	}
	content_item_from_find_data(&find_data, item);
	*find_handle = handle;
	return true;
}

// Closes the handle and returns false on error or at the end of the list.
// @retail 0x8d620
bool content_find_next(HANDLE find_handle, s_content_item *item)
{
	bool result = false;
	XCONTENT_FIND_DATA find_data;
	memset(item, 0, sizeof(*item));
	if (XFindNextContent(find_handle, &find_data))
	{
		content_item_from_find_data(&find_data, item);
		result = true;
	}
	else
	{
		if (GetLastError() != ERROR_NO_MORE_FILES)
			g_window_manager.music_and_content_status[k_content_failed_status] = true;
		XFindClose(find_handle);
	}
	return result;
}
