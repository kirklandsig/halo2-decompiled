/* The online tasks: each stands for one request to the online service that runs in the background, and is
   known by its task index. Also the state of the logon, on which nearly all other tasks depend. */

#ifndef ONLINE_TASKS_H
#define ONLINE_TASKS_H

#include "base_definitions.h"
#include "data_array.h"

/* a machine's network address */
struct s_online_address
{
	byte bytes[6];
};

/* Bits 0, 1, 2 and 5 mark a started task, available results (connected for logon), completion and failure.
   On completion, bit 3 becomes bit 4 so the next update closes the task.
   Logon tasks store their status in result for online_task_get_logon_status. */
struct s_online_operation_record
{
	short salt;
	union
	{
		word flags;
		struct
		{
			word started : 1;
			word running : 1;
			word finished : 1;
			word unknown3 : 2;
			word failed : 1;
		} flag_bits;
	};
	long type;
	long controller_index;
	void *handle;
	long result;
};

extern s_record_pool *g_online_tasks;

/* Returns null for a missing task or a reused slot. online_task_from_index calls this lookup. */
static inline s_online_operation_record *online_task_try_get(long task_index)
{
	s_online_operation_record *result = 0;

	if (task_index != NONE)
	{
		s_record_pool *data = g_online_tasks;
		long index = task_index & 0xffff;

		if (index < data->high_water_index)
		{
			byte *datum = data->data + data->size * index;
			short salt = *(short *)datum;

			if (salt != 0 && salt == (task_index >> 16))
			{
				result = (s_online_operation_record *)datum;
			}
		}
	}

	return result;
}

/* gets a task by its index without testing that it is still the same task */
static inline s_online_operation_record *online_task_get_unchecked(long task_index)
{
	return (s_online_operation_record *)g_online_tasks->data + (task_index & 0xffff);
}

void online_tasks_initialize(void);
long online_task_poll(long task_index);
inline long online_task_new(void);
long online_task_get_type(long task_index);
long online_task_find(long type, long controller_index);
long online_task_exists(long type, long controller_index);
s_online_operation_record *online_task_from_index(long task_index);
void online_task_close(long task_index);
long online_task_new_if_logged_on(void);
void online_task_restart(long task_index);
long online_task_get_title(long task_index);
long online_task_get_description(long task_index);
void online_check_development_address(void);

/* the task of the logon to the online service, or NONE */
extern long g_online_logon_task_index;
long online_task_get_logon_status(long task_index);

static inline bool online_logon_connected(void)
{
	bool connected = false;
	if (g_online_logon_task_index != NONE)
	{
		switch (online_task_get_logon_status(g_online_logon_task_index))
		{
		case 1:
			connected = true;
			break;
		}
	}
	return connected;
}

#endif
