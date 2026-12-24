// @flags /O2 /arch:SSE /Gr
/* What the interface shows of an online task: the progress of a transfer, and the error string for the result
   the task failed with. */

#include "base_definitions.h"
#include "globals.h"
#include "online_tasks.h"
#include <xtl.h>
#include <xonline.h>

/* a result of the online service and the string of the error dialog that shows it */
struct s_online_error_string
{
	dword result;
	dword string;
};
typedef char assert_online_error_string_size[(sizeof(s_online_error_string) == 8) ? 1 : -1];

/* the results that have a string of their own */
s_online_error_string g_online_error_string_table[40] =
{
	{ 0x80152100, 0x5e },
	{ 0x80152101, 0x5f },
	{ 0x80152102, 0x60 },
	{ 0x80152103, 0x61 },
	{ 0x80152104, 0x62 },
	{ 0x80152105, 0x63 },
	{ 0x80152106, 0x64 },
	{ 0x80152108, 0x65 },
	{ 0x80152109, 0x66 },
	{ 0x8015210a, 0x67 },
	{ 0x8015210b, 0x68 },
	{ 0x8015210c, 0x5d },
	{ 0x8015210d, 0x69 },
	{ 0x8015210e, 0x6a },
	{ 0x8015210f, 0x6b },
	{ 0x80152110, 0x6c },
	{ 0x80152111, 0x5c },
	{ 0x80152112, 0x6d },
	{ 0x80152002, 0x8f },
	{ 0x80152003, 0x90 },
	{ 0x80152004, 0x91 },
	{ 0x80152006, 0x92 },
	{ 0x80152007, 0x93 },
	{ 0x80152008, 0x94 },
	{ 0x80152009, 0xb6 },
	{ 0x8015200a, 0x95 },
	{ 0x80151000, 0x23 },
	{ 0x80151001, 0x23 },
	{ 0x80151002, 0x24 },
	{ 0x80151003, 0x25 },
	{ 0x80151004, 0x38 },
	{ 0x80151005, 0x26 },
	{ 0x80151006, 0x9a },
	{ 0x80151101, 0x9b },
	{ 0x001512f0, 0x28 },
	{ 0x80151200, 0x27 },
	{ 0x8015b004, 0x9e },
	{ 0x8015b005, 0x9f },
	{ 0x8015b006, 0xa0 },
	{ 0x80151300, 0x9b },
};

/* gets how much of a storage transfer is done, from 0 to 1; false when the task is gone or its progress
   cannot be read */
// @retail 0xb49a0
bool online_task_transfer_get_fraction_done(long task_index, real *progress)
{
	bool success = false;

	*progress = 0.0f;
	if (task_index != NONE)
	{
		s_record_pool *tasks = g_online_tasks;
		long absolute_index = task_index & 0xffff;
		if (absolute_index < tasks->high_water_index)
		{
			s_online_operation_record *task = (s_online_operation_record *)(tasks->data + tasks->size * absolute_index);
			if (task->salt != 0 && task->salt == (task_index >> 16))
			{
				dword hundredths;
				if (XOnlineStorageGetProgress((XONLINETASK_HANDLE)task->handle, &hundredths, NULL, NULL) >= 0)
				{
					*progress = (real)hundredths * 0.01f;
					success = true;
				}
			}
		}
	}

	return success;
}

/* gets the string of the error dialog for a result, 0x6f for one that the table does not list */
// @retail 0xb4a20
dword online_result_get_error_string(dword result)
{
	dword string = 0x6f;

	for (dword i = 0; i < 40; i++)
	{
		if (g_online_error_string_table[i].result == result)
		{
			string = g_online_error_string_table[i].string;
			break;
		}
	}

	return string;
}
