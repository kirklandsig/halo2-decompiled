// @flags /O2 /arch:SSE /Gr
/* Counts the failed attempts to upload a game's results and gives the upload up when there were too many.
   online_storage.cpp does the upload itself. */
#include "upload_storage.h"
#include "online_result_cache.h"
#include "online_result_upload.h"
#include "online_tasks.h"

enum { k_upload_attempts_per_server = 3 };

/* Returns the number of upload servers in the current list. An invalid list counts as zero servers
   even if the previous count is still cached. */
static __forceinline long online_result_server_count(void)
{
	long count = 0;
	if (g_online_result_cache.valid)
		count = g_online_result_cache.list.count;
	return count;
}

/* Counts a failed attempt to upload game results and gives up when the failure limit is reached.
   Giving up unregisters the current server, cancels the query, invalidates the server list and clears
   the pending upload. It does not call http_connection_close on the upload connection.
   Without a valid list the first failure is enough. */
// @retail 0xb4050
void online_result_upload_record_failure(void)
{
	g_upload_storage.attempt_count++;
	if (g_upload_storage.attempt_count >= k_upload_attempts_per_server * online_result_server_count())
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
