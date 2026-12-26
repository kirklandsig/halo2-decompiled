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

/* Where the file of a request is kept (s_pending_message_header::kind). */
enum e_pending_request_kind
{
	_pending_request_kind_none,
	_pending_request_kind_buffer,          /* a fixed buffer */
	_pending_request_kind_buffer_2,        /* treated like the kind before it */
	_pending_request_kind_file,            /* on the hard disk */
	_pending_request_kind_borrowed_buffer  /* capacity bytes from the texture cache, for as long as needed */
};

/* What a request does (s_pending_message_header::state). */
enum e_pending_request_state
{
	_pending_request_state_idle,
	_pending_request_state_receiving,
	_pending_request_state_sending
};

enum e_pending_request_flag
{
	_pending_request_has_data_flag = 0x2,
	_pending_request_service_error_5_flag = 0x4,  /* a download ended so. Only an accepted success clears it. */
	_pending_request_has_defaults_flag = 0x8,     /* the data is not the file but default contents */
	_pending_request_unread_flag = 0x10           /* a success clears it, and nothing sets it */
};

enum e_pending_request_retry_flag
{
	_pending_request_no_quick_retry_flag = 0x1,   /* an incomplete transfer is not tried again at once */
	_pending_request_no_retry_flag = 0x2          /* no default contents and no new try after a failure */
};

/* How a transfer ended. The errors of the service come in groups, of which pending_message_request_finish
   singles out the last. */
enum e_pending_message_result
{
	_pending_message_result_succeeded = 1,
	_pending_message_result_failed,
	_pending_message_result_service_error_2,
	_pending_message_result_service_error_3,
	_pending_message_result_service_error_4,
	_pending_message_result_service_error_5,
	_pending_message_result_incomplete,
	_pending_message_result_wrong_checksum,
	_pending_message_result_wrong_size,
	_pending_message_result_damaged_header,
	_pending_message_result_older_version,
	_pending_message_result_newer_version,
	_pending_message_result_canceled
};

/* A request sends or receives a file described by the definition at transfer_definition. The low half of
   last_operation_and_result stores the last operation, an e_pending_request_state, and the high half its
   e_pending_message_result. */
struct s_pending_message_header
{
	dword transfer_definition;
	word flags;                            /* e_pending_request_flag */
	word retry_flags;                      /* e_pending_request_retry_flag */
	short kind;                            /* an e_pending_request_kind */
	short state;                           /* an e_pending_request_state */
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

enum { k_maximum_pending_messages = 32 };

extern s_pending_message g_pending_messages[k_maximum_pending_messages];

long pending_message_add(long size, s_pending_message_header *header, void *data);
long pending_message_add_received(s_pending_message_header *header, void *data, long size);

#endif