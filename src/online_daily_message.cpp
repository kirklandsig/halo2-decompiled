// @flags /O2 /arch:SSE /Gr
/* The message of the day: it is downloaded at logon, unpacked, and kept in n:\message_of_the_day.dat, from
   where the menus read it. The file holds the message and then a list of lines, both in the game language.
   The matchmaking screen shows one of the lines at random.
   A download ends in message_of_the_day_received, and the menus call message_of_the_day_read. */

#include "base_definitions.h"
#include "languages.h"
#include "files.h"
#include <string.h>
#include <stddef.h>
#include "pending_messages.h"
#include "language.h"
#include "online_daily_message.h"
#include "file_search.h"
#include "name_buffer.h"
#include "texture_cache_bitmaps.h"
#include "xbox_texture_cache_update.h"
#include "timing_counters.h"
#include "zlib_block_compress.h"
#include "zlib_block_decompress.h"
#include "texture_cache_allocation_retry.h"
#include "globals.h"
#include "online_storage.h"

enum
{
	k_daily_message_version = 1,
	k_daily_message_request_capacity = 0x8000
};

/* The downloaded data, unpacked: the message and the list of lines in each language. */
struct s_daily_message_data
{
	s_name_buffer messages[k_language_count];
	s_daily_message_line_list lines[k_language_count];
};
CHECK_SIZE(s_daily_message_data, 0x25224);

/* The request that downloads the message at logon. For the transfer it borrows
   k_daily_message_request_capacity bytes from the texture cache.
   The menus may read the saved file even if a download has failed. */
extern s_online_file_definition g_message_of_the_day_definition;
s_pending_request g_online_daily_message_request =
{
	&g_message_of_the_day_definition, 0, 0, _pending_request_kind_borrowed_buffer, _pending_request_state_idle, 0, 0,
	NONE,
	{NONE, NONE, 0}, NONE, 0, 0, k_daily_message_request_capacity
};
char const *g_message_of_the_day_filename = "message_of_the_day.dat";

/* Clears a file reference, so that it names no file yet. */
static inline void file_ref_clear(s_file_location *reference)
{
	memset(reference, 0, sizeof(*reference));
	reference->signature = FILE_REFERENCE_SIGNATURE;
	reference->location = NONE;
}

/* Puts a file name at the end of the path, in place of the one that stood there. */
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

// Saves the message and the list of lines in the game language and returns whether both were written.
// Sets the game language from the console if it is unset. A failed write deletes the file.
// @retail 0x8c900
bool __stdcall message_of_the_day_save(const s_daily_message_data *data)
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
			const s_name_buffer *localized_message = &data->messages[g_game_language];
			long language = g_game_language;
			if (file_ref_write(&file, sizeof(s_name_buffer), localized_message) &&
				file_ref_write(&file, sizeof(s_daily_message_line_list), &data->lines[language]))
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

/* Moves to a position in the file and returns whether that succeeded. The helper and the two pragmas around it
   stand to match the original's code. */
#pragma inline_depth(0)
static __forceinline bool message_of_the_day_seek(s_file_location *file, dword position, bool silent)
{
	return file_ref_seek(file, position, silent);
}
#pragma inline_depth(8)

// Reads the message, or with _daily_message_random_line one of the lines, into output and returns whether it could.
// A list with too many lines is rejected, but an empty one still gives its first slot.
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
					// The list of lines follows the full message.
					s_daily_message_line_list list;
					daily_message_line_list_clear(&list);
					message_of_the_day_seek(&file, sizeof(s_name_buffer), true);
					if (file_ref_read(&file, sizeof(list), &list, true))
					{
						if (list.count <= k_daily_message_line_capacity)
						{
							// Even an empty list advances the random seed.
							short choice_count = (short)list.count;
							g_random_seeds->local_seed = g_random_seeds->local_seed * (int)k_random_multiplier +
								(int)k_random_increment;
							short index = (short)(((g_random_seeds->local_seed >> (int)k_random_result_shift) * choice_count) >>
								(int)k_random_result_shift);
							name_buffer_set(output, list.lines[index].name);
							result = true;
						}
					}
				}
				else
				{
					wchar_t message[k_name_buffer_length] = { 0 };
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

/* Reports that defaults are available after a failed or rejected download. Always returns true,
   so the request sets its has-data flag and skips a retry at this stage. The menus can still
   use the saved file. An incomplete transfer may already have queued another attempt. */
static bool __stdcall message_of_the_day_skip_retry(s_pending_request *request)
{
	return true;
}

bool __stdcall message_of_the_day_received(s_pending_request *request);

s_online_file_definition g_message_of_the_day_definition =
{
	_online_storage_owner_game, L"message_of_the_day.dat", k_daily_message_version, NULL,
	message_of_the_day_skip_retry, NULL, message_of_the_day_received
};

// Unpacks the downloaded message, saves it to the file and returns whether that succeeded. The unpacked data must
// have the size of an s_daily_message_data.
// @retail 0x8c790
bool __stdcall message_of_the_day_received(s_pending_request *request)
{
	volatile bool result = false;
	if (request->kind != _pending_request_kind_none && (request->flags & _pending_request_has_data_flag))
	{
		short transfer_result = request->last_result;
		if (transfer_result == _pending_message_result_succeeded)
		{
			byte *source = 0;
			if (request->data && (dword)request->size > sizeof(s_online_file_header))
				source = (byte *)request->data + (long)sizeof(s_online_file_header);
			dword size = request->size - (long)sizeof(s_online_file_header);
			if (source && size > 0 && zlib_block_get_unpacked_size(source, size) == sizeof(s_daily_message_data))
			{
				byte *allocation = (byte *)texture_cache_borrow_with_timeout(sizeof(s_daily_message_data),
					0, 0, 0, k_texture_cache_borrow_maximum_updates, k_texture_cache_borrow_timeout_seconds);
				if (allocation)
				{
					long decompressed = 0;
					if (zlib_block_decompress(source, size, allocation, &decompressed) &&
						message_of_the_day_save((const s_daily_message_data *)allocation))
						result = true;
					texture_cache_take_back_block((long)allocation);
				}
			}
		}
	}
	return result;
}
