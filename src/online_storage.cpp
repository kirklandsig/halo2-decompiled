// @flags /O2 /Gr
/* Transfers files between the online service and memory or a local directory, and uploads the results of games
   and campaign levels. These are two separate subjects, and neither calls the other.
   The queues in pending_message_queue.cpp ask for the file transfers. Start at online_storage_download_to_file,
   the first of four transfer functions. online_file_task_finished in online_logon.cpp reports how each
   transfer ends.
   Game results use a separate upload that keeps the compressed data in memory while trying servers.
   For that upload, start at online_result_upload_start, the last function, and online_result_upload_update. */

#include "http_upload_state.h"
#include "upload_storage.h"
#include "base_definitions.h"
#include "globals.h"
#include "physical_memory_stages.h"
#include "online_tasks.h"
#include <xtl.h>
#include <xonline.h>
#include <wchar.h>
#include "online_result_cache.h"
#include "online_storage.h"
#include "http_connection.h"
#include "online_result_upload.h"
#include "unicode_strings.h"
#include "packed_game_results.h"
#include "zlib_block_compress.h"
#include "game_memory_stage_callbacks.h"

enum
{
	k_shared_upload_buffer_size = 0xa000,
	k_campaign_upload_buffer_size = 0x400,

	k_storage_path_length = 0x100,             /* characters, with the zero at the end */
	k_upload_timeout = 2 * 60 * 1000,          /* milliseconds */
	k_upload_compression_level = 3,
	k_upload_buffer_version = 1
};

/* The service's numbers for the places where files are. */
enum
{
	_storage_facility_team = 3,
	_storage_facility_game,
	_storage_facility_user
};

/* What stands in the upload buffer before the compressed data. */
struct s_upload_buffer_header
{
	long size;                                 /* of the header and the data */
	long version;                              /* k_upload_buffer_version */
};

// Allocates the buffer for uploading game results. stage is an e_game_memory_stage, which follows from the kind
// of game. Campaigns with client prediction use the same stage as multiplayer and get the same large buffer.
// Other campaigns request a small buffer online and none offline.
// A failed allocation still records the requested capacity.
// @retail 0xb3d30
void __stdcall online_result_upload_memory_initialize(long stage)
{
	long size;

	if (stage > _game_memory_stage_shared)
	{
		if (stage > _game_memory_stage_online_cooperative_campaign)
		{
			return;
		}
		size = k_campaign_upload_buffer_size;
	}
	else
	{
		size = k_shared_upload_buffer_size;
	}

	g_upload_storage.buffer = (dword)physical_memory_malloc_fixed(size, PAGE_READWRITE);
	g_upload_storage.capacity = size;
}

// If a buffer exists, closes the connection and discards the buffer and pending data.
// @retail 0xb3db0
void online_result_upload_memory_dispose(void)
{
	if (g_upload_storage.buffer)
	{
		http_connection_close(&g_online_result_upload_connection);
		g_upload_storage.buffer = 0;
		g_upload_storage.capacity = 0;
		g_upload_storage.bytes_written = 0;
		g_upload_storage.upload_pending = 0;
	}
}

// Clears the pending upload and discards the server list and its query after a successful transfer.
// @retail 0xb4020
void online_result_upload_finish(void)
{
	g_upload_storage.upload_pending = 0;
	online_result_registration_clear();
	long task_index = g_online_result_cache.server_list_task;
	if (task_index != NONE)
	{
		online_task_close(task_index);
		g_online_result_cache.server_list_task = NONE;
	}
	g_online_result_cache.valid = false;
}

// Gets the total and received size of a finished download to memory, and marks the task as failed if that is
// not possible. The task must still be open. Always returns 0, which the caller reads as _online_storage_done,
// even if the sizes are unavailable.
// @retail 0xb45f0
long online_storage_get_download_sizes(long task_index, dword *total_size, dword *received_size)
{
	s_online_operation_record *task = online_task_try_get(task_index);
	BYTE *received = 0;
	ULONGLONG owner;
	FILETIME creation;
	if (XOnlineStorageDownloadToMemoryGetResults((XONLINETASK_HANDLE)task->handle, &received, received_size,
		total_size, &owner, &creation) < 0)
		task->flags |= _online_task_failed_flag;
	return 0;
}

extern wchar_t const g_online_storage_test_prefix_literal[] = L"test";
wchar_t const *g_online_storage_test_prefix = g_online_storage_test_prefix_literal;

/* Builds the server path for a file and returns true if the service creates the path successfully.
   kind selects the folder by e_online_storage_owner. owner identifies the user or team.
   On entry path_size holds the room in destination_buffer, in characters.
   The game's own files go in a folder named after the build number, or "test" on a development machine. */
// @retail 0xb4120
bool online_storage_build_server_path(long kind, struct _XUID owner, wchar_t const *filename,
	wchar_t *destination_buffer, dword *path_size)
{
	bool result = true;
	long facility;
	unsigned long length;
	switch (kind)
	{
	case _online_storage_owner_game:
		facility = _storage_facility_game;
		break;
	case _online_storage_owner_user:
		facility = _storage_facility_user;
		break;
	default:
		facility = _storage_facility_team;
		break;
	}
	unsigned __int64 user_id = 0;
	unsigned __int64 team_id = 0;
	wchar_t prefix[k_storage_path_length];
	wchar_t path[k_storage_path_length];
	// Only the game's own files get a folder prefix.
	if (facility == _storage_facility_game)
	{
		if (!g_online_is_development_machine)
			unicode_string_snprintf((word *)prefix, k_storage_path_length, (word const *)L"%d", k_game_build_number);
		else
		{
			wcsncpy(prefix, g_online_storage_test_prefix, k_storage_path_length - 1);
			prefix[k_storage_path_length - 1] = 0;
		}
	}
	else
	{
		wcsncpy(prefix, L"", k_storage_path_length - 1);
		prefix[k_storage_path_length - 1] = 0;
	}
	for (length = 0; length < k_storage_path_length; length++)
	{
		if (!prefix[length])
			break;
	}
	if (length > 0)
		unicode_string_snprintf((word *)path, k_storage_path_length, (word const *)L"%s/%s", prefix, filename);
	else
	{
		wcsncpy(path, filename, k_storage_path_length - 1);
		path[k_storage_path_length - 1] = 0;
	}
	// The service takes the ID of a team (a clan) and the ID of a user in separate parameters.
	if (facility == _storage_facility_team)
		team_id = owner.qwUserID;
	else
		user_id = owner.qwUserID;
	if (XOnlineStorageCreateServerPath(facility, user_id, team_id, path, destination_buffer, path_size) < 0)
		result = false;
	return result;
}

/* The connection that sends game results to an upload server. Startup constructs it and clears the 0x1c bytes
   that follow it in memory, which include g_upload_storage. */
s_http_connection g_online_result_upload_connection;

word g_online_result_upload_port; /* 1000 in network byte order from the start (port_startup_values.h) */
extern char const g_online_result_upload_path_literal[] = "/upload_server/stats.ashx";
char const *g_online_result_upload_path = g_online_result_upload_path_literal;

// Starts a connection to an upload server and returns true if the attempt starts.
// The caller must have a valid list with at least one server. The number of failed attempts
// selects the next server in rotation.
// @retail 0xb40b0
bool online_result_upload_connect()
{
	long index = (dword)g_upload_storage.attempt_count % g_online_result_cache.list.count;
	bool result = false;
	IN_ADDR address;
	if (online_result_get_address(index, &address))
	{
		if (g_online_result_upload_connection.connect(address.s_addr, g_online_result_upload_port,
			g_online_result_upload_path, false))
			result = true;
	}
	return result;
}

// Connects to an upload server or carries on the transfer, and records a failure or the end of it.
// @retail 0xb3fc0
void online_result_upload_advance()
{
	if (g_online_result_upload_connection.state == _http_connection_idle)
	{
		if (!g_online_result_cache.valid || !online_result_upload_connect())
			online_result_upload_record_failure();
	}
	else
	{
		bool complete = false;
		if (!http_connection_update(&g_online_result_upload_connection, &complete) ||
			GetTickCount() >= g_upload_storage.expires)
			online_result_upload_record_failure();
		else if (complete)
			online_result_upload_finish();
	}
}

bool g_online_result_service_connected;

// Looks up servers and advances the pending upload. A timeout while polling a query or
// connection counts as a failed attempt. A connectivity change clears the server list,
// connection and attempt count but preserves the pending data and deadline.
// @retail 0xb3de0
void online_result_upload_update()
{
	bool connected = online_result_service_connected();
	if (g_online_result_service_connected != connected)
	{
		g_online_result_service_connected = connected;
		online_result_registration_clear();
		if (g_online_result_cache.server_list_task != NONE)
		{
			online_task_close(g_online_result_cache.server_list_task);
			g_online_result_cache.server_list_task = NONE;
		}
		g_online_result_cache.valid = false;
		http_connection_close(&g_online_result_upload_connection);
		g_upload_storage.attempt_count = 0;
	}
	else if (connected && g_online_result_cache.server_list_task != NONE)
	{
		if (GetTickCount() < g_upload_storage.expires)
		{
			online_result_cache_update();
			if (g_online_result_cache.server_list_task != NONE || g_online_result_cache.valid)
				return;
		}
		online_result_upload_record_failure();
	}
	else if (g_upload_storage.upload_pending)
	{
		if (!connected)
			online_result_upload_record_failure();
		else if (!g_online_result_cache.valid)
			online_result_cache_start();
		else
			online_result_upload_advance();
	}
}

/* Gets the service's number for the storage of an e_online_storage_owner. */
static inline long storage_facility(long kind)
{
	switch (kind)
	{
	case _online_storage_owner_game:
		return _storage_facility_game;
	case _online_storage_owner_user:
		return _storage_facility_user;
	default:
		return _storage_facility_team;
	}
}

/* Maps a transfer error to an e_online_storage_status. Group 2 includes running out of memory.
   What the other numbered codes mean and what each group represents are unknown.
   online_file_task_finished sorts the errors the same way. */
static __forceinline long storage_error(HRESULT error)
{
	switch (error)
	{
	case k_online_error_out_of_memory:
	case 0x80150002:
	case 0x80150003:
	case 0x80150005:
	case 0x80150006:
	case 0x80150008:
		return _online_storage_service_error_2;
	case 0x80150004:
	case 0x8015c002:
		return _online_storage_service_error_3;
	case 0x8015c006:
	case 0x8015c008:
	case 0x8015c009:
		return _online_storage_service_error_4;
	case 0x8015c004:
	case 0x8015c007:
		return _online_storage_service_error_5;
	default:
		return _online_storage_failed;
	}
}

// Starts a download from online storage to a local directory and returns an e_online_storage_status.
// In all four transfer functions, _online_storage_done means the task started. The queue waits
// for online_file_task_finished to report how the transfer ended.
// @retail 0xb4810
long online_storage_download_to_file(long owner_kind, long controller, struct _XUID owner, wchar_t const *filename,
	char const *directory, long *task_out)
{
	(void)&controller; // keeps the parameter on the stack, as in the original
	*task_out = NONE;
	long result = _online_storage_failed;
	long facility = storage_facility(owner_kind);
	wchar_t path[k_storage_path_length];
	dword path_size = k_storage_path_length;
	if (online_storage_build_server_path(owner_kind, owner, filename, path, &path_size))
	{
		long task_index = online_task_new_if_logged_on();
		s_online_operation_record *task = online_task_from_index(task_index);
		if (task)
		{
			HRESULT status = XOnlineStorageDownload(facility, controller, path, directory, 0, 0,
				(XONLINETASK_HANDLE *)&task->handle);
			if (status >= 0)
			{
				*task_out = task_index;
				result = _online_storage_done;
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_storage_file;
				task->controller_index = controller;
				goto done;
			}
			result = storage_error(status);
			online_task_close(task_index);
		}
	}
done:
	return result;
}

// Starts the task that downloads a file from online storage to a buffer; returns an e_online_storage_status.
// @retail 0xb4450
long online_storage_download_to_memory(long owner_kind, long controller, struct _XUID owner, wchar_t const *filename,
	byte *buffer, dword size_in_bytes, long *task_out)
{
	(void)&controller; // keeps the parameter on the stack, as in the original
	*task_out = NONE;
	long result = _online_storage_failed;
	long facility = storage_facility(owner_kind);
	wchar_t path[k_storage_path_length];
	dword path_size = k_storage_path_length;
	if (online_storage_build_server_path(owner_kind, owner, filename, path, &path_size))
	{
		long task_index = online_task_new_if_logged_on();
		s_online_operation_record *task = online_task_from_index(task_index);
		if (task)
		{
			HRESULT status = XOnlineStorageDownloadToMemory(facility, controller, path, buffer, size_in_bytes, 0, 0,
				(XONLINETASK_HANDLE *)&task->handle);
			if (status >= 0)
			{
				*task_out = task_index;
				result = _online_storage_done;
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_storage_download_to_memory;
				task->controller_index = controller;
				goto done;
			}
			result = storage_error(status);
			online_task_close(task_index);
		}
	}
done:
	return result;
}

// Starts the task that uploads a file from a directory to online storage; returns an e_online_storage_status.
// The first two parameters stand in the other order than in the functions beside it, and the task has the same
// type as a download to a file.
// @retail 0xb4670
long online_storage_upload_from_file(long controller, long owner_kind, struct _XUID owner, wchar_t const *filename,
	char const *directory, long *task_out)
{
	(void)&controller; // keeps the parameter on the stack, as in the original
	*task_out = NONE;
	long result = _online_storage_failed;
	long facility = storage_facility(owner_kind);
	wchar_t path[k_storage_path_length];
	dword path_size = k_storage_path_length;
	if (online_storage_build_server_path(owner_kind, owner, filename, path, &path_size))
	{
		long task_index = online_task_new_if_logged_on();
		s_online_operation_record *task = online_task_from_index(task_index);
		if (task)
		{
			FILETIME expiration;
			memset(&expiration, 0, sizeof(expiration));
			HRESULT status = XOnlineStorageUploadByServerPath(facility, controller, path, expiration, directory, 0, 0,
				(XONLINETASK_HANDLE *)&task->handle);
			if (status >= 0)
			{
				*task_out = task_index;
				result = _online_storage_done;
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_storage_file;
				task->controller_index = controller;
			}
			else
			{
				result = storage_error(status);
				online_task_close(task_index);
			}
		}
	}
	return result;
}

// Starts an upload from a buffer to online storage and returns an e_online_storage_status. If the upload cannot
// start, only this function returns _online_storage_failed for 0x8015c004 and 0x8015c007. The other three return
// group 5. Once a transfer runs, online_file_task_finished reports group 5 for both codes in all four.
// @retail 0xb42b0
long online_storage_upload_from_memory(long owner_kind, long controller, struct _XUID owner, wchar_t const *filename,
	byte *buffer, dword size_in_bytes, long *task_out)
{
	long result = _online_storage_failed;
	*task_out = NONE;
	long facility = storage_facility(owner_kind);
	wchar_t path[k_storage_path_length];
	dword path_size = k_storage_path_length;
	// The game resolves the destination before reserving a task.
	if (online_storage_build_server_path(owner_kind, owner, filename, path, &path_size))
	{
		long task_index = online_task_new_if_logged_on();
		s_online_operation_record *task = online_task_from_index(task_index);
		if (task)
		{
			FILETIME expiration = { 0, 0 };
			HRESULT status = XOnlineStorageUploadFromMemory(facility, controller, path, expiration, buffer, size_in_bytes, 0,
				0, (XONLINETASK_HANDLE *)&task->handle);
			// Success leaves the queue waiting for this task to finish.
			if (status >= 0)
			{
				*task_out = task_index;
				result = _online_storage_done;
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_storage_upload_from_memory;
				task->controller_index = controller;
			}
			else
			{
				// A rejected upload ends the task immediately. Use the error groups from storage_error except group 5.
				switch (status)
				{
				case k_online_error_out_of_memory:
				case 0x80150002:
				case 0x80150003:
				case 0x80150005:
				case 0x80150006:
				case 0x80150008:
					result = _online_storage_service_error_2;
					break;
				case 0x80150004:
				case 0x8015c002:
					result = _online_storage_service_error_3;
					break;
				case 0x8015c006:
				case 0x8015c008:
				case 0x8015c009:
					result = _online_storage_service_error_4;
					break;
				default:
					result = _online_storage_failed;
					break;
				}
				online_task_close(task_index);
			}
		}
	}
	return result;
}

struct s_grs_source;
struct s_packed_grs;

// Packs and queues the results of a multiplayer game (the grs record), ignoring a failed start.
// Pass the unpacked record starting at g_game_results.valid.
// @retail 0xb3e90
void __stdcall online_result_upload_game_results(byte *results)
{
	byte packed[k_packed_grs_size];
	packed_grs_write((s_grs_source const *)results, (s_packed_grs *)packed);
	online_result_upload_start(packed, sizeof(packed), "application/x-halo2pcr");
}

s_upload_storage g_upload_storage;

byte g_online_result_upload_blocked;       /* nothing in the game sets it */

// Compresses the results into the upload buffer and returns true once they wait there to be sent, with a
// deadline of two minutes. Returns false without a buffer, while another upload waits, while uploads are
// blocked or if the compression fails. online_result_upload_update does the sending.
// @retail 0xb3ed0
bool __stdcall online_result_upload_start(byte const *data, long size_in_bytes, char const *content_type)
{
	bool result = false;
	if (g_upload_storage.buffer && !g_upload_storage.upload_pending && !g_online_result_upload_blocked)
	{
		if (zlib_block_compress(data, (dword)size_in_bytes,
			(byte *)(g_upload_storage.buffer + (long)sizeof(s_upload_buffer_header)), &g_upload_storage.bytes_written,
			g_upload_storage.capacity - (long)sizeof(s_upload_buffer_header), k_upload_compression_level))
		{
			s_upload_buffer_header *header = (s_upload_buffer_header *)g_upload_storage.buffer;
			header->size = g_upload_storage.bytes_written + (long)sizeof(s_upload_buffer_header);
			header->version = k_upload_buffer_version;
			g_upload_storage.bytes_written += (long)sizeof(s_upload_buffer_header);
			g_online_result_upload_connection.upload.kind = _http_upload_kind_memory;
			g_online_result_upload_connection.upload.memory = (byte *)g_upload_storage.buffer;
			g_online_result_upload_connection.upload.upload_data_length = g_upload_storage.bytes_written;
			http_upload_rewind(&g_online_result_upload_connection.upload);
			strncpy(g_online_result_upload_connection.upload.content_type, content_type,
				sizeof(g_online_result_upload_connection.upload.content_type));
			g_online_result_upload_connection.upload.content_type[sizeof(g_online_result_upload_connection.upload.content_type) - 1] = 0;
			g_upload_storage.attempt_count = 0;
			g_upload_storage.expires = GetTickCount() + k_upload_timeout;
			g_upload_storage.upload_pending = true;
			result = true;
		}
	}
	return result;
}
