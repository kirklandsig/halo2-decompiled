/* Requests for files in online storage. The message queue tracks each transfer and tells the file's
   owner how it ended. Some downloads borrow space from the texture cache. */

#ifndef PENDING_MESSAGE_REQUESTS_H
#define PENDING_MESSAGE_REQUESTS_H

#include "base_definitions.h"

struct s_online_file_header;
struct s_online_file_owner;
struct s_pending_request;

/* Checks the file size in bytes including the header, then the version and checksum.
   Only a borrowed buffer can be larger than the file. Returns an e_pending_message_result. */
long __fastcall pending_message_request_validate(
	s_pending_request *request, const s_online_file_header *payload, dword size);

/* Writes the fraction transferred (0 to 1), or zero while queued. Returns false if the task cannot
   report progress (writes zero) or the request has no message (leaves progress untouched). */
bool __fastcall pending_message_request_get_progress(s_pending_request *request, real *progress);

/* Queues a download for the controller and file owner, saving the e_pending_request_retry_flag bits.
   Returns false for a busy request. An idle request with storage and nondefault data succeeds
   immediately. Otherwise the caller must leave room in both the message table and the receiving queue. */
bool __fastcall pending_message_request_receive(
	s_pending_request *request, long controller_index, s_online_file_owner owner, long retry_flags);

/* Records the e_pending_message_result and calls the owner's optional callback even on failure.
   An incomplete transfer can retry before the callback. Rejection restores the previous request
   flags but keeps a new service error 5. Failure or rejection can trigger a separate retry afterwards
   if the owner supplies no defaults. */
void __fastcall pending_message_request_finish(s_pending_request *request, long result);

/* When the texture cache reclaims the buffer, cancel any pending transfer and return the block
   held by the request. The callback ignores allocation. */
void __stdcall pending_message_request_release_memory(void *allocation, s_pending_request *request);

/* Borrows request->capacity bytes from the texture cache. Returns false if the request already has
   data, the header would not fit or the loan fails. On success, output and size receive the buffer
   and its capacity in bytes. Either pointer may be NULL. */
bool __fastcall pending_message_request_allocate(s_pending_request *request, void **output, long *size);

#endif
