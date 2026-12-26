// @flags /O2 /arch:SSE /Gr
/* The message of the day: it is downloaded at logon, unpacked, and kept in n:\message_of_the_day.dat, from
   where the menus read it. The file holds the message and then a list of lines, both in the game language. */

#include "base_definitions.h"
#include "files.h"
#include <string.h>
#include <stddef.h>
#include "pending_messages.h"
#include "online_daily_message.h"
#include "file_search.h"
#include "name_buffer.h"
#include "texture_cache_bitmaps.h"
#include "xbox_texture_cache_update.h"
#include "timing_counters_and_fixups.h"
#include "zlib_block_compress.h"
#include "zlib_block_decompress.h"

enum
{
	k_daily_message_length = 256,
	k_daily_message_maximum_lines = 32,
	k_daily_message_language_count = 9,
	k_daily_message_version = 1,
	k_daily_message_request_capacity = 0x8000,
	k_daily_message_header_size = 16                /* in front of the packed data */
};

/* one text, with the zero at the end */
struct s_name_buffer
{
	wchar_t name[k_daily_message_length];
};

/* the list of lines behind the message */
struct s_name_list
{
	long count;
	s_name_buffer names[k_daily_message_maximum_lines];
};

/* The downloaded data, unpacked. */
struct s_daily_message_data
{
	s_name_buffer messages[k_daily_message_language_count];
	s_name_list lines[k_daily_message_language_count];
};
CHECK_SIZE(s_daily_message_data, 0x25224);

/* The menus may read the saved file even if a download has failed. */
struct s_message_of_the_day_definition;
extern s_message_of_the_day_definition g_message_of_the_day_definition;
s_pending_message_header g_online_daily_message_request =
{
	(dword)&g_message_of_the_day_definition, 0, 0, _pending_request_kind_borrowed_buffer, _pending_request_state_idle, 0, NONE,
	{NONE, NONE, 0}, NONE, 0, 0, k_daily_message_request_capacity
};
char const *g_message_of_the_day_filename = "message_of_the_day.dat";

static inline void file_ref_clear(s_file_location *reference)
{
	memset(reference, 0, sizeof(*reference));
	reference->signature = FILE_REFERENCE_SIGNATURE;
	reference->location = NONE;
}

static inline void file_ref_set_name(s_file_location *reference, char const *name)
{
	if (reference->flags & _file_reference_flag_is_file)
		file_path_string_cut_last_part(reference->path);
	file_path_append_name(reference->path, name);
	reference->flags |= _file_reference_flag_is_file;
}

// Gives the file that the message is kept in.
// @retail 0x8ca00
void message_of_the_day_get_file(s_file_location *file)
{
	file_ref_clear(file);
	file_path_append_name(file->path, "n:\\");
	file_ref_set_name(file, g_message_of_the_day_filename);
}

// Checks whether the request allows reading the message. The file itself may still be missing.
// @retail 0x8ca50
bool message_of_the_day_available(void)
{
	if (g_online_daily_message_request.kind != _pending_request_kind_none &&
		(g_online_daily_message_request.flags & _pending_request_has_data_flag))
		return true;
	return false;
}

#include "language.h"

// Saves the text in the game language, using the console setting if the language is unset. messages is an
// s_daily_message_data. A failed write deletes the file.
// @retail 0x8c900
bool __stdcall message_of_the_day_save(const byte *messages)
{
	bool result = false;
	s_file_location file;
	message_of_the_day_get_file(&file);
	if (file_ref_create_on_disk(&file))
	{
		dword error;
		if (file_ref_open(&file, _file_open_flag_write, &error))
		{
			if (g_game_language == NONE)
			{
				g_game_language = language_from_console_setting(XGetLanguage());
			}
			const byte *localized_message = messages + g_game_language * (long)sizeof(s_name_buffer);
			long language = g_game_language;
			if (file_ref_write(&file, sizeof(s_name_buffer), localized_message) &&
				file_ref_write(&file, sizeof(s_name_list), messages + (long)offsetof(s_daily_message_data,
					lines) + language * (long)sizeof(s_name_list)))
				result = true;
			if (CloseHandle(file.handle))
			{
				file.handle = 0;
				file.position = 0;
			}
			else
			{
				GetLastError();
				SetLastError(0);
			}
		}
		if (!result)
			file_ref_delete(&file);
	}
	return result;
}

#include "globals.h"

/* Written this way to match the original's code. */
#pragma inline_depth(0)
static __forceinline bool message_of_the_day_seek(s_file_location *file, dword position, bool silent)
{
	return file_ref_seek(file, position, silent);
}
#pragma inline_depth(8)

// Reads the message, or with _daily_message_random_line one of the lines. A list with too many lines is rejected,
// but an empty one still gives its first slot.
// @retail 0x8ca70
bool __stdcall message_of_the_day_read(long mode, s_name_buffer *output)
{
	bool result = false;
	s_file_location file;
	message_of_the_day_get_file(&file);
	if (file_ref_exists(&file) && message_of_the_day_available())
	{
		dword error;
		if (file_ref_open(&file, _file_open_flag_read, &error))
		{
			bool is_at_start = true;
			if (file.position != 0)
			{
				file.position = SetFilePointer(file.handle, 0, 0, FILE_BEGIN);
				is_at_start = file.position != INVALID_SET_FILE_POINTER;
			}
			if (is_at_start)
			{
				if (mode == _daily_message_random_line)
				{
					s_name_list list;
					name_list_clear(&list);
					message_of_the_day_seek(&file, sizeof(s_name_buffer), true);
					if (file_ref_read(&file, sizeof(list), &list, true))
					{
						if (list.count <= k_daily_message_maximum_lines)
						{
							short choice_count = (short)list.count;
							g_random_seeds->seed = g_random_seeds->seed * 0x19660d + 0x3c6ef35f;
							short index = (short)(((g_random_seeds->seed >> 16) * choice_count) >> 16);
							name_buffer_set(output, list.names[index].name);
							result = true;
						}
					}
				}
				else
				{
					wchar_t message[k_daily_message_length] = { 0 };
					if (file_ref_read(&file, sizeof(message), message, true))
					{
						name_buffer_set(output, message);
						result = true;
					}
				}
			}
			file_ref_close(&file);
		}
	}
	return result;
}


#include "texture_cache_allocation_retry.h"

struct s_message_of_the_day_definition
{
	long unknown00;
	const wchar_t *filename;
	long version;
	struct
	{
		long unknown00;
		bool (__stdcall *handler)(const byte *request);
	} handlers[2];
};

/* Accepts the saved file as a fallback after a failed or rejected download. Returning true suppresses
   the retry at this stage. An incomplete transfer may already have queued another attempt. */
static bool __stdcall message_of_the_day_skip_retry(const byte *request)
{
	return true;
}

bool __stdcall message_of_the_day_received(const byte *request);

/* the name of the download, its version, and what is called when it fails and when it has arrived; laid out
   like g_bungienet_user_settings_definition */
s_message_of_the_day_definition g_message_of_the_day_definition =
{
	0, L"message_of_the_day.dat", k_daily_message_version,
	{ {0, message_of_the_day_skip_retry}, {0, message_of_the_day_received} }
};

/* The request that the handlers get is an s_pending_message_header, read here from its bytes. */
#define REQUEST_FIELD(type, field) (*(type *)(request + offsetof(s_pending_message_header, field)))
#define REQUEST_RESULT(request) (*(short *)(request + offsetof(s_pending_message_header, last_operation_and_result) + 2))

// Unpacks the downloaded message and saves it to the file. The packed data must be an s_daily_message_data.
// @retail 0x8c790
bool __stdcall message_of_the_day_received(const byte *request)
{
	volatile bool result = false;
	if (REQUEST_FIELD(short, kind) && (request[offsetof(s_pending_message_header, flags)] & _pending_request_has_data_flag))
	{
		short transfer_result = REQUEST_RESULT(request);
		if (transfer_result == _pending_message_result_succeeded)
		{
			byte *source = 0;
			if (REQUEST_FIELD(byte *, data) && REQUEST_FIELD(dword, size) > k_daily_message_header_size)
				source = REQUEST_FIELD(byte *, data) + k_daily_message_header_size;
			dword size = REQUEST_FIELD(dword, size) - k_daily_message_header_size;
			if (source && size > 0 && zlib_block_get_unpacked_size(source, size) == sizeof(s_daily_message_data))
			{
				byte *allocation = (byte *)texture_cache_borrow_with_timeout(sizeof(s_daily_message_data), 0, 0, 0, 90, 1.0f);
				if (allocation)
				{
					long decompressed = 0;
					if (zlib_block_decompress(source, size, allocation, &decompressed) && message_of_the_day_save(allocation))
						result = true;
					texture_cache_take_back_block((long)allocation);
				}
			}
		}
	}
	return result;
}
