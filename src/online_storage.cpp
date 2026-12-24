// @flags /O2 /Gr
/* Files in online storage: the tasks that upload and download them, from and to memory or a directory.
   Also the upload of a game's results to a server of its own: the buffer, the connection, the choice of a
   server and the repeated attempts. */

#include "transaction_storage.h"
#include "upload_storage.h"
#include "base_definitions.h"
#include "globals.h"
#include "voice_memory.h"
#include "online_tasks.h"
#include <xtl.h>
#include <xonline.h>
#include <wchar.h>
#include "online_result_cache.h"

struct s_http_connection_ab;
extern s_http_connection_ab g_online_result_upload_connection;

bool __stdcall http_connection_close(void *block);
void online_result_registration_clear(void);
void online_task_close(long task_index);

// Allocates the upload buffer for a memory stage of the program: 40 KB up to stage 1, 1 KB in stages 2 and 3,
// none after that.
// @retail 0xb3d30
void __stdcall online_result_upload_memory_initialize(long stage)
{
	long size;

	if (stage > 1)
	{
		if (stage > 3)
		{
			return;
		}
		size = 0x400;
	}
	else
	{
		size = 0xa000;
	}

	g_upload_storage.buffer = (dword)physical_memory_malloc_fixed(size, PAGE_READWRITE);
	g_upload_storage.capacity = size;
}

// Closes the upload connection and forgets the upload buffer and what waits in it.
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

// Ends an upload that is through: nothing waits any more, and the server query is closed.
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

void online_result_upload_record_failure(void);

// Gets the total and received size of a finished download to memory, and marks the task as failed if that is
// not possible. Always returns 0.
// @retail 0xb45f0
long online_storage_get_download_sizes(long task_index, dword *total_size, dword *received_size)
{
    s_online_operation_record *task = online_task_try_get(task_index);
    BYTE *received = 0;
    ULONGLONG owner;
    FILETIME creation;
    if (XOnlineStorageDownloadToMemoryGetResults((XONLINETASK_HANDLE)task->handle, &received, received_size, total_size, &owner, &creation) < 0)
        task->flags |= 0x20;
    return 0;
}

extern bool g_online_is_development_machine;
extern wchar_t const g_online_storage_test_prefix_literal[] = L"test";
wchar_t const *g_online_storage_test_prefix = g_online_storage_test_prefix_literal;
void unicode_string_snprintf(word *buffer, long maximum_count, word const *format, ...);

/* builds the server path of a file. Kind 0 is a file of the game itself, whose path starts with the build
   number (0x2651), or with "test" on a development machine; kind 1 is a file of the user, and any other kind
   one of the team that owner names. */
// @retail 0xb4120
bool online_storage_build_server_path(long kind, struct _XUID owner, wchar_t const *filename, wchar_t *destination_buffer, dword *path_size)
{
    bool result = true;
    long facility;
    unsigned long length;
    switch (kind)
    {
    case 0: facility = 4; break;
    case 1: facility = 5; break;
    default: facility = 3; break;
    }
    unsigned __int64 user_id = 0;
    unsigned __int64 team_id = 0;
    wchar_t prefix[0x100];
    wchar_t path[0x100];
    if (facility == 4)
    {
        if (!g_online_is_development_machine)
            unicode_string_snprintf((word *)prefix, 0x100, (word const *)L"%d", 0x2651);
        else
        {
            wcsncpy(prefix, g_online_storage_test_prefix, 0xff);
            prefix[0xff] = 0;
        }
    }
    else
    {
        wcsncpy(prefix, L"", 0xff);
        prefix[0xff] = 0;
    }
    for (length = 0; length < 0x100; length++)
        if (!prefix[length]) break;
    if (length > 0)
        unicode_string_snprintf((word *)path, 0x100, (word const *)L"%s/%s", prefix, filename);
    else
    {
        wcsncpy(path, filename, 0xff);
        path[0xff] = 0;
    }
    if (facility == 3) team_id = owner.qwUserID;
    else user_id = owner.qwUserID;
    if (XOnlineStorageCreateServerPath(facility, user_id, team_id, path, destination_buffer, path_size) < 0)
        result = false;
    return result;
}

#include "network_socket.h"

struct s_http_connection_ab
{
    s_network_address_and_port address;
    char hostname[16];
    s_transport_endpoint internal_endpoint;
    s_transport_endpoint *endpoint;
    byte unknown30[4];
    char path[0x80];
    byte unknownb4[0x634 - 0xb4];
    long upload_header_length;
    long upload_part_length;
    long upload_ending_length;
    byte unknown640[0x96c - 0x640];
    long upload_file_length;
    long upload_position;
    char response[0x200];
    long response_length;
    long attempt_count;
    long state;
    s_http_connection_ab();
    bool connect(long address, word port, char const *path, bool flag);
    bool receive(bool *complete);
    bool send();
};

/* the connection that uploads game results. The original's start-up code constructs it and also clears the
   0x1c bytes behind it, where g_upload_storage lies. */
s_http_connection_ab g_online_result_upload_connection;

#if GAME_BUILD
/* the port of the upload servers in network byte order. The original's data holds zero, and its start-up code
   stores this value; the PC version sets it here. */
word g_online_result_upload_port = htons(1000);
#else
word g_online_result_upload_port;
#endif
extern char const g_online_result_upload_path_literal[] = "/upload_server/stats.ashx";
char const *g_online_result_upload_path = g_online_result_upload_path_literal;
bool online_result_get_address(long index, IN_ADDR *address);

// Connects to one of the known upload servers, picked by the number of failed attempts.
// @retail 0xb40b0
bool online_result_upload_connect()
{
    long index = (dword)g_upload_storage.attempt_count % g_online_result_cache.list.count;
    bool result = false;
    IN_ADDR address;
    if (online_result_get_address(index, &address))
    {
        if (g_online_result_upload_connection.connect(address.s_addr, g_online_result_upload_port, g_online_result_upload_path, false))
            result = true;
    }
    return result;
}

bool http_connection_update(s_http_connection_ab *connection, bool *complete);

// Connects to an upload server or carries on the transfer, and records a failure or the end of it.
// @retail 0xb3fc0
void online_result_upload_advance()
{
    if (!g_online_result_upload_connection.state)
    {
        if (!g_online_result_cache.valid || !online_result_upload_connect())
            online_result_upload_record_failure();
    }
    else
    {
        bool complete = false;
        if (!http_connection_update(&g_online_result_upload_connection, &complete) || GetTickCount() >= g_upload_storage.expires)
            online_result_upload_record_failure();
        else if (complete)
            online_result_upload_finish();
    }
}

bool g_online_result_service_connected;
bool online_result_service_connected();
void online_result_cache_start();
void online_result_cache_update();

// Runs the pending upload: asks for the list of servers, then sends the data. The attempts end when the time
// is over. When the connection to the online service comes or goes, all of it starts again.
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

/* the kind of storage, in the numbers of the online service: 4 the game's, 5 the user's, 3 the team's */
static inline long storage_facility_ab(long kind)
{
    switch (kind)
    {
    case 0: return 4;
    case 1: return 5;
    default: return 3;
    }
}

/* the error kind for a failed start of a transfer: 2 to 5 for known errors, 1 for all others. The caller
   turns it into the result of the pending message. */
static __forceinline long storage_error_ab(HRESULT error)
{
    switch (error)
    {
    case 0x8007000e:
    case 0x80150002:
    case 0x80150003:
    case 0x80150005:
    case 0x80150006:
    case 0x80150008:
        return 2;
    case 0x80150004:
    case 0x8015c002:
        return 3;
    case 0x8015c006:
    case 0x8015c008:
    case 0x8015c009:
        return 4;
    case 0x8015c004:
    case 0x8015c007:
        return 5;
    default:
        return 1;
    }
}

// Starts the task that downloads a file from online storage to a directory; returns 0 or an error kind. The
// address of controller is taken to match the original's code.
// @retail 0xb4810
long online_storage_download_to_file(long kind, long controller, struct _XUID owner, wchar_t const *filename, char const *directory, long *task_out)
{
    (void)&controller;
    *task_out = NONE;
    long result = 1;
    long facility = storage_facility_ab(kind);
    wchar_t path[0x100];
    dword path_size = 0x100;
    if (online_storage_build_server_path(kind, owner, filename, path, &path_size))
    {
        long task_index = online_task_new_if_logged_on();
        s_online_operation_record *task = online_task_from_index(task_index);
        if (task)
        {
            HRESULT status = XOnlineStorageDownload(facility, controller, path, directory, 0, 0, (XONLINETASK_HANDLE *)&task->handle);
            if (status >= 0)
            {
                *task_out = task_index;
                result = 0;
                task->flags = 1;
                task->type = 0x2c;
                task->controller_index = controller;
                goto done;
            }
            result = storage_error_ab(status);
            online_task_close(task_index);
        }
    }
done:
    return result;
}

// Starts the task that downloads a file from online storage to a buffer; returns 0 or an error kind.
// @retail 0xb4450
long online_storage_download_to_memory(long kind, long controller, struct _XUID owner, wchar_t const *filename, byte *buffer, dword size, long *task_out)
{
    (void)&controller;
    *task_out = NONE;
    long result = 1;
    long facility = storage_facility_ab(kind);
    wchar_t path[0x100];
    dword path_size = 0x100;
    if (online_storage_build_server_path(kind, owner, filename, path, &path_size))
    {
        long task_index = online_task_new_if_logged_on();
        s_online_operation_record *task = online_task_from_index(task_index);
        if (task)
        {
            HRESULT status = XOnlineStorageDownloadToMemory(facility, controller, path, buffer, size, 0, 0, (XONLINETASK_HANDLE *)&task->handle);
            if (status >= 0)
            {
                *task_out = task_index;
                result = 0;
                task->flags = 1;
                task->type = 0x2a;
                task->controller_index = controller;
                goto done;
            }
            result = storage_error_ab(status);
            online_task_close(task_index);
        }
    }
done:
    return result;
}

// Starts the task that uploads a file from a directory to online storage; returns 0 or an error kind. The
// first two parameters stand in the other order than in the functions beside it, and the task gets the type
// of a download to a file (0x2c).
// @retail 0xb4670
long online_storage_upload_from_file(long controller, long kind, struct _XUID owner, wchar_t const *filename, char const *directory, long *task_out)
{
    (void)&controller;
    *task_out = NONE;
    long result = 1;
    long facility = storage_facility_ab(kind);
    wchar_t path[0x100];
    dword path_size = 0x100;
    if (online_storage_build_server_path(kind, owner, filename, path, &path_size))
    {
        long task_index = online_task_new_if_logged_on();
        s_online_operation_record *task = online_task_from_index(task_index);
        if (task)
        {
            FILETIME expiration;
            memset(&expiration, 0, sizeof(expiration));
            HRESULT status = XOnlineStorageUploadByServerPath(facility, controller, path, expiration, directory, 0, 0, (XONLINETASK_HANDLE *)&task->handle);
            if (status >= 0)
            {
                *task_out = task_index;
                result = 0;
                task->flags = 1;
                task->type = 0x2c;
                task->controller_index = controller;
            }
            else
            {
                result = storage_error_ab(status);
                online_task_close(task_index);
            }
        }
    }
    return result;
}

// Starts the task that uploads a buffer to online storage; returns 0 or an error kind. The errors that give 5
// in the other functions give 1 here.
// @retail 0xb42b0
long online_storage_upload_from_memory(long kind, long controller, struct _XUID owner, wchar_t const *filename, byte *buffer, dword size, long *task_out)
{
    long result = 1;
    *task_out = NONE;
    long facility = storage_facility_ab(kind);
    wchar_t path[0x100];
    dword path_size = 0x100;
    if (online_storage_build_server_path(kind, owner, filename, path, &path_size))
    {
        long task_index = online_task_new_if_logged_on();
        s_online_operation_record *task = online_task_from_index(task_index);
        if (task)
        {
            FILETIME expiration = { 0, 0 };
            HRESULT status = XOnlineStorageUploadFromMemory(facility, controller, path, expiration, buffer, size, 0, 0, (XONLINETASK_HANDLE *)&task->handle);
            if (status >= 0)
            {
                *task_out = task_index;
                result = 0;
                task->flags = 1;
                task->type = 0x29;
                task->controller_index = controller;
            }
            else
            {
                switch (status)
                {
                case 0x8007000e:
                case 0x80150002:
                case 0x80150003:
                case 0x80150005:
                case 0x80150006:
                case 0x80150008: result = 2; break;
                case 0x80150004:
                case 0x8015c002: result = 3; break;
                case 0x8015c006:
                case 0x8015c008:
                case 0x8015c009: result = 4; break;
                default: result = 1; break;
                }
                online_task_close(task_index);
            }
        }
    }
    return result;
}

struct s_grs_source;
struct s_packed_grs;
struct s_packed_clc;
void packed_grs_write(s_grs_source const *source, s_packed_grs *packed);
bool __stdcall online_result_upload_start(s_packed_clc const *data, long kind, char const *name);

// Packs the results of a game and starts their upload.
// @retail 0xb3e90
void __stdcall online_result_upload_game_results(byte *results)
{
    byte packed[0x150bc];
    packed_grs_write((s_grs_source const *)results, (s_packed_grs *)packed);
    online_result_upload_start((s_packed_clc const *)packed, sizeof(packed), "application/x-halo2pcr");
}

s_upload_storage g_upload_storage;

byte g_online_result_upload_blocked;
bool zlib_block_compress(byte const *source, dword source_size, byte *destination, long *compressed_size, dword capacity, long level);
bool http_upload_rewind(s_upload_ab *upload);

// Compresses a block into the upload buffer and marks it to be sent within two minutes, if no other upload is
// waiting. kind is the size of the block in bytes, name the content type. The buffer starts with the total
// size and the number 1.
// @retail 0xb3ed0
bool __stdcall online_result_upload_start(s_packed_clc const *data, long kind, char const *name)
{
    bool result = false;
    if (g_upload_storage.buffer && !g_upload_storage.upload_pending && !g_online_result_upload_blocked)
    {
        if (zlib_block_compress((byte const *)data, (dword)kind, (byte *)(g_upload_storage.buffer + 8), &g_upload_storage.bytes_written, g_upload_storage.capacity - 8, 3))
        {
            long *header = (long *)g_upload_storage.buffer;
            header[0] = g_upload_storage.bytes_written + 8;
            header[1] = 1;
            g_upload_storage.bytes_written += 8;
            ((s_transaction_storage *)((byte *)&g_online_result_upload_connection + 0x30))->state.kind = 1;
            ((s_transaction_storage *)((byte *)&g_online_result_upload_connection + 0x30))->state.memory = (byte *)g_upload_storage.buffer;
            ((s_transaction_storage *)((byte *)&g_online_result_upload_connection + 0x30))->state.file_length = g_upload_storage.bytes_written;
            http_upload_rewind((s_upload_ab *)&((s_transaction_storage *)((byte *)&g_online_result_upload_connection + 0x30))->state.kind);
            strncpy(((s_transaction_storage *)((byte *)&g_online_result_upload_connection + 0x30))->state.content_type, name, 32);
            ((s_transaction_storage *)((byte *)&g_online_result_upload_connection + 0x30))->state.content_type[31] = 0;
            g_upload_storage.attempt_count = 0;
            g_upload_storage.expires = GetTickCount() + 120000;
            g_upload_storage.upload_pending = true;
            result = true;
        }
    }
    return result;
}
