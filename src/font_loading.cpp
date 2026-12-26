// @flags /O2 /arch:SSE /Gr
/* The font files. A text file, the font table, names the fonts of the game. The table and its fonts are copied from
   the disc (d:\maps\fonts\) to the utility drive (z:\fonts\) when the table or the language has changed. The
   headers of the copied files, with the kerning pairs, are read in the background. The decoder of the
   compressed character pixels is here too. */

#include "font_loading_storage.h"
#include "base_definitions.h"
#include "async.h"
#include "async_write.h"
#include "font_loading.h"
#include "language.h"
#include "saved_preferences.h"
#include <xtl.h>
#include <string.h>
#include <stddef.h>
#include "string_format_and_virtual_memory.h"
#include "quaternion_and_segment_math.h"
#include "file_search.h"
#include "string_append.h"
#include "font_table_startup.h"
#include "async_file_tasks.h"

#define k_font_header_version 0xf0000001

#include "files.h"

extern long g_font_active_locale;
char const *g_font_maps_directory;

long g_font_index_table[k_font_table_slot_count];
bool g_fonts_loaded;

static inline void csstrncpy(char *destination, char const *source, long size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
}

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

// Gets the name of the font table: font_table_<language>.txt if the disc has it, or else font_table.txt. The
// first call finds this out and sets g_font_active_locale to the language, or to 0 for font_table.txt.
// @retail 0x121570
char *font_table_get_name(char *buffer, long buffer_size)
{
	char name[256];
	s_file_location reference;
	char path[256];
	char const *language;

	name[0] = 0;
	language = language_get_code(get_current_language());
	if (g_font_active_locale != 0)
	{
		csstrncpy(name, "font_table", sizeof(name));
		if (*language)
		{
			string_append_suffix(name, "_");
			string_append_suffix(name, language);
		}
		string_append_suffix(name, ".txt");
		if (g_font_active_locale == NONE)
		{
			path[0] = 0;
			csstrncpy(path, g_font_disc_directory, sizeof(path));
			string_append_suffix(path, name);
			file_ref_clear(&reference);
			file_ref_set_name(&reference, path);
			if (file_ref_exists(&reference))
				g_font_active_locale = get_current_language();
			else
				g_font_active_locale = 0;
		}
	}
	if (g_font_active_locale == 0)
	{
		csstrncpy(name, "font_table", sizeof(name));
		string_append_suffix(name, ".txt");
	}
	csstrncpy(buffer, name, buffer_size);
	return buffer;
}

// Makes a reference to the directory of the fonts on the disc.
// @retail 0x121730
void fonts_get_source_directory(s_file_location *reference)
{
	char directory[256];

	g_font_maps_directory = "d:\\maps\\";
	string_format_bounded(directory, sizeof(directory), "%sfonts\\", "d:\\maps\\");
	file_ref_clear(reference);
	file_path_append_name(reference->path, directory);
}

bool file_ref_modified_time(s_file_location *file, FILETIME *time);

/* Gets when the font table on the disc was last written. */
// @retail 0x1219b0
bool font_table_get_time(FILETIME *time)
{
	s_file_location directory;
	s_file_location reference;
	char name[256];

	time->dwLowDateTime = 0;
	fonts_get_source_directory(&directory);
	/* The copy excludes the file handle and position. */
	memcpy(&reference, &directory, offsetof(s_file_location, handle));
	font_table_get_name(name, sizeof(name));
	file_ref_set_name(&reference, name);
	return file_ref_modified_time(&reference, time);
}

/* Gets the next token of a string and ends it in place, or NULL if there is none. next is set to the text
   after it. */
static inline char *string_next_token(char *string, char const *delimiters, char **next)
{
	char *end = string;
	char *token;

	if (end)
	{
		end += strspn(end, delimiters);
		if (!*end)
			end = NULL;
	}
	token = end;
	if (end)
	{
		end = strpbrk(end, delimiters);
		if (end)
			*end++ = 0;
	}
	*next = end;
	return token;
}

static inline void csstrnlwr(char *string, dword size)
{
	for (char *c = string; *c && size-- > 0; c++)
	{
		char character = *c;

		if (character >= 'A' && character <= 'Z')
			character += 'a' - 'A';
		*c = character;
	}
}

static inline void file_path_add_name_inline(char *path, const char *name)
{
	if (*name)
	{
		size_t length = strlen(path);
		char *end = path + length;
		if (end != path && end[-1] != '\\')
		{
			*end++ = '\\';
			*end = 0;
			length++;
		}
		strncpy(end, name, 256 - length);
		path[255] = 0;
	}
}

/* Reads a small text file into a string of at most size - 1 characters. False if it is missing or empty. */
// @retail 0x121a40
bool file_read_string(s_file_location const *reference, long size, char *buffer)
{
	bool result = false;
	s_file_handle file;
	long bytes_read = 0;
	bool volatile done;

	async_create_file_blocking((s_file_location const *)reference, _async_file_access_read, _async_file_open_existing,
		_async_file_flag_sequential_access, _async_category_fonts, &file);
	if (file.handle != (void *)NONE)
	{
		async_read_queue_task(file, buffer, size, 0, _async_category_fonts, k_font_waited_read_priority,
			(dword *)&bytes_read, &done);
		async_wait_until_done(&done, false);
		async_close_queue_task(file, _async_category_fonts, k_font_waited_read_priority, &done);
		async_wait_until_done(&done, false);
		buffer[bytes_read > size - 1 ? size - 1 : bytes_read] = 0;
		result = bytes_read != 0;
	}
	return result;
}

/* Counts the distinct names in the font table and writes at most maximum_count file references in the given directory.
   The first name keeps its case. Later names are lowercased before comparison. */
// @retail 0x121790
long font_table_parse(char const *text, s_file_location const *directory, s_file_location *files, long maximum_count)
{
	long count = 0;
	char *names[k_font_table_slot_count];
	char *next;
	char buffer[k_font_table_text_size];
	char *token;

	strncpy(buffer, text, sizeof(buffer));
	buffer[sizeof(buffer) - 1] = 0;
	for (token = string_next_token(buffer, "\t\n\r ", &next); token; token = string_next_token(next, "\t\n\r ", &next))
	{
		bool found = false;

		for (long i = 0; i < (count > k_font_table_slot_count ? k_font_table_slot_count : count); i++)
		{
			csstrnlwr(token, 256);
			if (!strcmp(names[i], token))
			{
				found = true;
			}
		}
		if (!found && count < k_font_table_slot_count)
		{
			names[count] = token;
			if (count < maximum_count)
			{
				s_file_location *file = &files[count];

				/* The copy excludes the file handle and position. */
				memcpy(file, directory, offsetof(s_file_location, handle));
				if (file->flags & _file_reference_flag_is_file)
				{
					file_path_string_cut_last_part(file->path);
				}
				file_path_add_name_inline(file->path, token);
				file->flags |= _file_reference_flag_is_file;
			}
			count++;
		}
	}
	return count;
}

bool file_ref_create_on_disk(s_file_location *file);
bool file_ref_delete(s_file_location *file);

static inline void font_copy_wait(bool volatile *done)
{
	if (!*done)
		while (!*done)
			SwitchToThread();
}

/* Returns the language of the font table or 0 for the table without a language. */
static __forceinline long font_table_get_language(void)
{
	if (g_font_active_locale == NONE)
	{
		char name[256];
		font_table_get_name(name, sizeof(name));
	}
	return g_font_active_locale;
}

// Copies the font table and its fonts anew when the table's time or the language has changed. Clearing the saved
// language before copying makes an interrupted copy retry at startup. Failure to read the table's time or text or to
// open or copy a font returns false. Whether the table was written is not checked.
// @retail 0x121b00
bool fonts_copy_to_utility_drive(void)
{
	s_file_location source;
	s_file_location destination;
	s_file_location table;
	s_file_location output;
	s_file_location source_files[k_font_table_slot_count];
	s_file_location destination_files[k_font_table_slot_count];
	char path[256];
	char table_name[256];
	char text[k_font_table_text_size];
	FILETIME time;
	FILETIME saved_time;
	bool done;
	s_file_handle input;
	dword bytes_written;
	bool result;
	// the two directories and the table
	fonts_get_source_directory(&source);
	file_ref_clear(&destination);
	file_path_append_name(destination.path, g_font_cache_directory);
	memcpy(&table, &source, offsetof(s_file_location, handle));
	font_table_get_name(table_name, sizeof(table_name));
	file_ref_set_name(&table, table_name);
	result = font_table_get_time(&time);
	if (result)
	{
		{
			// nothing to do if the copies are those of this table and language
			long language = global_preferences_globals.current.font_cache_language;
			memcpy(&saved_time, global_preferences_globals.current.font_table_time, sizeof(saved_time));
			if (CompareFileTime(&saved_time, &time) == 0)
			{
				if (language == font_table_get_language())
					return result;
			}
		}
		if (global_preferences_globals.current.font_cache_language != NONE)
		{
			global_preferences_globals.current.font_cache_language = NONE;
			global_preferences_globals.dirty = true;
			global_preferences_flush();
		}
		global_preferences_flush();
		result = file_read_string(&table, sizeof(text), text);
		if (result)
		{
			long count = font_table_parse(text, &source, source_files, k_font_table_slot_count);
			font_table_parse(text, &destination, destination_files, k_font_table_slot_count);
			// removes the old copies
			if (file_ref_exists(&destination))
			{
				s_file_location old_files[k_font_table_slot_count];
				long old_count = file_search_list_files(0, (s_file_location *)&destination, k_font_table_slot_count,
					(s_file_location *)old_files);
				for (long i = 0; i < old_count; i++)
					file_ref_delete(&old_files[i]);
			}
			else
				file_ref_create_on_disk(&destination);
			// writes the table
			path[0] = 0;
			{
				char name[256];
				font_table_get_name(name, sizeof(name));
				csstrncpy(path, g_font_cache_directory, sizeof(path));
				string_append_suffix(path, name);
			}
			file_ref_clear(&output);
			file_ref_set_name(&output, path);
			async_create_file_blocking((s_file_location *)&output, _async_file_access_write, _async_file_only_if_absent,
				_async_file_flag_sequential_access, _async_category_fonts, &input);
			dword text_size = strlen(text) + 1;
			async_write_queue_task_no_flush(input, text, text_size, 0, _async_category_fonts,
				k_font_waited_read_priority, &bytes_written, &done);
			font_copy_wait(&done);
			async_flush_file_blocking(input, _async_category_fonts);
			async_close_queue_task(input, _async_category_fonts, k_font_waited_read_priority, &done);
			font_copy_wait(&done);
			// copies the fonts
			for (long i = 0; i < count; i++)
			{
				s_file_handle target;

				async_create_file_blocking((s_file_location *)&source_files[i], _async_file_access_read,
					_async_file_open_existing, _async_file_flag_sequential_access, _async_category_fonts, &input);
				result = input.handle != INVALID_HANDLE_VALUE;
				if (!result)
					goto failed;
				async_create_file_blocking((s_file_location *)&destination_files[i], _async_file_access_write,
					_async_file_only_if_absent, _async_file_flag_sequential_access, _async_category_fonts, &target);
				result = target.handle != INVALID_HANDLE_VALUE;
				if (!result)
					goto failed;
				result = async_copy_file(input, target, _async_category_fonts);
				if (!result)
					goto failed;
				async_flush_file_blocking(target, _async_category_fonts);
				async_close_queue_task(input, _async_category_fonts, k_font_waited_read_priority, &done);
				font_copy_wait(&done);
				async_close_queue_task(target, _async_category_fonts, k_font_waited_read_priority, &done);
				font_copy_wait(&done);
			}
			global_preferences_globals.current.font_cache_language = font_table_get_language();
			memcpy(global_preferences_globals.current.font_table_time, &time, sizeof(time));
			global_preferences_globals.dirty = true;
			return result;
		}
	}
failed:
	if (global_preferences_globals.current.font_cache_language != NONE)
	{
		global_preferences_globals.current.font_cache_language = NONE;
		global_preferences_globals.dirty = true;
		global_preferences_flush();
	}
	global_preferences_flush();
	return result;
}

// The task that opens a font file on the first call and reads its header on the next. Returns 1 at the end.
// @retail 0x1222d0
long __stdcall font_header_read_work(s_async_task *task)
{
	s_font_cache_entry *entry = &g_font_loading_storage.entries[task->font_header_load.font_index];
	bool finished = false;

	if (entry->file.handle == INVALID_HANDLE_VALUE)
	{
		char path[256];

		string_format_bounded(path, sizeof(path), "%s%s", g_font_cache_directory, task->font_header_load.name);
		entry->file.handle = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_FLAG_RANDOM_ACCESS, NULL);
		if (entry->file.handle == INVALID_HANDLE_VALUE)
		{
			entry->pending = finished;
			finished = true;
		}
	}
	else
	{
		DWORD bytes_read;

		SetFilePointer(entry->file.handle, k_font_file_header_offset, NULL, FILE_BEGIN);
		ReadFile(entry->file.handle, &entry->header, sizeof(entry->header), &bytes_read, NULL);
		finished = true;
	}
	return finished ? 1 : 0;
}

// Queues the task that opens a font file and reads its header, and waits for it if asked. Only then does it
// check the version of the header: a wrong one makes the next start copy the fonts from the disc again.
// @retail 0x1223a0
void font_header_load(long font_index, char const *name, bool wait)
{
	s_font_cache_entry *entry = &g_font_loading_storage.entries[font_index];
	s_async_task task;

	*(volatile bool *)&entry->pending = true;
	memset(&task, 0, sizeof(task));
	csstrncpy(task.font_header_load.name, name, sizeof(task.font_header_load.name));
	task.font_header_load.font_index = font_index;
	entry->file.handle = INVALID_HANDLE_VALUE;
	entry->task = async_task_submit(wait ? k_font_waited_read_priority : k_font_read_priority, &task,
		_async_category_fonts, font_header_read_work, &entry->done);
	if (wait)
	{
		async_wait_until_done(&entry->done, false);
		if (entry->header.version != k_font_header_version &&
			global_preferences_globals.current.font_cache_language != NONE)
		{
			global_preferences_globals.current.font_cache_language = NONE;
			global_preferences_globals.dirty = true;
			global_preferences_flush();
		}
	}
}

// Gets the header for a file index, waiting if needed. Returns NULL for an out-of-range index or an
// entry with neither pending nor done set. A completed task can still have failed to open the file.
// @retail 0x1224c0
s_font_header *font_get(long font_index)
{
	s_font_cache_entry *entry = &g_font_loading_storage.entries[font_index];
	s_font_header *result = NULL;

	if (font_index >= 0 && font_index < k_maximum_font_count && (entry->done || entry->pending))
	{
		if (!entry->done)
		{
			async_task_set_priority(entry->task, k_font_waited_read_priority);
			async_wait_until_done(&entry->done, false);
		}
		result = &entry->header;
	}
	return result;
}

enum { k_line_spacing_without_font = 10 };

// Gets the height of a line of text in a font of the font table, or a fixed height without the font.
// @retail 0x122540
long font_table_entry_line_spacing(long font)
{
	s_font_header *header = font_get(g_font_index_table[font]);
	long result = k_line_spacing_without_font;

	if (header)
		result = header->leading_height + header->descending_height + header->ascending_height;
	return result;
}

enum { k_last_character_with_kerning = 0xff };

// Finds how many pixels to move the second of two characters for their kerning pair, or 0.
// @retail 0x122570
short font_get_kerning(s_font_header const *header, dword first_character, dword second_character)
{
	short result = 0;

	if (header && first_character && second_character && first_character <= k_last_character_with_kerning &&
		second_character <= k_last_character_with_kerning &&
		(header->kerning_characters[first_character >> 5] & (1 << (first_character & 31))))
	{
		long index = 0;

		do
		{
			if (header->kerning_pairs[index].first_character >= first_character)
			{
				if (header->kerning_pairs[index].first_character == first_character)
				{
					do
					{
						if (header->kerning_pairs[index].second_character >= second_character)
						{
							if (header->kerning_pairs[index].second_character == second_character)
								result = header->kerning_pairs[index].offset;
							break;
						}
						index++;
					}
					while (index < header->kerning_pair_count &&
						header->kerning_pairs[index].first_character == first_character);
				}
				break;
			}
			index++;
		}
		while (index < header->kerning_pair_count);
	}
	return result;
}

/* The low alpha bit is repeated to expand three bits to four above the 12-bit color. */
static inline word font_character_pixel(long alpha, long color)
{
	return (word)((((alpha << 1) | (alpha & 1)) << 12) | color);
}

/* The top two bits of a byte of compressed pixels tell what it stands for: a run of clear or of solid pixels, one pixel
   with an optional run, or two pixels. The last two store three alpha bits per pixel. */
enum e_font_pixel_code
{
	_font_pixels_clear_run = 0,
	_font_pixels_solid_run,
	_font_pixels_one_and_run,
	_font_pixels_two
};

/* a pixel has its alpha in the top four bits and its color in the others */
enum
{
	k_font_pixel_solid = 0xf000,
	k_font_pixel_color_mask = 0xfff
};

// Decodes size bytes to 16-bit pixels and returns the pixel count. A null destination only counts.
// The initial color is white.
// @retail 0x122610
long font_character_decode_pixels(long size, void const *pixels, void *destination)
{
	long remaining = size;
	long count = 0;
	byte const *source = (byte const *)pixels;
	word *output = (word *)destination;
	long color = k_font_pixel_color_mask;

	while (remaining > 0)
	{
		dword code = *source;
		dword type = code >> 6;
		long length;

		if ((long)type > _font_pixels_solid_run)
		{
			if (type != _font_pixels_one_and_run)
			{
				if (output)
				{
					*output++ = font_character_pixel((code >> 3) & 7, color);
					*output++ = font_character_pixel(*source & 7, color);
				}
				count += 2;
				length = 1;
			}
			else
			{
				long run;
				long pixel;

				if (output)
					*output++ = font_character_pixel((code >> 3) & 7, color);
				count++;
				/* Code 0 adds no run. Codes 1, 2 and 3 add 4, 3 and 2 solid pixels.
				   Codes 4, 5, 6 and 7 add 5, 4, 3 and 2 clear pixels. */
				switch (*source & 7)
				{
				case 0:
					run = 0;
					break;
				case 4:
					run = 5;
					pixel = color;
					break;
				case 1:
					run = 4;
					pixel = color | k_font_pixel_solid;
					break;
				case 6:
					run = 3;
					pixel = color;
					break;
				case 2:
					run = 3;
					pixel = color | k_font_pixel_solid;
					break;
				case 3:
					run = 2;
					pixel = color | k_font_pixel_solid;
					break;
				case 5:
					run = 4;
					pixel = color;
					break;
				case 7:
					run = 2;
					pixel = color;
					break;
				default:
					__assume(0);
				}
				if (run > 0 && output)
				{
					for (long i = 0; i < run; i++)
						output[i] = (word)pixel;
					output += run;
				}
				count += run;
				length = 1;
			}
		}
		else
		{
			long run = code & 0x3f;

			/* Runs hold up to 63 pixels. A zero-length clear run introduces a full pixel,
			   high byte first, whose color carries over to subsequent pixels. */
			if (run == 0 && type == _font_pixels_clear_run)
			{
				/* The original reads the high byte through a reference. */
				word high_bits = source[1] << 8;
				word const &high = high_bits;
				word value = source[2] | high;

				color = value & k_font_pixel_color_mask;
				if (output)
					*output++ = (word)value;
				count++;
				length = 3;
			}
			else
			{
				if (output)
				{
					byte alpha = type == _font_pixels_clear_run ? 0 : 7;
					word pixel = font_character_pixel(alpha, color);

					for (long i = 0; i < run; i++)
						output[i] = (word)pixel;
					output += run;
				}
				count += run;
				length = 1;
			}
		}
		remaining -= length;
		source += length;
	}
	return count;
}

s_font_loading_storage g_font_loading_storage;
