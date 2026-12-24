/* PENDING_MESSAGES.H: the pending messages (pending_message_queue.cpp) and the
   requests that queue them (pending_message_requests.cpp) */

#ifndef PENDING_MESSAGES_H
#define PENDING_MESSAGES_H

#include "base_definitions.h"

/* three values a request carries with it */
struct s_pending_message_values
{
	long value0;
	long value1;
	long value2;
};

/* a request to send or receive a message */
struct s_pending_message_header
{
	dword transfer_definition;
	word flags;
	word retry_flags;
	short kind;
	short state;
	long last_operation_and_result;
	long controller_index;
	s_pending_message_values values;
	long pending_index;
	void *data;
	long size;
	long capacity;
};

struct s_pending_message
{
	s_pending_message_header *header;
	long task_index;
	long size;
	void *data;
	long unknown10;
};

extern s_pending_message g_pending_messages[32];

long pending_message_add(long size, s_pending_message_header *header, void *data);
long pending_message_add_received(s_pending_message_header *header, void *data, long size);

#endif