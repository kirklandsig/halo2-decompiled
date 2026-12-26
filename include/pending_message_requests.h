/* Receiving pending messages and tracking the progress of each request. */

#ifndef PENDING_MESSAGE_REQUESTS_H
#define PENDING_MESSAGE_REQUESTS_H

#include "base_definitions.h"

struct s_pending_request;
struct s_online_file_header;
struct s_online_file_owner;

/* Checks a downloaded file against its header, the request and the version of the definition. */
long __fastcall pending_message_request_validate(
	s_pending_request *request, const s_online_file_header *payload, dword size);

/* Reports progress from 0 to 1, with 0 while the message waits in the queue. Returns false if the request
   has no pending message or the task cannot report progress. */
bool __fastcall pending_message_request_get_progress(s_pending_request *request, real *progress);

/* Queues a download for a controller. A busy request returns false. Data that is there already, except default
   contents, gives success without a download. */
bool __fastcall pending_message_request_receive(
	s_pending_request *request, long controller_index, s_online_file_owner owner, long retry_flags);

/* Records the result and notifies the owner. */
void __fastcall pending_message_request_finish(s_pending_request *request, long result);

/* Called when the borrowed memory of a request is taken back: cancels its message and forgets the memory. */
void __stdcall pending_message_request_release_memory(void *allocation, s_pending_request *request);

/* Borrows capacity bytes from the texture cache. */
bool __fastcall pending_message_request_allocate(s_pending_request *request, void **output, long *size);

#endif
