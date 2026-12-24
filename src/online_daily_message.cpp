// @flags /O2 /arch:SSE /Gr
/* ONLINE_DAILY_MESSAGE.CPP: the message of the day, kept in
   n:\message_of_the_day.dat */

#include "base_definitions.h"
#include "files.h"
#include <string.h>
#include "pending_messages.h"

/* the request that receives the message of the day: its flags (bit 1: there
   is a message) and its kind */
struct s_message_of_the_day_definition;
extern s_message_of_the_day_definition g_message_of_the_day_definition;
s_pending_message_header g_online_daily_message_request =
{
	(dword)&g_message_of_the_day_definition, 0, 0, 4, 0, 0, NONE,
	{NONE, NONE, 0}, NONE, 0, 0, 0x8000
};
char const *g_message_of_the_day_filename = "message_of_the_day.dat";

static inline void file_ref_clear(s_file_path_record *reference)
{
	memset(reference, 0, sizeof(*reference));
	reference->signature = FILE_REFERENCE_SIGNATURE;
	reference->location = NONE;
}

static inline void file_ref_set_name(s_file_path_record *reference, char const *name)
{
	if (reference->flags & 1)
		file_path_string_cut_last_part(reference->path);
	file_path_append_name(reference->path, name);
	reference->flags |= 1;
}

// @retail 0x8ca00
void message_of_the_day_get_file(s_file_path_record *file)
{
	file_ref_clear(file);
	file_path_append_name(file->path, "n:\\");
	file_ref_set_name(file, g_message_of_the_day_filename);
}

// @retail 0x8ca50
bool message_of_the_day_available(void)
{
	if (g_online_daily_message_request.kind != 0 && (g_online_daily_message_request.flags & 2))
		return true;
	return false;
}

#include "language.h"

// Writes the message of the day and the list of lines in the language of the console to the file.
// @retail 0x8c900
bool __stdcall message_of_the_day_save(const byte *messages)
{
	bool result = false;
	s_file_path_record file;
	message_of_the_day_get_file(&file);
	if (file_ref_create_on_disk(&file))
	{
		dword error;
		if (file_ref_open(&file, 2, &error))
		{
			if (g_game_language == NONE)
			{
				g_game_language = language_from_console_setting(XGetLanguage());
			}
			const byte *local_0 = messages + g_game_language * 0x200;
			long language = g_game_language;
			if (file_ref_write(&file, 0x200, local_0) &&
				file_ref_write(&file, 0x4004, messages + 0x1200 + language * 0x4004))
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

struct s_name_buffer
{
	wchar_t name[256];
};

struct s_name_list
{
	long count;
	s_name_buffer names[32];
};

s_name_list *name_list_clear(s_name_list *list);
void name_buffer_set(s_name_buffer *buffer, const wchar_t *name);
bool file_ref_exists(s_file_path_record *file);

#pragma inline_depth(0)
static __forceinline bool message_of_the_day_seek(s_file_path_record *arg_0, dword arg_1, bool arg_2)
{
 return file_ref_seek(arg_0, arg_1, arg_2);
}
#pragma inline_depth(8)
// Reads the message of the day from its file, or one line picked at random from the list behind it.
// @retail 0x8ca70
bool __stdcall message_of_the_day_read(long mode, s_name_buffer *output)
{
	bool result = false;
	s_file_path_record file;
	message_of_the_day_get_file(&file);
	if (file_ref_exists(&file) && message_of_the_day_available())
	{
		dword error;
		if (file_ref_open(&file, 1, &error))
		{
			bool is_at_start = true;
			if (file.position != 0)
			{
				file.position = SetFilePointer(file.handle, 0, 0, FILE_BEGIN);
				is_at_start = file.position != INVALID_SET_FILE_POINTER;
			}
			if (is_at_start)
			{
				if (mode == 1)
				{
					s_name_list list;
					name_list_clear(&list);
					message_of_the_day_seek(&file, 0x200, true);
					if (file_ref_read(&file, sizeof(list), &list, true))
					{
						if (list.count <= 32)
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
					wchar_t message[256] = { 0 };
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
extern s_physical_object *g_texture_cache_physical_memory;
long __stdcall texture_cache_borrow_memory(long size, long user_data, long update, long release);
void texture_cache_update_frame(void);
void texture_cache_take_back_block(long memory);
double timing_ticks_to_seconds(__int64 ticks);
dword zlib_block_get_unpacked_size(void *data, dword size);
bool __stdcall zlib_block_decompress(byte *buffer, long size, byte *destination, long *decompressed_size);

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

/* folded with message_of_the_day_skip_retry in retail */
static bool __stdcall message_of_the_day_skip_retry(const byte *request)
{
 return true;
}

bool __stdcall message_of_the_day_received(const byte *request);

/* the message of the day's handlers, laid out like g_bungienet_user_settings_definition (src/bungienet_user_settings.cpp) */
s_message_of_the_day_definition g_message_of_the_day_definition =
{
 0, L"message_of_the_day.dat", 1,
 { {0, message_of_the_day_skip_retry}, {0, message_of_the_day_received} }
};

// Unpacks the downloaded message of the day, if its size is right, and saves it to the file.
// @retail 0x8c790
bool __stdcall message_of_the_day_received(const byte *request)
{
 volatile bool result = false;
 if (*(short *)(request + 8) && (request[4] & 2))
 {
  short kind = *(short *)(request + 0xe);
  if (kind == 1)
  {
   byte *source = 0;
   if (*(byte **)(request + 0x24) && *(dword *)(request + 0x28) > 16)
    source = *(byte **)(request + 0x24) + 16;
   dword size = *(dword *)(request + 0x28) - 16;
   if (source && size > 0 && zlib_block_get_unpacked_size(source, size) == 0x25224)
   {
    byte *allocation = (byte *)texture_cache_borrow_with_timeout(0x25224, 0, 0, 0, 90, 1.0f);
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
