// @flags /O2 /arch:SSE /Gr
/* Handles requests to send and receive files in online storage. Requests queue a message
   (pending_message_queue.cpp), check what arrived, tell the file's owner and retry after a failure.
   The file's owner is the game code that supplies the callbacks in its s_online_file_definition.
   The owner parameter and field are something else: the Xbox Live ID of the player or clan whose file it is,
   all zeros for a shared game file.
   Some downloads borrow memory from the texture cache, which can reclaim it during a transfer.
   Start at pending_message_request_receive. Only the retries in this file call pending_message_request_send.
   pending_message_request_finish decides what follows a transfer. */

#include "base_definitions.h"
#include "pending_messages.h"
#include "crc.h"
#include "layout_checks.h"
#include "pending_message_requests.h"
#include "online_task_results.h"
#include "pending_message_queue.h"
#include "texture_cache_allocation_retry.h"

#define k_pending_crc_initial 0xffffffff

// Computes the checksum of a downloaded file: all of it but the first four bytes, which hold the checksum.
// @retail 0x812a0
dword pending_message_payload_crc(const void *payload, long size)
{
	dword crc = k_pending_crc_initial;
	crc32_add_bytes(&crc, (const byte *)payload + sizeof(crc), size - sizeof(crc));
	return crc;
}

// Checks a downloaded file of size bytes against its header, the request and the version of the definition. Returns
// an e_pending_message_result. In a borrowed buffer the file may be smaller than the buffer.
// @retail 0x81230
long pending_message_request_validate(s_pending_request *request, const s_online_file_header *payload, dword size)
{
	long result = _pending_message_result_succeeded;
	const s_online_file_definition *definition;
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
	definition = request->definition;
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

/* Writes how much of the request's transfer is done, from 0 to 1, and returns true if that is known. While the
   message waits for its task to start, that is 0. Returns false and writes 0 if the task cannot
   report progress. Returns false and leaves progress untouched if the request has no message. */
// @retail 0x80f30
bool pending_message_request_get_progress(s_pending_request *request, real *progress)
{
	bool result = false;
	long index = request->pending_index;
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

/* Queues a download of the request's file for the given controller and owner and returns true.
   A busy request returns false. An idle request skips the download and still returns true if it has a
   storage kind, _pending_request_has_data_flag is set and _pending_request_has_defaults_flag is clear.
   The data flag can outlast a borrowed buffer. A download needs room in both the message table and the
   receiving queue. */
// @retail 0x80f70
bool pending_message_request_receive(s_pending_request *request, long controller_index, s_online_file_owner owner, long retry_flags)
{
	bool result = false;
	if (request->state == _pending_request_state_idle)
	{
		request->controller_index = controller_index;
		request->owner = owner;
		request->retry_flags = (word)retry_flags;
		if (request->kind != _pending_request_kind_none && (request->flags & _pending_request_has_data_flag) &&
			!(request->flags & _pending_request_has_defaults_flag))
		{
			result = true;
		}
		else
		{
			request->pending_index = pending_message_add_received(request, request->data, request->size);
			if (request->pending_index != NONE)
			{
				request->state = _pending_request_state_receiving;
				if (request->kind != _pending_request_kind_borrowed_buffer)
					request->flags &= ~_pending_request_has_data_flag;
				result = true;
			}
		}
	}
	return result;
}

/* Queues an upload of the request's file for the given controller and owner and returns true. Returns false when
   busy. For a fixed buffer the upload replaces the first four bytes with the checksum. It needs room in both the
   message table and the sending queue. */
// @retail 0x80ff0
bool pending_message_request_send(s_pending_request *request, long controller_index, s_online_file_owner owner, long retry_flags)
{
	bool result = false;
	if (request->state == _pending_request_state_idle)
	{
		request->controller_index = controller_index;
		request->owner = owner;
		request->retry_flags = (word)retry_flags;
		request->pending_index = pending_message_add(request->size, request, request->data);
		if (request->pending_index != NONE)
		{
			request->state = _pending_request_state_sending;
			result = true;
		}
	}
	return result;
}

// Counts attempts to retry after the callback stage, even if no message gets queued.
// Immediate retries for incomplete transfers do not increment this counter.
long g_pending_message_retry_count;

/* Sets the bits of mask in flags, or clears them if is_set is false. */
static __forceinline void request_flags_set_to(word *flags, word mask, bool is_set)
{
	if (is_set)
		*flags |= mask;
	else
		*flags &= ~mask;
}

// Records the result of the transfer and calls the owner's callback for it, if there is one, even after a failure.
// An incomplete transfer can already be back in the queue when the callback runs. The owner can reject a
// successful transfer too. After a failure or a rejection the owner is asked for defaults, and the
// transfer is tried again if it supplies none, unless _pending_request_no_retry_flag forbids both.
// @retail 0x81050
void pending_message_request_finish(s_pending_request *request, long result)
{
	// Save the outcome and free the request for another transfer.
	request->last_operation = request->state;
	bool transfer_succeeded = false;
	request->last_result = (short)result;
	request->state = _pending_request_state_idle;
	request->pending_index = NONE;

	// Keep the old flags in case the owner rejects the new contents.
	dword old_flags = request->flags;
	if (result == _pending_message_result_succeeded)
	{
		transfer_succeeded = true;
		if (request->last_operation == _pending_request_state_sending)
			request->flags &= ~(_pending_request_service_error_5_flag | _pending_request_clear_on_success_flag);
		else if (request->last_operation == _pending_request_state_receiving)
			request->flags = (request->flags & ~(_pending_request_service_error_5_flag | _pending_request_has_defaults_flag |
				_pending_request_clear_on_success_flag)) | _pending_request_has_data_flag;
	}
	else if (request->last_operation == _pending_request_state_receiving && result == _pending_message_result_service_error_5)
		request->flags |= _pending_request_service_error_5_flag;
	else if (result == _pending_message_result_incomplete && !(request->retry_flags & _pending_request_no_quick_retry_flag))
	{
		if (request->last_operation == _pending_request_state_receiving)
			pending_message_request_receive(request, request->controller_index, request->owner, request->retry_flags);
		else if (request->last_operation == _pending_request_state_sending)
			pending_message_request_send(request, request->controller_index, request->owner, request->retry_flags);
	}
	// Notify the owner even after a failure. Preserve any new service error on rejection.
	const s_online_file_definition *definition = request->definition;
	if (definition)
	{
		short operation = request->last_operation;
		old_flags |= request->flags & _pending_request_service_error_5_flag;
		bool rejected = false;
		if (operation == _pending_request_state_sending)
		{
			if (definition->sent && !definition->sent(request))
				rejected = true;
		}
		else if (operation == _pending_request_state_receiving)
		{
			if (definition->received && !definition->received(request))
				rejected = true;
		}
		if (rejected)
		{
			request->flags = old_flags;
			goto retry;
		}
	}
	if (transfer_succeeded)
		return;

retry:
	// The two retry flags act independently. A quick retry can already have made the request busy,
	// in which case the send or receive below returns false without queuing a second message.
	if (!(request->retry_flags & _pending_request_no_retry_flag))
	{
		definition = request->definition;
		bool defaults_supplied = false;
		if (definition && definition->set_defaults)
		{
			defaults_supplied = definition->set_defaults(request);
			request_flags_set_to(&request->flags, _pending_request_has_data_flag, defaults_supplied);
			request_flags_set_to(&request->flags, _pending_request_has_defaults_flag, defaults_supplied);
		}
		if (!defaults_supplied)
		{
			if (request->last_operation == _pending_request_state_receiving)
			{
				g_pending_message_retry_count++;
				pending_message_request_receive(request, request->controller_index, request->owner, request->retry_flags);
			}
			else if (request->last_operation == _pending_request_state_sending)
			{
				g_pending_message_retry_count++;
				pending_message_request_send(request, request->controller_index, request->owner, request->retry_flags);
			}
			else
				g_pending_message_retry_count++;
		}
	}
}

// Returns the request's block to the texture cache when the cache reclaims the memory.
// If the request has a storage kind, it cancels any pending transfer first.
// Cancellation can queue a retry. allocation is not read, since the request holds the same address in data.
// @retail 0x812d0
void __stdcall pending_message_request_release_memory(void *allocation, s_pending_request *request)
{
	if (request->kind != _pending_request_kind_none && request->pending_index != NONE)
		pending_message_finish(request->pending_index, _pending_message_result_canceled);
	if (request->data)
	{
		texture_cache_take_back_block((long)request->data);
		request->data = 0;
		request->size = 0;
	}
}

// Borrows request->capacity bytes from the texture cache and returns whether that worked. The cache can
// reclaim them through the release callback above. A request that still has data gets no second block.
// @retail 0x80e10
bool pending_message_request_allocate(s_pending_request *request, void **output, long *size)
{
	long capacity = request->capacity;
	bool result = false;
	if ((dword)capacity >= sizeof(s_online_file_header) && !request->data)
	{
		void *allocation = (void *)texture_cache_borrow_with_timeout(capacity, (long)request, 0,
			(long)pending_message_request_release_memory, k_texture_cache_borrow_maximum_updates,
			k_texture_cache_borrow_timeout_seconds);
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
