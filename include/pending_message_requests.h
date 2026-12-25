/* Receiving pending messages and tracking the progress of each request. */

#ifndef PENDING_MESSAGE_REQUESTS_H
#define PENDING_MESSAGE_REQUESTS_H

#include "base_definitions.h"

struct s_pending_message_header;
struct s_pending_payload_header;
struct s_pending_message_values;
struct s_pending_message_storage;

/* Checks a downloaded file against its header, the request and the version of the definition. */
long __fastcall pending_message_request_validate(
	s_pending_message_header *request, const s_pending_payload_header *payload, dword size);

/* Reports progress from 0 to 1, with 0 while the message waits in the queue. Returns false if the request
   has no pending message or the task cannot report progress. */
bool __fastcall pending_message_request_get_progress(s_pending_message_header *header, real *progress);

/* Queues a download for controller value10 with retry flags value06. A busy request returns false. For
   nonzero kinds, available data that is not marked as default gives success without a download. */
bool __fastcall pending_message_request_receive(
	s_pending_message_header *header, long value10, s_pending_message_values values, long value06);

/* Records the result and notifies the owner. */
void __fastcall pending_message_request_finish(s_pending_message_header *header, long result);

/* Called when the borrowed memory of a request is taken back: cancels its message and forgets the memory. */
void __stdcall pending_message_request_release_memory(void *allocation, s_pending_message_header *header);

/* Borrows capacity bytes from the texture cache. */
bool __fastcall pending_message_request_allocate(s_pending_message_storage *request, void **output, long *size);

#endif
