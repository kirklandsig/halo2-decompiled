// @flags /O2 /Ob1 /Gr
/* Asks the online service whether it has new content to download, and walks through the downloaded content on
   the hard disk. */

#include "base_definitions.h"
#include "window_channels.h"
#include "level_catalog.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include <wchar.h>
#include "online_tasks.h"
#include "online_content.h"
#include "multiplayer_map_packages.h"

// The service takes a category mask. The check sets every bit.
#define k_online_offering_all_categories 0xffffffff

/* set when the online service has new content; online_tasks.cpp does so when the check has finished */
bool g_online_offering_has_unseen_downloads;

// Starts a check for new downloads and returns its task index or NONE on failure.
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
			// The task stores the service handle in a generic pointer.
			if (SUCCEEDED(XOnlineOfferingIsNewContentAvailable(k_online_offering_all_categories, NULL,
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

// Copies the directory and the display name of a content package from a search result into item.
// Both names end in zero even when they fill the entire buffer.
// @retail 0x8d550
void content_item_from_find_data(const XCONTENT_FIND_DATA *find_data, s_content_item *item)
{
	strncpy(item->directory, find_data->szContentDirectory, MAX_PATH);
	item->directory[MAX_PATH - 1] = 0;
	wchar_t *display_name = item->display_name;
	wcsncpy(display_name, find_data->szDisplayName, MAX_CONTENT_DISPLAY_NAME - 1);
	display_name[MAX_CONTENT_DISPLAY_NAME - 1] = 0;
}

// Returns true when it fills item with the first content package and gives the open search handle
// through find_handle. An empty search or an error clears both outputs and returns false.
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

// Copies the next content package into item and returns true, leaving the search open. Closes the handle and
// returns false on error or at the end of the list.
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
