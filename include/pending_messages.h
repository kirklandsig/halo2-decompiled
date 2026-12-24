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

/* A request sends or receives a file described by the definition at transfer_definition.
   In flags, bit 1 marks available data and bit 3 marks default contents. Download result 6 sets bit 2,
   which survives other failures and clears on an accepted success.
   In retry_flags, bit 0 suppresses the immediate retry of an incomplete transfer. Bit 1 skips the
   fallback callback and retry after failure or rejection.
   Kinds 1 and 2 use a fixed buffer, kind 3 a disk file and kind 4 a borrowed buffer of capacity bytes.
   State 0 is idle, 1 is receiving and 2 is sending. The low half of last_operation_and_result stores
   the last operation and the high half stores its result. Result 1 means success, 2 to 6 indicate task
   errors, 7 an incomplete transfer, 8 a bad checksum, 9 a size mismatch and 10 a damaged header.
   Results 11 and 12 indicate an older or newer version respectively, and 13 means cancellation. */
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