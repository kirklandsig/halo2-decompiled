/* ONLINE_TASKS.H: the online tasks (g_online_tasks) and the online account code
   that drives them (lane D) */

#ifndef ONLINE_TASKS_H
#define ONLINE_TASKS_H

#include "base_definitions.h"
#include "data_array.h"

/* a machine's network address */
struct s_online_address
{
	byte bytes[6];
};

/* one online task (0x14 bytes): flags bit 0 started, bit 1 running, bit 2
   finished, bit 5 failed */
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

/* the tasks */
extern s_record_pool *g_online_tasks;

/* retail inlines record_pool_lookup into the online code (record_pool.cpp is
   built /Ob1) */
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

/* a task by datum index, without the salt check */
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

/* the Live logon task (online_tasks.cpp) */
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
