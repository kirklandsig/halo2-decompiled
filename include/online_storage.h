/* Online storage tasks transfer files between the service and memory or a local directory. */

#ifndef ONLINE_STORAGE_H
#define ONLINE_STORAGE_H

#include "base_definitions.h"
#include <stddef.h>

struct _XUID;
struct s_packed_clc;

/* How a transfer with online storage went. The errors of the service that the game knows are in four groups; what
   they stand for does not show in the code. */
enum e_online_storage_status
{
	_online_storage_done,
	_online_storage_failed,                /* with any other error */
	_online_storage_service_error_2,
	_online_storage_service_error_3,
	_online_storage_service_error_4,
	_online_storage_service_error_5,
	_online_storage_incomplete             /* nothing returns it */
};

/* Whose file it is (online_storage_build_server_path). */
enum e_online_storage_owner
{
	_online_storage_owner_game,
	_online_storage_owner_user,
	_online_storage_owner_team
};

/* Allocates the upload buffer for a memory stage of the program: 40 KB up to stage 1, 1 KB in stages 2 and
   3, none after that. */
void __stdcall online_result_upload_memory_initialize(long stage);

/* Closes the upload connection and forgets the upload buffer and what waits in it. */
void __fastcall online_result_upload_memory_dispose(void);

/* Gets the total and received size of a finished download to memory, and marks the task as failed if that
   is not possible. Always returns 0. */
long __fastcall online_storage_get_download_sizes(long task_index, dword *total_size, dword *received_size);

/* Looks up servers and advances the pending upload. */
void __fastcall online_result_upload_update();

long __fastcall online_storage_download_to_file(
	long kind, long controller, struct _XUID owner, wchar_t const *filename, char const *directory,
	long *task_out);

/* Starts the task that downloads a file from online storage to a buffer; returns an e_online_storage_status. */
long __fastcall online_storage_download_to_memory(
	long kind, long controller, struct _XUID owner, wchar_t const *filename, byte *buffer, dword size,
	long *task_out);

/* Starts the task that uploads a file from a directory to online storage; returns an e_online_storage_status. */
long __fastcall online_storage_upload_from_file(
	long controller, long kind, struct _XUID owner, wchar_t const *filename, char const *directory,
	long *task_out);

/* Starts the task that uploads a buffer to online storage; returns an e_online_storage_status. The errors that
   are _online_storage_service_error_5 in the other functions are _online_storage_failed here. */
long __fastcall online_storage_upload_from_memory(
	long kind, long controller, struct _XUID owner, wchar_t const *filename, byte *buffer, dword size,
	long *task_out);

/* Queues the packed game results for upload if possible and ignores a failed start. */
void __stdcall online_result_upload_game_results(byte *results);

/* Compresses a block into the upload buffer and marks it to be sent within two minutes, if no other upload
   is waiting. kind is the size of the block in bytes, name the content type. */
bool __stdcall online_result_upload_start(s_packed_clc const *data, long size_in_bytes, char const *content_type);

#endif
