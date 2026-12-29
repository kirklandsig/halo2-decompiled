/* Transfers Xbox Live files to and from memory or a local directory. Campaign and multiplayer results
   use a separate upload that holds compressed data while it tries servers. */

#ifndef ONLINE_STORAGE_H
#define ONLINE_STORAGE_H

#include "base_definitions.h"
#include <stddef.h>

/* The error of a request for which the console has too little memory (E_OUTOFMEMORY). */
#define k_online_error_out_of_memory 0x8007000e

/* For a transfer request, _online_storage_done means the task started. When the task ends,
   online_file_task_finished (online_logon.h) reports the final status. The service's error codes fall
   into numbered groups, and what each group means is unknown. The message queue translates each group
   to the e_pending_message_result with the same group name. The two enums have different numeric
   values. A download that ends with group 5 also sets _pending_request_service_error_5_flag on the
   request until its owner accepts a successful transfer. */
enum e_online_storage_status
{
	_online_storage_done,
	_online_storage_failed,                /* any failure outside the numbered groups below */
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

/* Allocates the buffer for uploading game results. stage is an e_game_memory_stage
   (game_memory_stage_callbacks.h). Stages up to _game_memory_stage_shared get 40 KB and either online
   campaign stage gets 1 KB. Neither offline campaign stage gets a buffer. */
void __stdcall online_result_upload_memory_initialize(long stage);

/* Closes the connection and discards the upload buffer and pending data if a buffer exists. */
void __fastcall online_result_upload_memory_dispose(void);

/* Reads the total and received byte counts of a completed download to memory.
   The task must still be open. Marks the task failed if the counts are unavailable.
   Always returns zero, which the message queue reads as _online_storage_done. */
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

/* Uploads size_in_bytes from the buffer. A group 5 error returns _online_storage_failed at startup.
   Once the task starts, the message queue receives group 5 for the same error. */
long __fastcall online_storage_upload_from_memory(
	long owner_kind, long controller, struct _XUID owner, wchar_t const *filename, byte *buffer,
	dword size_in_bytes, long *task_out);

/* Packs the multiplayer results starting at g_game_results.valid and tries to queue them for upload.
   Ignores a failed start. */
void __stdcall online_result_upload_game_results(byte *results);

/* Returns true if it queues packed campaign or multiplayer results for upload.
   Compresses size_in_bytes into the upload buffer, copies the content type and sets a two-minute
   deadline. Returns false without a buffer, during another upload, if compression fails or while
   g_online_result_upload_blocked is set. Nothing in the game sets it. */
bool __stdcall online_result_upload_start(byte const *data, long size_in_bytes, char const *content_type);

#endif
