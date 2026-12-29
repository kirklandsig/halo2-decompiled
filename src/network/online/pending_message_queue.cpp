// @flags /O2 /Ob1 /arch:SSE /Gr
/* The transfers of files to and from online storage: a table of 32 pending messages and two queues of 16
   indices into it, one for sending and one for receiving. Each message belongs to a request
   (pending_message_requests.cpp), which is told the result.
   Start at pending_messages_start_transfers, at the end, which gives queued messages their online tasks.
   pending_message_transfer_finished checks how a task ended and passes the result to the request. */

#include "base_definitions.h"
#include <string.h>
#include "crc.h"
#include "layout_checks.h"
#include "pending_messages.h"
#include "online_tasks.h"
#include "pending_message_queue.h"
#include "pending_message_requests.h"
#include "texture_cache_bitmaps.h"
#include "online_storage.h"

/* Starts a checksum with all bits set, as in pending_message_payload_crc.
   A copy of crc32_begin stands here because the original inlines it. */
static inline void crc_new_inlined(dword *crc_reference)
{
	*crc_reference = 0xffffffff;
}

enum e_pending_queue
{
	_pending_queue_sending,
	_pending_queue_receiving,

	k_pending_queue_count,
	k_pending_queue_length = 16
};

/* the indices of the queued messages, NONE where empty */
long g_pending_message_queues[k_pending_queue_count][k_pending_queue_length] = {};
s_pending_message g_pending_messages[k_maximum_pending_messages] = {};

// Finds a free message in the table, or NONE.
// @retail 0x8e1e0
long pending_message_find_free(void)
{
	long index = NONE;
	long i = 0;

	do
	{
		if (i >= k_maximum_pending_messages)
			break;
		index = !g_pending_messages[i].request ? i : index;
		i++;
	} while (index == NONE);
	return index;
}

/* Marks a message in the table as free. */
static __forceinline void pending_message_clear(long message_index)
{
	s_pending_message *message = g_pending_messages + message_index;
	message->request = 0;
	message->task_index = NONE;
	message->size = 0;
	message->data = 0;
}

// Empties the table and both queues without telling the requests.
// @retail 0x8e210
void pending_messages_reset(void)
{
	memset(g_pending_message_queues, NONE, sizeof(g_pending_message_queues));
	long i = 0;
	do
	{
		pending_message_clear(i);
		i++;
	} while (i < k_maximum_pending_messages);
}

// Queues an upload and returns its index. For a request with a fixed buffer the checksum covers the entire buffer
// with the first four bytes set to 0xff. The checksum then replaces those bytes. The check of a download,
// pending_message_payload_crc, leaves those bytes out and so gives another value for the same file.
// The caller must leave room in both the table and the queue.
// @retail 0x8e500
long pending_message_add(long size, s_pending_request *request, void *data)
{
	long index = pending_message_find_free();
	long slot = NONE;

	long i = 0;
	do
	{
		if (i >= k_pending_queue_length)
			break;
		slot = g_pending_message_queues[_pending_queue_sending][i] == NONE ? i : slot;
		i++;
	} while (slot == NONE);
	if (request->kind == _pending_request_kind_buffer || request->kind == _pending_request_kind_buffer_2)
	{
		crc_new_inlined(&((s_online_file_header *)data)->crc);
		crc32_add_bytes(&((s_online_file_header *)data)->crc, data, size);
	}
	// As in the original, a full table or queue leaves NONE as a write index.
	g_pending_messages[index].size = size;
	g_pending_messages[index].data = data;
	g_pending_messages[index].request = request;
	g_pending_messages[index].task_index = NONE;
	g_pending_message_queues[_pending_queue_sending][slot] = index;
	return index;
}

// Queues a download and returns its message index. The caller must leave room in both the table and the receiving
// queue. The size is read through a volatile pointer to match the original's code.
// @retail 0x8e580
long pending_message_add_received(s_pending_request *request, void *data, long size)
{
	long index = pending_message_find_free();
	long slot = NONE;

	long i = 0;
	do
	{
		if (i >= k_pending_queue_length)
			break;
		slot = g_pending_message_queues[_pending_queue_receiving][i] == NONE ? i : slot;
		i++;
	} while (slot == NONE);
	// As in the original, a full table or queue leaves NONE as a write index.
	g_pending_messages[index].task_index = NONE;
	long message_size = *(long volatile *)&size;
	g_pending_messages[index].request = request;
	g_pending_messages[index].size = message_size;
	g_pending_messages[index].data = data;
	g_pending_message_queues[_pending_queue_receiving][slot] = index;
	return index;
}

/* The original indexes the table in longs. Each field used here occupies one long. */
#define PENDING_MESSAGE_FIELD(offset, type, field) \
	(((type *)g_pending_messages)[(offset) + (long)(offsetof(s_pending_message, field) / sizeof(long))])

/* Returns the request's borrowed block to the texture cache. The caller has already checked
   that the request has no pending message, so the cancellation below is normally skipped.
   offset counts longs from the start of the table, five per message. The pragma matches the
   original's code. */
#pragma optimize("g", off)
PRIVATE __forceinline void pending_message_free_payload(long offset)
{
	s_pending_request *request = PENDING_MESSAGE_FIELD(offset, s_pending_request *, request);
	if (request->kind && request->pending_index != NONE)
		pending_message_finish(request->pending_index, _pending_message_result_canceled);
	request = PENDING_MESSAGE_FIELD(offset, s_pending_request *, request);
	void *allocation = request->data;
	if (allocation)
	{
		texture_cache_take_back_block((long)allocation);
		request->data = 0;
		request->size = 0;
	}
}
#pragma optimize("", on)

// Closes the task, reports the result to the request and removes the message from both queues.
// Gives borrowed memory back unless the request has another pending message.
// In each five-long entry the first four slots are request, task index, size and data.
// Reading the table as an array of longs matches the original's code.
// @retail 0x8e0f0
void __stdcall pending_message_finish(long index, long result)
{
	long offset = index * (long)(sizeof(s_pending_message) / sizeof(long));
	if (PENDING_MESSAGE_FIELD(offset, s_pending_request *, request))
	{
		if (PENDING_MESSAGE_FIELD(offset, long, task_index) != NONE)
			online_task_close(PENDING_MESSAGE_FIELD(offset, long, task_index));
		pending_message_request_finish(PENDING_MESSAGE_FIELD(offset, s_pending_request *, request), result);
		s_pending_request *request = PENDING_MESSAGE_FIELD(offset, s_pending_request *, request);
		if (request->kind == _pending_request_kind_borrowed_buffer)
		{
			long requeued_index = request->pending_index;
			if (requeued_index == NONE)
				pending_message_free_payload(offset);
		}
		PENDING_MESSAGE_FIELD(offset, s_pending_request *, request) = 0;
		PENDING_MESSAGE_FIELD(offset, long, task_index) = NONE;
		PENDING_MESSAGE_FIELD(offset, long, size) = 0;
		PENDING_MESSAGE_FIELD(offset, void *, data) = 0;

		// Close the gap in each queue without changing the order of the remaining messages.
		for (long row = 0; row < k_pending_queue_count; row++)
		{
			long *queue = g_pending_message_queues[row];
			long slot = 0;
			do
			{
				if (queue[slot] == index)
					queue[slot] = NONE;
				if (slot > 0 && queue[slot - 1] == NONE)
				{
					queue[slot - 1] = queue[slot];
					queue[slot] = NONE;
				}
				slot++;
			} while (slot < k_pending_queue_length);
		}
	}
}

#undef PENDING_MESSAGE_FIELD

// Finds the pending message by task index and finishes it with the result for the storage status.
// The task must belong to a pending message. A download to memory must also fit the buffer,
// be complete and pass pending_message_request_validate.
// @retail 0x8e5e0
void pending_message_transfer_finished(long status, long task_index)
{
	long index = NONE;
	for (long i = 0; i < k_maximum_pending_messages; i++)
	{
		if (g_pending_messages[i].request && g_pending_messages[i].task_index == task_index)
		{
			index = i;
			break;
		}
	}
	// As in the original, an unmatched task reads the entry before the table.
	s_pending_message *message = &g_pending_messages[index];
	long type = online_task_get_unchecked(message->task_index)->type;
	dword total_size = 0;
	dword transferred = 0;
	if (!status && type == _online_task_type_storage_download_to_memory)
		status = online_storage_get_download_sizes(task_index, &total_size, &transferred);
	long result;
	switch (status)
	{
	case _online_storage_done:
		result = _pending_message_result_succeeded;
		break;
	case _online_storage_failed:
		result = _pending_message_result_failed;
		break;
	case _online_storage_service_error_2:
		result = _pending_message_result_service_error_2;
		break;
	case _online_storage_service_error_3:
		result = _pending_message_result_service_error_3;
		break;
	case _online_storage_service_error_4:
		result = _pending_message_result_service_error_4;
		break;
	case _online_storage_service_error_5:
		result = _pending_message_result_service_error_5;
		break;
	case _online_storage_incomplete:
		result = _pending_message_result_incomplete;
		break;
	default:
		result = _pending_message_result_failed;
		break;
	}
	if (result == _pending_message_result_succeeded && type == _online_task_type_storage_download_to_memory)
	{
		if (total_size > (dword)message->size)
			result = _pending_message_result_wrong_size;
		else if (total_size != transferred)
			result = _pending_message_result_incomplete;
		else
			result = pending_message_request_validate(message->request,
				(const s_online_file_header *)message->data, transferred);
	}
	pending_message_finish(index, result);
}

#include <xtl.h>
#include <xonline.h>

/* how many transfers of each queue may run at once */
const long g_pending_messages_transfer_limit_table[k_pending_queue_count] = { 1, 1 };

// Starts the next queued upload and the next queued download, one of each at a time. A storage error ends
// the message. If no memory can be borrowed, the message stays queued. In either case the
// queue waits for the next call.
// @retail 0x8e240
void pending_messages_start_transfers(void)
{
	for (long queue = 0; queue < k_pending_queue_count; queue++)
	{
		// Uploads and downloads have separate limits on simultaneous transfers.
		long *indices = g_pending_message_queues[queue];
		long maximum = g_pending_messages_transfer_limit_table[queue];
		long active = 0;
		for (long i = 0; i < k_pending_queue_length; i++)
			if (indices[i] != NONE && g_pending_messages[indices[i]].task_index != NONE)
				active++;
		long slot = 0;
		bool failed = false;
		for (; slot < k_pending_queue_length && active < maximum && !failed; slot++)
		{
			long index = indices[slot];
			if (index != NONE)
			{
				s_pending_message *message = &g_pending_messages[index];
				if (message->task_index == NONE)
				{
					s_pending_request *request = message->request;
					const s_online_file_definition *definition = request->definition;
					long controller = request->controller_index;
					// The storage service reads the owner ID and flags together as an XUID.
					XUID owner = *(const XUID *)&request->owner;
					long owner_kind = definition->owner_kind;
					const wchar_t *file_name = definition->file_name;
					long task = NONE;
					long status = 0;
					// Each transfer uses either a file or a memory buffer.
					switch (queue)
					{
					case _pending_queue_sending:
					{
						const s_online_file_definition *current_definition = message->request->definition;
						if (request->kind == _pending_request_kind_file)
							status = online_storage_upload_from_file(controller, owner_kind, owner, file_name, current_definition->directory, &task);
						else
							status = online_storage_upload_from_memory(owner_kind, controller, owner, file_name, (byte *)message->data, message->size, &task);
					}
						break;
					case _pending_queue_receiving:
					{
						const s_online_file_definition *current_definition = message->request->definition;
						if (request->kind == _pending_request_kind_file)
							status = online_storage_download_to_file(owner_kind, controller, owner, file_name, current_definition->directory, &task);
						else
						{
							// A download keeps its place if no memory is available.
							if (request->kind == _pending_request_kind_borrowed_buffer && !pending_message_request_allocate(request, &message->data, &message->size))
							{
								failed = true;
								continue;
							}
							status = online_storage_download_to_memory(owner_kind, controller, owner, file_name, (byte *)message->data, message->size, &task);
						}
					}
						break;
					}
					if (!status)
					{
						active++;
						message->task_index = task;
					}
					else
					{
						// The message keeps the specific error when the service supplies one.
						long result;
						switch (status)
						{
						case _online_storage_service_error_2:
							result = _pending_message_result_service_error_2;
							break;
						case _online_storage_service_error_3:
							result = _pending_message_result_service_error_3;
							break;
						case _online_storage_service_error_4:
							result = _pending_message_result_service_error_4;
							break;
						case _online_storage_service_error_5:
							result = _pending_message_result_service_error_5;
							break;
						default:
							result = _pending_message_result_failed;
							break;
						}
						pending_message_finish(index, result);
						// The next message, if any, moves into this slot. Stepping back has no effect
						// because failed stops the loop.
						if (slot < k_pending_queue_length - 1)
							slot--;
						failed = true;
					}
				}
			}
		}
	}
}
