// @flags /O2 /arch:SSE /Gr
/* Counts the failed attempts to upload a game's results and gives the upload up when there were too many.
   online_storage.cpp does the upload itself. */
#include "upload_storage.h"
#include "online_result_cache.h"

void online_result_registration_clear(void);
void online_task_close(long task_index);

/* the number of upload servers, none while the list is not valid */
static __forceinline long online_result_server_count(void)
{
	long count = 0;
	if (g_online_result_cache.valid) count = g_online_result_cache.list.count;
	return count;
}

/* Counts a failed upload attempt. After three for each server, or at once without a server list, it drops the
   list, its query and the pending upload. */
// @retail 0xb4050
void online_result_upload_record_failure(void)
{
	g_upload_storage.attempt_count++;
	if (g_upload_storage.attempt_count >= 3 * online_result_server_count())
	{
		online_result_registration_clear();
		long task_index = g_online_result_cache.server_list_task;
		if (task_index != NONE)
		{
			online_task_close(task_index);
			g_online_result_cache.server_list_task = NONE;
		}
		g_online_result_cache.valid = false;
		g_upload_storage.upload_pending = 0;
	}
}
