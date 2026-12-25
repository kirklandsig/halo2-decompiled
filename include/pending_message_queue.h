/* The transfers of files to and from online storage: a table of 32 pending messages and two queues of 16
   indices into it, one for sending and one for receiving. */

#ifndef PENDING_MESSAGE_QUEUE_H
#define PENDING_MESSAGE_QUEUE_H

/* Empties the table and both queues without telling the requests. */
void __fastcall pending_messages_reset(void);

/* Closes the task, reports the result to the request and removes the message from both queues. */
void __stdcall pending_message_finish(long index, long result);

/* Finds the message by task index. */
void __fastcall pending_message_transfer_finished(long status, long task_index);

/* Starts the next queued upload and the next queued download, one of each at a time. */
void __fastcall pending_messages_start_transfers(void);

#endif
