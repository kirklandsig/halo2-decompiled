/* Transfers Xbox Live files to and from memory or a local directory. Campaign and multiplayer results
   use a separate upload that holds compressed data while it tries servers. */

#ifndef ONLINE_STORAGE_H
#define ONLINE_STORAGE_H

#include "base_definitions.h"
#include <stddef.h>

/* The error of a request for which the console has too little memory (E_OUTOFMEMORY). */
#define k_online_error_out_of_memory 0x8007000e

/* For a transfer request, _online_storage_done means the task started. The completion callback
   reports the final status separately. The service's error codes fall into numbered groups, and what
   each group means is unknown. The message queue gives the request the e_pending_message_result of the
   same number. A download that ends with group 5 also sets _pending_request_service_error_5_flag on the
   request until its owner accepts a successful transfer. */
enum e_online_storage_status
{
	_online_storage_done,
	_online_storage_failed,                /* with any other error */
	_online_storage_service_error_2,       /* Includes running out of memory. */
	_online_storage_service_error_3,
	_online_storage_service_error_4,
	_online_storage_service_error_5,
	_online_storage_incomplete             /* nothing returns it */
};

/* Selects the server folder. The owner ID identifies the player or clan for their files. */
enum e_online_storage_owner
{
	_online_storage_owner_game,
	_online_storage_owner_user,
	_online_storage_owner_team
};

struct _XUID;

/* Reserves 40 KB through the shared memory stage, 1 KB for either online campaign stage and nothing
   for either offline campaign stage. */
void __stdcall online_result_upload_memory_initialize(long stage);

/* If a buffer exists, closes the connection and forgets the buffer and pending data. */
void __fastcall online_result_upload_memory_dispose(void);

/* Requires a completed memory download whose task is still open. Reads its total and received byte
   counts. Marks the task failed
   if the counts are unavailable. Always returns zero. */
long __fastcall online_storage_get_download_sizes(long task_index, dword *total_size, dword *received_size);

/* Finds servers and advances the pending upload. A change in connectivity resets the connection,
   server list and attempt count but keeps the pending data and deadline. */
void __fastcall online_result_upload_update();

/* Downloads to a local directory. All four transfer calls take an e_online_storage_owner and return
   an e_online_storage_status. They set task_out to the new task index or NONE on failure. */
long __fastcall online_storage_download_to_file(
	long owner_kind, long controller, struct _XUID owner, wchar_t const *filename, char const *directory,
	long *task_out);

/* Downloads into the supplied buffer, up to size_in_bytes. */
long __fastcall online_storage_download_to_memory(
	long owner_kind, long controller, struct _XUID owner, wchar_t const *filename, byte *buffer,
	dword size_in_bytes, long *task_out);

/* Uploads from a local directory. This call takes the controller before the owner kind. */
long __fastcall online_storage_upload_from_file(
	long controller, long owner_kind, struct _XUID owner, wchar_t const *filename, char const *directory,
	long *task_out);

/* Uploads size_in_bytes from the buffer. Treats service error group 5 as _online_storage_failed. */
long __fastcall online_storage_upload_from_memory(
	long owner_kind, long controller, struct _XUID owner, wchar_t const *filename, byte *buffer,
	dword size_in_bytes, long *task_out);

/* Packs the multiplayer results starting at g_game_results.valid and tries to queue them for upload.
   Ignores a failed start. */
void __stdcall online_result_upload_game_results(byte *results);

/* Accepts packed campaign or multiplayer results. Compresses size_in_bytes into the upload buffer
   and copies the content type. Returns true once queued with a two-minute deadline. Returns false
   without a buffer, during another upload, while blocked or if compression fails. */
bool __stdcall online_result_upload_start(byte const *data, long size_in_bytes, char const *content_type);

#endif
