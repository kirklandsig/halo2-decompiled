// @flags /O2 /Ob1 /arch:SSE /Gr
/* The transfers of files to and from online storage: a table of 32 pending messages and two queues of 16
   indices into it, one for sending and one for receiving. Each message belongs to a request
   (pending_message_requests.cpp), which is told the result. */

#include "base_definitions.h"
#include <string.h>
#include "crc.h"
#include "pending_messages.h"
#include "online_tasks.h"

/* the same as crc32_begin, which the original has inline here */
static inline void crc_new_inlined(dword *crc_reference)
{
	*crc_reference = 0xffffffff;
}

/* the indices of the queued messages, NONE where empty: queue 0 is for sending, queue 1 for receiving */
long g_pending_message_queues[2][16] = {};
s_pending_message g_pending_messages[32] = {};

// Finds a free message in the table, or NONE.
// @retail 0x8e1e0
long pending_message_find_free(void)
{
	long index = NONE;
	long i = 0;

	do
	{
		if (i >= 32)
			break;
		index = !g_pending_messages[i].header ? i : index;
		i++;
	} while (index == NONE);
	return index;
}

static __forceinline void pending_message_clear(long message_index)
{
 s_pending_message *message = g_pending_messages + message_index;
 message->header = 0;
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
	} while (i < 32);
}

// Queues a message to be sent and returns its index. For requests of kinds 1 and 2 the first four bytes of
// the data become a checksum of the whole data, these bytes included. There is no check for a full queue.
// @retail 0x8e500
long pending_message_add(long size, s_pending_message_header *header, void *data)
{
	long index = pending_message_find_free();
	long slot = NONE;

	long i = 0;
	do
	{
		if (i >= 16)
			break;
		slot = g_pending_message_queues[0][i] == NONE ? i : slot;
		i++;
	} while (slot == NONE);
	if (header->kind == 1 || header->kind == 2)
	{
		crc_new_inlined((dword *)data);
		crc32_add_bytes((dword *)data, data, size);
	}
	g_pending_messages[index].size = size;
	g_pending_messages[index].data = data;
	g_pending_messages[index].header = header;
	g_pending_messages[index].task_index = NONE;
	g_pending_message_queues[0][slot] = index;
	return index;
}

// Queues a message to be received and returns its index. There is no check for a full queue. The size is read
// through a volatile pointer to match the original's code.
// @retail 0x8e580
long pending_message_add_received(s_pending_message_header *header, void *data, long size)
{
	long index = pending_message_find_free();
	long slot = NONE;

	long i = 0;
	do
	{
		if (i >= 16)
			break;
		slot = g_pending_message_queues[1][i] == NONE ? i : slot;
		i++;
	} while (slot == NONE);
	g_pending_messages[index].task_index = NONE;
	long message_size = *(long volatile *)&size;
	g_pending_messages[index].header = header;
	g_pending_messages[index].size = message_size;
	g_pending_messages[index].data = data;
	g_pending_message_queues[1][slot] = index;
	return index;
}

void online_task_close(long task_index);
void pending_message_request_finish(s_pending_message_header *header, long result);
void texture_cache_take_back_block(long memory);
void __stdcall pending_message_request_release_memory(void *allocation, s_pending_message_header *header);

void __stdcall pending_message_finish(long index, long result);

/* cancels a message that is still queued for the request, and gives back the memory that the request
   borrowed. offset counts longs from the start of the table (5 for each message). The pragma matches the
   original's code. */
#pragma optimize("g", off)
PRIVATE __forceinline void pending_message_free_payload(long offset)
{
 s_pending_message_header *header = ((s_pending_message_header **)g_pending_messages)[offset];
 if (header->kind && header->pending_index != NONE)
  pending_message_finish(header->pending_index, 13);
 header = ((s_pending_message_header **)g_pending_messages)[offset];
 void *allocation = header->data;
 if (allocation)
 {
  texture_cache_take_back_block((long)allocation);
  header->data = 0;
  header->size = 0;
 }
}
#pragma optimize("", on)

// Ends a pending message with a result (the numbers stand at s_pending_message_header): closes its task,
// tells its request and takes it off the queues, where the messages behind it move up. A request of kind 4
// also gives back its memory, unless it was queued again. The table is read as an array of longs to match the
// original's code.
// @retail 0x8e0f0
void __stdcall pending_message_finish(long index, long result)
{
 long offset = index * 5;
 if (((s_pending_message_header **)g_pending_messages)[offset])
 {
  if (((long *)g_pending_messages)[offset + 1] != NONE)
   online_task_close(((long *)g_pending_messages)[offset + 1]);
  pending_message_request_finish(((s_pending_message_header **)g_pending_messages)[offset], result);
  s_pending_message_header *header = ((s_pending_message_header **)g_pending_messages)[offset];
  if (header->kind == 4)
  {
   long requeued_index = header->pending_index;
   if (requeued_index == NONE)
    pending_message_free_payload(offset);
  }
  ((s_pending_message_header **)g_pending_messages)[offset] = 0;
  ((long *)g_pending_messages)[offset + 1] = NONE;
  ((long *)g_pending_messages)[offset + 2] = 0;
  ((void **)g_pending_messages)[offset + 3] = 0;
  for (long row = 0; row < 2; row++)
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
   } while (slot < 16);
  }
 }
}

struct s_pending_payload_header;
long pending_message_request_validate(s_pending_message_header *request, const s_pending_payload_header *payload, dword size);
long online_storage_get_download_sizes(long task_index, dword *size, dword *transferred);

// Ends the message of a finished online task. status is 0 for success or an error from 1 to 6. A download to
// memory (task type 0x2a) must also fit the buffer, be complete and pass pending_message_request_validate.
// @retail 0x8e5e0
void pending_message_transfer_finished(long status, long task_index)
{
 long index = NONE;
 for (long i = 0; i < 32; i++)
 {
  if (g_pending_messages[i].header && g_pending_messages[i].task_index == task_index)
  {
   index = i;
   break;
  }
 }
 s_pending_message *message = &g_pending_messages[index];
 long type = online_task_get_unchecked(message->task_index)->type;
 dword size = 0;
 dword transferred = 0;
 if (!status && type == 0x2a)
  status = online_storage_get_download_sizes(task_index, &size, &transferred);
 long result;
 switch (status)
 {
 case 0: result = 1; break;
 case 1: result = 2; break;
 case 2: result = 3; break;
 case 3: result = 4; break;
 case 4: result = 5; break;
 case 5: result = 6; break;
 case 6: result = 7; break;
 default: result = 2; break;
 }
 if (result == 1 && type == 0x2a)
 {
  if (size > (dword)message->size)
   result = 9;
  else if (size != transferred)
   result = 7;
  else
   result = pending_message_request_validate(message->header,
    (const s_pending_payload_header *)message->data, transferred);
 }
 pending_message_finish(index, result);
}

#include <xtl.h>
#include <xonline.h>

struct s_pending_message_storage;
bool pending_message_request_allocate(s_pending_message_storage *request, void **output, long *size);
long online_storage_download_to_file(long kind, long controller, XUID owner, const wchar_t *filename, const char *directory, long *task_out);
long online_storage_download_to_memory(long kind, long controller, XUID owner, const wchar_t *filename, byte *buffer, dword size, long *task_out);
long online_storage_upload_from_file(long controller, long kind, XUID owner, const wchar_t *filename, const char *directory, long *task_out);
long online_storage_upload_from_memory(long kind, long controller, XUID owner, const wchar_t *filename, byte *buffer, dword size, long *task_out);

/* the file of a request: kind says whose file it is (online_storage_build_server_path), and directory is
   where a request of kind 3 keeps it */
struct s_pending_transfer_definition
{
 long kind;
 const wchar_t *filename;
 dword version;
 const char *directory;
};

/* how many transfers of each queue may run at once */
const long g_pending_messages_transfer_limit_table[2] = { 1, 1 };

// Starts the next queued upload and the next queued download, one of each at a time. A message whose transfer
// does not start ends with an error. After that, or when there is no memory for a request of kind 4, the
// queue waits for the next call.
// @retail 0x8e240
void pending_messages_start_transfers(void)
{
 for (long queue = 0; queue < 2; queue++)
 {
  long *indices = g_pending_message_queues[queue];
  long maximum = g_pending_messages_transfer_limit_table[queue];
  long active = 0;
  for (long i = 0; i < 16; i++)
   if (indices[i] != NONE && g_pending_messages[indices[i]].task_index != NONE)
    active++;
  long slot = 0;
  bool failed = false;
  for (; slot < 16 && active < maximum && !failed; slot++)
  {
   long index = indices[slot];
   if (index != NONE)
   {
    s_pending_message *message = &g_pending_messages[index];
    if (message->task_index == NONE)
    {
     s_pending_message_header *header = message->header;
     s_pending_transfer_definition *definition = (s_pending_transfer_definition *)header->transfer_definition;
     long controller = header->controller_index;
     XUID owner = *(const XUID *)&header->values;
     long kind = definition->kind;
     const wchar_t *filename = definition->filename;
     long task = NONE;
     long status = 0;
     switch (queue)
     {
     case 0:
      {
      s_pending_transfer_definition *current_definition =
       (s_pending_transfer_definition *)message->header->transfer_definition;
      if (header->kind == 3)
       status = online_storage_upload_from_file(controller, kind, owner, filename, current_definition->directory, &task);
      else
       status = online_storage_upload_from_memory(kind, controller, owner, filename, (byte *)message->data, message->size, &task);
      }
      break;
     case 1:
      {
      s_pending_transfer_definition *current_definition =
       (s_pending_transfer_definition *)message->header->transfer_definition;
      if (header->kind == 3)
       status = online_storage_download_to_file(kind, controller, owner, filename, current_definition->directory, &task);
      else
      {
       if (header->kind == 4 && !pending_message_request_allocate((s_pending_message_storage *)header, &message->data, &message->size))
       {
        failed = true;
        continue;
       }
       status = online_storage_download_to_memory(kind, controller, owner, filename, (byte *)message->data, message->size, &task);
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
      long result;
      switch (status)
      {
      case 2: result = 3; break;
      case 3: result = 4; break;
      case 4: result = 5; break;
      case 5: result = 6; break;
      default: result = 2; break;
      }
      pending_message_finish(index, result);
      if (slot < 15)
       slot--;
      failed = true;
     }
    }
   }
  }
 }
}
