/* The transfers of files to and from online storage: a table of 32 pending messages and two queues of 16
   indices into it, one for sending and one for receiving. A message is one transfer. It belongs to a request
   (pending_message_requests.h), which is told the result. pending_messages.h declares both records and the
   two calls that queue a message. */

#ifndef PENDING_MESSAGE_QUEUE_H
#define PENDING_MESSAGE_QUEUE_H

/* Empties the table and both queues without telling the requests. */
void __fastcall pending_messages_reset(void);

/* Ends the message at index: closes its task, tells its request the result (an e_pending_message_result)
   and removes it from both queues. Does nothing for a free message. Gives a borrowed buffer back to the
   texture cache unless the request queued another message. */
void __stdcall pending_message_finish(long index, long result);

/* Ends the message whose task has finished and tells its request the result that corresponds to the
   storage status (an e_online_storage_status). The task must belong to a pending message. A download to
   memory succeeds only if it fits the buffer, is complete and passes validation. */
void __fastcall pending_message_transfer_finished(long status, long task_index);

/* Starts the next queued upload and the next queued download, one of each at a time.
   A start error ends the message. If a borrowed buffer cannot be allocated, even because the request
   still holds one, the message stays queued. Either failure stops that queue for this call. */
void __fastcall pending_messages_start_transfers(void);

#endif
