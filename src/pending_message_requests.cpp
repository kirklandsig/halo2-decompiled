// @flags /O2 /arch:SSE /Gr
/* The requests for files in online storage: they queue a message to send or receive the file
   (pending_message_queue.cpp), check what arrived, tell the owner of the file, and try again after
   a failure. */

#include "base_definitions.h"
#include "pending_messages.h"
#include "crc.h"
#include "physical_memory.h"
#include <xtl.h>
#include <d3d8.h>
#include "pending_message_requests.h"
#include "online_task_results.h"
#include "pending_message_queue.h"
#include "texture_cache_bitmaps.h"
#include "xbox_texture_cache_update.h"
#include "timing_counters_and_fixups.h"

// Computes the checksum of a downloaded file: all of it but the first four bytes, which hold the checksum.
// @retail 0x812a0
dword pending_message_payload_crc(const void *data, long size)
{
	dword crc = 0xffffffff;
	crc32_add_bytes(&crc, (const byte *)data + sizeof(crc), size - sizeof(crc));
	return crc;
}

/* the start of a downloaded file; size counts the header too */
struct s_pending_payload_header
{
	dword crc;
	dword version;
	dword size;
	dword unknown0c;
};

/* the definition of a request's file, as read here. sent and received are called when a transfer has ended,
   also without success; they return false to refuse the result. retry is called after a failure and returns
   true when it has set default contents, so that no new try is needed. */
struct s_pending_definition
{
	dword unknown00;
	dword unknown04;
	dword version;
	dword unknown0c;
	bool (__stdcall *retry)(s_pending_message_header *header);
	bool (__stdcall *sent)(s_pending_message_header *header);
	bool (__stdcall *received)(s_pending_message_header *header);
};

// Checks a downloaded file against its header, the request and the version of the definition. Returns an
// e_pending_message_result. In a borrowed buffer the file may be smaller than the buffer.
// @retail 0x81230
long pending_message_request_validate(s_pending_message_header *request, const s_pending_payload_header *payload, dword size)
{
	long result = _pending_message_result_succeeded;
	s_pending_definition *definition;
	if (size < sizeof(*payload))
	{
		result = _pending_message_result_damaged_header;
		goto done;
	}
	if (payload->size != size)
	{
		result = _pending_message_result_damaged_header;
		goto done;
	}
	if (payload->size != (dword)request->size && request->kind != _pending_request_kind_borrowed_buffer)
	{
		result = _pending_message_result_wrong_size;
		goto done;
	}
	if (payload->size > (dword)request->size && request->kind == _pending_request_kind_borrowed_buffer)
	{
		result = _pending_message_result_wrong_size;
		goto done;
	}
	definition = (s_pending_definition *)request->transfer_definition;
	if (payload->version < definition->version)
	{
		result = _pending_message_result_older_version;
		goto done;
	}
	if (payload->version > definition->version)
	{
		result = _pending_message_result_newer_version;
		goto done;
	}
	if (pending_message_payload_crc(payload, size) != payload->crc)
		result = _pending_message_result_wrong_checksum;
done:
	return result;
}

/* Reports progress from 0 to 1, with 0 while the message waits in the queue. Returns false if the
   request has no pending message or the task cannot report progress. */
// @retail 0x80f30
bool pending_message_request_get_progress(s_pending_message_header *header, real *progress)
{
	bool result = false;
	long index = header->pending_index;
	if (index != NONE)
	{
		s_pending_message *message = &g_pending_messages[index];
		if (message->task_index != NONE)
			return online_task_transfer_get_fraction_done(message->task_index, progress);
		*progress = 0.0f;
		result = true;
	}
	return result;
}

/* Queues a download for a controller. A busy request returns false. Data that is there already, except default
   contents, gives success without a download. */
// @retail 0x80f70
bool pending_message_request_receive(s_pending_message_header *header, long controller_index, s_pending_message_values values, long retry_flags)
{
	bool result = false;
	if (header->state == _pending_request_state_idle)
	{
		header->controller_index = controller_index;
		header->values = values;
		header->retry_flags = (word)retry_flags;
		if (header->kind != _pending_request_kind_none && (header->flags & _pending_request_has_data_flag) &&
			!(header->flags & _pending_request_has_defaults_flag))
		{
			result = true;
		}
		else
		{
			header->pending_index = pending_message_add_received(header, header->data, header->size);
			if (header->pending_index != NONE)
			{
				header->state = _pending_request_state_receiving;
				if (header->kind != _pending_request_kind_borrowed_buffer)
					header->flags &= ~_pending_request_has_data_flag;
				result = true;
			}
		}
	}
	return result;
}

/* Queues a request to send its file; the parameters are those of pending_message_request_receive. Returns
   false when the request is busy. */
// @retail 0x80ff0
bool pending_message_request_send(s_pending_message_header *header, long controller_index, s_pending_message_values values, long retry_flags)
{
	bool result = false;
	if (header->state == _pending_request_state_idle)
	{
		header->controller_index = controller_index;
		header->values = values;
		header->retry_flags = (word)retry_flags;
		header->pending_index = pending_message_add(header->size, header, header->data);
		if (header->pending_index != NONE)
		{
			header->state = _pending_request_state_sending;
			result = true;
		}
	}
	return result;
}

// Counts attempts to retry after the callback stage, even if no message gets queued.
// Immediate retries for incomplete transfers do not increment this counter.
long g_pending_message_retry_count;

static __forceinline void request_flags_set_to(word *flags, word mask, bool is_set)
{
	if (is_set)
		*flags |= mask;
	else
		*flags &= ~mask;
}

// Records the result and notifies the owner. An incomplete transfer is tried again at once. After any other
// failure, or when the owner refuses the result, the owner may set default contents, or else the transfer is
// tried again. The retry flags can prevent both.
// @retail 0x81050
void pending_message_request_finish(s_pending_message_header *header, long result)
{
	*(short *)&header->last_operation_and_result = header->state;
	bool completed = false;
	((short *)&header->last_operation_and_result)[1] = (short)result;
	header->state = _pending_request_state_idle;
	header->pending_index = NONE;
	dword old_flags = header->flags;
	if (result == _pending_message_result_succeeded)
	{
		completed = true;
		if (*(short *)&header->last_operation_and_result == _pending_request_state_sending)
			header->flags &= ~(_pending_request_service_error_5_flag | _pending_request_unread_flag);
		else if (*(short *)&header->last_operation_and_result == _pending_request_state_receiving)
			header->flags = (header->flags & ~(_pending_request_service_error_5_flag | _pending_request_has_defaults_flag |
				_pending_request_unread_flag)) | _pending_request_has_data_flag;
	}
	else if (*(short *)&header->last_operation_and_result == _pending_request_state_receiving && result == _pending_message_result_service_error_5)
		header->flags |= _pending_request_service_error_5_flag;
	else if (result == _pending_message_result_incomplete && !(header->retry_flags & _pending_request_no_quick_retry_flag))
	{
		if (*(short *)&header->last_operation_and_result == _pending_request_state_receiving)
			pending_message_request_receive(header, header->controller_index, header->values, header->retry_flags);
		else if (*(short *)&header->last_operation_and_result == _pending_request_state_sending)
			pending_message_request_send(header, header->controller_index, header->values, header->retry_flags);
	}
	s_pending_definition *definition = (s_pending_definition *)header->transfer_definition;
	if (definition)
	{
		short operation = *(short *)&header->last_operation_and_result;
		old_flags |= header->flags & _pending_request_service_error_5_flag;
		bool rejected = false;
		if (operation == _pending_request_state_sending)
		{
			if (definition->sent && !definition->sent(header))
				rejected = true;
		}
		else if (operation == _pending_request_state_receiving)
		{
			if (definition->received && !definition->received(header))
				rejected = true;
		}
		if (rejected)
		{
			header->flags = old_flags;
			goto retry;
		}
	}
	if (completed)
		return;
retry:
	if (!(header->retry_flags & _pending_request_no_retry_flag))
	{
		definition = (s_pending_definition *)header->transfer_definition;
		bool handled = false;
		if (definition && definition->retry)
		{
			handled = definition->retry(header);
			request_flags_set_to(&header->flags, _pending_request_has_data_flag, handled);
			request_flags_set_to(&header->flags, _pending_request_has_defaults_flag, handled);
		}
		if (!handled)
		{
			if (*(short *)&header->last_operation_and_result == _pending_request_state_receiving)
			{
				g_pending_message_retry_count++;
				pending_message_request_receive(header, header->controller_index, header->values, header->retry_flags);
			}
			else if (*(short *)&header->last_operation_and_result == _pending_request_state_sending)
			{
				g_pending_message_retry_count++;
				pending_message_request_send(header, header->controller_index, header->values, header->retry_flags);
			}
			else
				g_pending_message_retry_count++;
		}
	}
}

// Called when the borrowed memory of a request is taken back: cancels its message and forgets the memory.
// @retail 0x812d0
void __stdcall pending_message_request_release_memory(void *allocation, s_pending_message_header *header)
{
	if (header->kind && header->pending_index != NONE)
		pending_message_finish(header->pending_index, _pending_message_result_canceled);
	if (header->data)
	{
		texture_cache_take_back_block((long)header->data);
		header->data = 0;
		header->size = 0;
	}
}

extern s_page_cache_allocator *g_texture_cache_physical_memory;

static inline __int64 pending_read_ticks(void)
{
	volatile __int64 value = 0;
	__asm rdtsc
}

#include "texture_cache_allocation_retry.h"

struct s_pending_message_storage : s_pending_message_header
{
};

enum { k_texture_cache_borrow_attempts = 90 };
#define k_texture_cache_borrow_timeout_seconds 1.0f

// Borrows capacity bytes from the texture cache. The first failures update the cache before later ones check
// the timeout, measured from the start. The request must have no
// buffer yet and must have room for the header.
// @retail 0x80e10
bool pending_message_request_allocate(s_pending_message_storage *request, void **output, long *size)
{
	long capacity = request->capacity;
	bool result = false;
	if ((dword)capacity >= sizeof(s_pending_payload_header) && !request->data)
	{
		void *allocation = (void *)texture_cache_borrow_with_timeout(capacity, (long)request, 0, (long)pending_message_request_release_memory,
			k_texture_cache_borrow_attempts, k_texture_cache_borrow_timeout_seconds);
		request->data = allocation;
		if (allocation)
		{
			request->size = request->capacity;
			result = true;
			if (output)
				*output = allocation;
			if (size)
				*size = request->capacity;
		}
	}
	return result;
}
