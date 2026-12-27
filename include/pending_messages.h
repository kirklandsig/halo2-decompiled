/* Online file transfers for player settings, the daily message and matchmaking.
   Uploads and downloads share a message table but wait in separate queues. */

#ifndef PENDING_MESSAGES_H
#define PENDING_MESSAGES_H

#include "base_definitions.h"
#include "layout_checks.h"

/* Describes where a request keeps its file. Both fixed buffer kinds follow the same transfer rules.
   The reason for distinguishing them is unknown. A borrowed buffer holds capacity bytes from the
   texture cache, which can reclaim them during a transfer and so cancel it. */
enum e_pending_request_kind
{
	_pending_request_kind_none,
	_pending_request_kind_buffer,          /* a fixed buffer */
	_pending_request_kind_buffer_2,        /* a second fixed buffer kind */
	_pending_request_kind_file,            /* on the hard disk */
	_pending_request_kind_borrowed_buffer
};

/* A request stays busy from the time its message is queued until the transfer ends. */
enum e_pending_request_state
{
	_pending_request_state_idle,
	_pending_request_state_receiving,
	_pending_request_state_sending
};

enum e_pending_request_flag
{
	_pending_request_initialized_flag = 0x1,      /* set at startup */
	_pending_request_has_data_flag = 0x2,         /* includes defaults and can outlast a borrowed buffer */
	_pending_request_service_error_5_flag = 0x4,  /* set on download error 5 until an accepted success */
	_pending_request_has_defaults_flag = 0x8,     /* the owner supplied a fallback */
	_pending_request_clear_on_success_flag = 0x10 /* Its purpose and setter are unknown. Rejection restores it. */
};

/* The two decisions are independent. An incomplete transfer can already be back in the queue
   by the time the owner sees its result. */
enum e_pending_request_retry_flag
{
	_pending_request_no_quick_retry_flag = 0x1,   /* an incomplete transfer is not tried again at once */
	_pending_request_no_retry_flag = 0x2          /* after the callback, neither fall back nor retry */
};

/* The request records the transfer result before the owner can accept or reject the file.
   Service errors 2 through 5 name groups of errors in e_online_storage_status in online_storage.h.
   The group meanings are unknown. The queue matches the groups by name because the two
   enums assign them different values. */
enum e_pending_message_result
{
	_pending_message_result_succeeded = 1,
	_pending_message_result_failed,
	_pending_message_result_service_error_2,
	_pending_message_result_service_error_3,
	_pending_message_result_service_error_4,
	_pending_message_result_service_error_5,
	_pending_message_result_incomplete,
	_pending_message_result_wrong_checksum,
	_pending_message_result_wrong_size,
	_pending_message_result_damaged_header,
	_pending_message_result_older_version,
	_pending_message_result_newer_version,
	_pending_message_result_canceled
};

enum { k_maximum_pending_messages = 32 };

/* The request carries the owner's Xbox Live identifier (XUID), made up of a 64-bit ID and flags.
   Shared game files use all zeros. */
struct s_online_file_owner
{
	long id_low;
	long id_high;
	long flags;
};

struct s_pending_request;

typedef bool (__stdcall *pending_request_handler)(s_pending_request *request);

/* A download to memory must match this header before the owner can use the file. */
struct s_online_file_header
{
	dword crc;      /* checked over all bytes after the first four */
	dword version;
	dword size;     /* total bytes including this header */
	dword unknown0c;
};

/* Each file has a definition shared across attempts. The request calls sent after an upload
   or received after a download if the callback is present, even if the transfer fails.
   Either callback can reject the result by returning false. Accepting a failure still leaves
   the request eligible for a fallback or retry. After rejection or failure, a true result
   from set_defaults marks defaults as available and skips the retry that follows the callback.
   The callback need not write any data. The daily message can use its saved file. */
struct s_online_file_definition
{
	long owner;                            /* an e_online_storage_owner */
	const wchar_t *file_name;
	dword version;
	const char *directory;                 /* where a request of _pending_request_kind_file keeps the file */
	pending_request_handler set_defaults;
	pending_request_handler sent;
	pending_request_handler received;
};

CHECK_SIZE(s_online_file_definition, 0x1c);

/* The owner keeps one request across transfers. The queue holds its data only while a message is pending. */
struct s_pending_request
{
	const s_online_file_definition *definition;
	union
	{
		struct
		{
			word flags;                    /* e_pending_request_flag */
			word retry_flags;              /* e_pending_request_retry_flag */
		};
		dword all_flags;                   /* the combined flags tested for the list of matchmaking playlists (hoppers) */
	};
	short kind;                            /* an e_pending_request_kind */
	short state;                           /* an e_pending_request_state */
	short last_operation;                  /* the e_pending_request_state of the last transfer */
	short last_result;                     /* its e_pending_message_result */
	long controller_index;                 /* signed-in controller for this transfer, initially NONE */
	s_online_file_owner owner;
	long pending_index;                    /* index in g_pending_messages, or NONE */
	void *data;                            /* fixed buffer or current texture cache loan */
	long size;                             /* buffer bytes, an upper bound for a borrowed download */
	long capacity;                         /* bytes to borrow when the download starts */
};
CHECK_SIZE(s_pending_request, 0x30);

/* Each queue holds indices into the shared table. A null request marks a free slot. */
struct s_pending_message
{
	s_pending_request *request;
	long task_index;  /* NONE until the online task starts */
	long size;        /* bytes to send or room to receive */
	void *data;       /* filled at transfer start for a borrowed buffer */
	long unknown10;
};

extern s_pending_message g_pending_messages[k_maximum_pending_messages];

/* Queues an upload of size bytes from data. This call and the next return a message index and require
   space in the table and the corresponding queue.
   For a fixed buffer the upload replaces the first four bytes with a checksum over all size bytes.
   It sets those four bytes to 0xff before computing the checksum. */
long pending_message_add(long size, s_pending_request *request, void *data);

/* Queues a download into data with room for size bytes. A borrowed buffer can start with NULL and zero.
   File transfers in either direction use the definition's directory and ignore data and size. */
long pending_message_add_received(s_pending_request *request, void *data, long size);

#endif
