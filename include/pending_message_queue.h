/* The transfers of files to and from online storage: a table of 32 pending messages and two queues of 16
   indices into it, one for sending and one for receiving. */

#ifndef PENDING_MESSAGE_QUEUE_H
#define PENDING_MESSAGE_QUEUE_H

/* Empties the table and both queues without telling the requests. */
void __fastcall pending_messages_reset(void);

/* For an occupied message slot, closes its task, reports the result and removes it from both
   queues. A request that queued another message keeps its borrowed buffer. */
void __stdcall pending_message_finish(long index, long result);

/* The task must belong to a pending message. Converts its online storage status to a request
   result. A download to memory must fit the buffer, be complete and pass validation. */
void __fastcall pending_message_transfer_finished(long status, long task_index);

/* Starts the next queued upload and the next queued download, one of each at a time.
   A start error ends the message. If a borrowed buffer cannot be allocated, even because the request
   still holds one, the message stays queued. Either failure stops that queue for this call. */
void __fastcall pending_messages_start_transfers(void);

#endif
