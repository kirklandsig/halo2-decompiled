// @flags /O2 /arch:SSE /Gr
/* PENDING_MESSAGE_REQUESTS.CPP: the requests that send and receive messages through
   the pending messages */

#include "base_definitions.h"
#include "pending_messages.h"
#include "crc.h"
#include "physical_memory.h"
#include <xtl.h>
#include <d3d8.h>

bool online_task_transfer_get_fraction_done(long index, real *result);

// @retail 0x812a0
dword pending_message_payload_crc(const void *data, long size)
{
	dword crc = 0xffffffff;
	crc32_add_bytes(&crc, (const byte *)data + 4, size - 4);
	return crc;
}

struct s_pending_payload_header
{
	dword crc;
	dword version;
	dword size;
	dword unknown0c;
};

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

// @retail 0x81230
long pending_message_request_validate(s_pending_message_header *request, const s_pending_payload_header *payload, dword size)
{
	long result = 1;
	s_pending_definition *definition;
	if (size < sizeof(*payload))
	{
		result = 10;
		goto done;
	}
	if (payload->size != size)
	{
		result = 10;
		goto done;
	}
	if (payload->size != (dword)request->size && request->kind != 4)
	{
		result = 9;
		goto done;
	}
	if (payload->size > (dword)request->size && request->kind == 4)
	{
		result = 9;
		goto done;
	}
	definition = (s_pending_definition *)request->transfer_definition;
	if (payload->version < definition->version)
	{
		result = 11;
		goto done;
	}
	if (payload->version > definition->version)
	{
		result = 12;
		goto done;
	}
	if (pending_message_payload_crc(payload, size) != payload->crc)
		result = 8;
done:
	return result;
}

/* how far the request's transfer has got */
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

/* queues a request to receive a message */
// @retail 0x80f70
bool pending_message_request_receive(s_pending_message_header *header, long value10, s_pending_message_values values, long value06)
{
	bool result = false;
	if (header->state == 0)
	{
		header->controller_index = value10;
		header->values = values;
		header->retry_flags = (word)value06;
		if (header->kind != 0 && (header->flags & 2) && !(header->flags & 8))
		{
			result = true;
		}
		else
		{
			header->pending_index = pending_message_add_received(header, header->data, header->size);
			if (header->pending_index != NONE)
			{
				header->state = 1;
				if (header->kind != 4)
					header->flags &= ~2;
				result = true;
			}
		}
	}
	return result;
}

/* queues a request to send a message */
// @retail 0x80ff0
bool pending_message_request_send(s_pending_message_header *header, long value10, s_pending_message_values values, long value06)
{
	bool result = false;
	if (header->state == 0)
	{
		header->controller_index = value10;
		header->values = values;
		header->retry_flags = (word)value06;
		header->pending_index = pending_message_add(header->size, header, header->data);
		if (header->pending_index != NONE)
		{
			header->state = 2;
			result = true;
		}
	}
	return result;
}

long g_pending_message_retry_count;

static __forceinline void request_flags_set_to(word *arg_0, word arg_1, bool arg_2)
{
	if (arg_2)
		*arg_0 |= arg_1;
	else
		*arg_0 &= ~arg_1;
}

// Ends a request with its result, tells its owner, and queues it again if it failed.
// @retail 0x81050
void pending_message_request_finish(s_pending_message_header *header, long result)
{
	*(short *)&header->last_operation_and_result = header->state;
	bool completed = false;
	((short *)&header->last_operation_and_result)[1] = (short)result;
	header->state = 0;
	header->pending_index = NONE;
	dword old_flags = header->flags;
	if (result == 1)
	{
		completed = true;
		if (*(short *)&header->last_operation_and_result == 2)
			header->flags &= ~20;
		else if (*(short *)&header->last_operation_and_result == 1)
			header->flags = (header->flags & ~28) | 2;
	}
	else if (*(short *)&header->last_operation_and_result == 1 && result == 6)
		header->flags |= 4;
	else if (result == 7 && !(header->retry_flags & 1))
	{
		if (*(short *)&header->last_operation_and_result == 1)
			pending_message_request_receive(header, header->controller_index, header->values, header->retry_flags);
		else if (*(short *)&header->last_operation_and_result == 2)
			pending_message_request_send(header, header->controller_index, header->values, header->retry_flags);
	}
	s_pending_definition *definition = (s_pending_definition *)header->transfer_definition;
	if (definition)
	{
		short local_0 = *(short *)&header->last_operation_and_result;
		old_flags |= header->flags & 4;
		bool rejected = false;
		if (local_0 == 2)
		{
			if (definition->sent && !definition->sent(header))
				rejected = true;
		}
		else if (local_0 == 1)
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
	if (!(header->retry_flags & 2))
	{
		definition = (s_pending_definition *)header->transfer_definition;
		bool handled = false;
		if (definition && definition->retry)
		{
			handled = definition->retry(header);
			request_flags_set_to(&header->flags, 2, handled);
			request_flags_set_to(&header->flags, 8, handled);
		}
		if (!handled)
		{
			if (*(short *)&header->last_operation_and_result == 1)
			{
				g_pending_message_retry_count++;
				pending_message_request_receive(header, header->controller_index, header->values, header->retry_flags);
			}
			else if (*(short *)&header->last_operation_and_result == 2)
			{
				g_pending_message_retry_count++;
				pending_message_request_send(header, header->controller_index, header->values, header->retry_flags);
			}
			else
				g_pending_message_retry_count++;
		}
	}
}

void __stdcall pending_message_finish(long index, long result);
void texture_cache_take_back_block(long memory);

// Cancels the transfer of a request whose memory is being released, and forgets the memory.
// @retail 0x812d0
void __stdcall pending_message_request_release_memory(void *allocation, s_pending_message_header *header)
{
 if (header->kind && header->pending_index != NONE)
  pending_message_finish(header->pending_index, 13);
 if (header->data)
 {
  texture_cache_take_back_block((long)header->data);
  header->data = 0;
  header->size = 0;
 }
}

extern s_physical_object *g_texture_cache_physical_memory;
long __stdcall texture_cache_borrow_memory(long size, long user_data, long update, long release);
void texture_cache_update_frame(void);
double timing_ticks_to_seconds(__int64 ticks);

static inline __int64 pending_read_ticks(void)
{
 volatile __int64 value = 0;
 __asm rdtsc
}

#include "texture_cache_allocation_retry.h"

struct s_pending_message_storage : s_pending_message_header
{
};

// Allocates memory for all a request may receive, trying for up to a second.
// @retail 0x80e10
bool pending_message_request_allocate(s_pending_message_storage *request, void **output, long *size)
{
 long capacity = request->capacity;
 bool result = false;
 if ((dword)capacity >= 16 && !request->data)
 {
  void *allocation = (void *)texture_cache_borrow_with_timeout(capacity, (long)request, 0, (long)pending_message_request_release_memory, 90, 1.0f);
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
