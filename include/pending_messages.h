/* The requests for files in online storage (pending_message_requests.cpp) and the messages that are queued
   for them (pending_message_queue.cpp). */

#ifndef PENDING_MESSAGES_H
#define PENDING_MESSAGES_H

#include "base_definitions.h"

/* the online identity of the owner of the file, or zeros */
struct s_pending_message_values
{
	long value0;
	long value1;
	long value2;
};

/* A request to send or receive a file.
   transfer_definition: the address of the definition of the file.
   flags: bit 1 the data is there, bit 2 the last download ended with result 6, bit 3 the data is the default
   contents.
   retry_flags: bit 0 an incomplete transfer is not repeated at once, bit 1 a failure is not followed by a new
   try.
   kind: 1 and 2 use a buffer of fixed size, 3 a file on the disk, 4 memory that is borrowed for the download,
   capacity bytes at most.
   state: 0 idle, 1 receiving, 2 sending.
   last_operation_and_result: the low half is the state that ended last, the high half its result: 1 success,
   2 to 6 an error of the online task, 7 incomplete, 8 wrong checksum, 9 wrong size, 10 damaged header, 11
   older version, 12 newer version, 13 cancelled. */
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

/* a queued message; header is null in a free one, and task_index is NONE until the transfer starts */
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