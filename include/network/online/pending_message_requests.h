/* Requests for files in online storage. The message queue tracks each transfer and tells the request how it
   ended. pending_message_request_finish then calls the file's owner, the game code that supplies the callbacks
   in its s_online_file_definition (pending_messages.h). The owner parameter is something else: the Xbox Live ID
   of the player or clan whose file it is, all zeros for a shared game file.
   Some downloads borrow space from the texture cache. Start at pending_message_request_receive. */

#ifndef PENDING_MESSAGE_REQUESTS_H
#define PENDING_MESSAGE_REQUESTS_H

#include "base_definitions.h"

struct s_online_file_header;
struct s_online_file_owner;
struct s_pending_request;

/* Checks a downloaded file: its size in bytes including the header, then its version and its checksum.
   Only a borrowed buffer can be larger than the file. Returns an e_pending_message_result. */
long __fastcall pending_message_request_validate(
	s_pending_request *request, const s_online_file_header *payload, dword size);

/* Writes how much of the request's transfer is done, from 0 to 1, and returns true if that is known. While the
   message waits for its task to start, that is 0. Returns false and writes 0 if the task cannot
   report progress. Returns false and leaves progress untouched if the request has no message. */
bool __fastcall pending_message_request_get_progress(s_pending_request *request, real *progress);

/* Queues a download of the request's file for the given controller and owner and returns true.
   A busy request returns false. An idle request saves the e_pending_request_retry_flag bits. It skips
   the download and still returns true if it has a storage kind, _pending_request_has_data_flag is set and
   _pending_request_has_defaults_flag is clear. The data flag can outlast a borrowed buffer. Otherwise the
   caller must leave room in both the message table and the receiving queue. */
bool __fastcall pending_message_request_receive(
	s_pending_request *request, long controller_index, s_online_file_owner owner, long retry_flags);

/* Ends a transfer: records its e_pending_message_result, frees the request for the next one and calls the
   owner's callback if there is one, even on failure.
   An incomplete transfer can retry before the callback. Rejection restores the previous request
   flags but keeps a new service error 5. Failure or rejection can trigger a separate retry afterwards
   if the owner supplies no defaults. */
void __fastcall pending_message_request_finish(s_pending_request *request, long result);

/* Returns the request's block to the texture cache when the cache reclaims the buffer.
   If the request has a storage kind, it cancels any pending transfer first.
   Cancellation can queue a retry. The callback ignores allocation. */
void __stdcall pending_message_request_release_memory(void *allocation, s_pending_request *request);

/* Borrows request->capacity bytes from the texture cache for the request's data and returns true. Returns false
   if the request already has data, the header would not fit or the loan fails. On success, output and size
   receive the buffer and its capacity in bytes. Either pointer may be NULL. */
bool __fastcall pending_message_request_allocate(s_pending_request *request, void **output, long *size);

#endif
