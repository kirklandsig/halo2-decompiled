// @flags /O2 /arch:SSE /Gr
/* Loads the game's fonts and decodes character pixels for the font cache. Start at fonts_initialize in
   font_table_startup.cpp. The font table is a text file on the disc that names the font file of each text style.
   A change in its timestamp or in the selected table's language calls for a fresh copy of the table and the fonts
   from disc to the utility drive (z:, room on the hard disk for copies). Background reads load the
   font headers and their kerning pairs (how far to move the second of two characters). */

#include "font_loading_storage.h"
#include "base_definitions.h"
#include "async.h"
#include "async_write.h"
#include "font_loading.h"
#include "language.h"
#include "saved_preferences.h"
#include "string_format.h"
#include "file_search.h"
#include "string_append.h"
#include "font_table_startup.h"
#include "async_file_tasks.h"
#include "files.h"
#include <xtl.h>
#include <string.h>
#include <stddef.h>

#define k_font_header_version 0xf0000001

enum
{
	k_file_search_files_only = 0,
	k_line_spacing_without_font = 10,
	k_last_character_with_kerning = 0xff,
	k_kerning_word_shift = 5,
	k_kerning_bit_mask = 31
};

extern long g_language_of_font_table;
char const *g_font_maps_directory;

long g_font_index_table[k_font_table_slot_count];
bool g_font_table_load_attempted;

// Copies a name and terminates it even if it fills the buffer.
static inline void string_copy_bounded(char *destination, char const *source, long size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
}

// Initializes a file reference with no location or path.
static inline void file_ref_clear(s_file_location *reference)
{
	memset(reference, 0, sizeof(*reference));
	reference->signature = FILE_REFERENCE_SIGNATURE;
	reference->location = NONE;
}

// Appends a file name to a directory or replaces the file name already there.
static inline void file_ref_set_name(s_file_location *reference, char const *name)
{
	if (reference->flags & _file_reference_flag_is_file)
		file_path_string_cut_last_part(reference->path);
	file_path_append_name(reference->path, name);
	reference->flags |= _file_reference_flag_is_file;
}

// Gets the font table's file name. Checks the disc once for font_table_<language>.txt.
// English and missing translations use font_table.txt.
// @retail 0x121570
char *font_table_get_name(char *buffer, long buffer_size)
{
	char name[k_file_path_capacity];
	s_file_location reference;
	char path[k_file_path_capacity];
	char const *language;

	name[0] = 0;
	language = language_get_code(get_current_language());
	if (g_language_of_font_table != _language_english)
	{
		string_copy_bounded(name, "font_table", sizeof(name));
		if (*language)
		{
			string_append_suffix(name, "_");
			string_append_suffix(name, language);
		}
		string_append_suffix(name, ".txt");
		if (g_language_of_font_table == NONE)
		{
			path[0] = 0;
			string_copy_bounded(path, g_font_disc_directory, sizeof(path));
			string_append_suffix(path, name);
			file_ref_clear(&reference);
			file_ref_set_name(&reference, path);
			if (file_ref_exists(&reference))
				g_language_of_font_table = get_current_language();
			else
				g_language_of_font_table = _language_english;
		}
	}
	if (g_language_of_font_table == _language_english)
	{
		string_copy_bounded(name, "font_table", sizeof(name));
		string_append_suffix(name, ".txt");
	}
	string_copy_bounded(buffer, name, buffer_size);
	return buffer;
}

// Makes a reference to the directory of the fonts on the disc.
// @retail 0x121730
void fonts_get_source_directory(s_file_location *reference)
{
	char directory[k_file_path_capacity];

	g_font_maps_directory = "d:\\maps\\";
	string_format_bounded(directory, sizeof(directory), "%sfonts\\", "d:\\maps\\");
	file_ref_clear(reference);
	file_path_append_name(reference->path, directory);
}

/* Returns true if it obtains the last write time of the font table on the disc. */
// @retail 0x1219b0
bool font_table_get_time(FILETIME *time)
{
	s_file_location directory;
	s_file_location reference;
	char name[k_file_path_capacity];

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

// Folds only ASCII capitals so file names can be compared byte by byte.
static inline void lowercase_ascii(char *string, dword size)
{
	for (char *c = string; *c && size-- > 0; c++)
	{
		char character = *c;

		if (character >= 'A' && character <= 'Z')
			character += 'a' - 'A';
		*c = character;
	}
}

// Appends a name to a path, inserting a backslash if needed.
// The table parser inlines this operation where other callers use file_path_append_name.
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
		strncpy(end, name, k_file_path_capacity - length);
		path[k_file_path_capacity - 1] = 0;
	}
}

/* Reads a small text file and returns true if it reads at least one byte.
   The string holds at most size - 1 characters. A missing or empty file gives false. */
// @retail 0x121a40
bool file_read_string(s_file_location const *reference, long size, char *buffer)
{
	bool result = false;
	s_file_handle file;
	long bytes_read = 0;
	bool volatile done;

	async_create_file_blocking(reference, _async_file_access_read, _async_file_open_existing,
		_async_file_flag_sequential_access, _async_category_fonts, &file);
	if (file.handle != INVALID_HANDLE_VALUE)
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

/* Splits the text of a font table into file names and makes a reference in directory for each distinct name.
   Returns the number of distinct names, at most k_font_table_slot_count. Writes at most maximum_count
   references to files. The first name keeps its case. Later names are lowercased before comparison.
   The original table text stays intact for the copy to the utility drive. */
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
			lowercase_ascii(token, k_file_path_capacity);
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

/* Gives the processor to other threads until a file task is done. */
static inline void font_copy_wait(bool volatile *done)
{
	if (!*done)
		while (!*done)
			SwitchToThread();
}

// Returns the language of the font table in use: English if the disc has no table for the current language.
// The first call checks the disc.
static __forceinline long font_table_get_language(void)
{
	if (g_language_of_font_table == NONE)
	{
		char name[k_file_path_capacity];
		font_table_get_name(name, sizeof(name));
	}
	return g_language_of_font_table;
}

// Copies the font table and its fonts from the disc to the utility drive if the table's time or language
// differs from the saved preferences. A match skips the copy without checking the files on the utility drive.
// Returns true on a match or if every font copy reports success. A fresh copy first deletes up to 11 files
// from the cache directory, regardless of name. Clearing the saved language makes an interrupted
// copy retry at startup. Failure to read the table's time or text or to open a font returns false.
// A reported font copy failure also returns false. A short write can count as a successful copy.
// Whether the table was written is not checked.
// @retail 0x121b00
bool fonts_copy_to_utility_drive(void)
{
	s_file_location source;
	s_file_location destination;
	s_file_location table;
	s_file_location output;
	s_file_location source_files[k_font_table_slot_count];
	s_file_location destination_files[k_font_table_slot_count];
	char path[k_file_path_capacity];
	char table_name[k_file_path_capacity];
	char text[k_font_table_text_size];
	FILETIME time;
	FILETIME saved_time;
	bool done;
	s_file_handle table_or_source;
	dword bytes_written;
	bool result;

	// Find the source table and its timestamp before touching the cache.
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
			// A matching timestamp alone cannot distinguish two language tables.
			long language = global_preferences_globals.current.font_cache_language;
			memcpy(&saved_time, global_preferences_globals.current.font_table_time, sizeof(saved_time));
			if (CompareFileTime(&saved_time, &time) == 0)
			{
				if (language == font_table_get_language())
					return result;
			}
		}

		// Mark the cache incomplete on disk before replacing any file.
		if (global_preferences_globals.current.font_cache_language != NONE)
		{
			global_preferences_globals.current.font_cache_language = NONE;
			global_preferences_globals.dirty = true;
			global_preferences_flush();
		}
		global_preferences_flush();

		// Parse the same names relative to each drive so the two lists line up.
		result = file_read_string(&table, sizeof(text), text);
		if (result)
		{
			long count = font_table_parse(text, &source, source_files, k_font_table_slot_count);
			font_table_parse(text, &destination, destination_files, k_font_table_slot_count);

			// Delete old files or create the directory. The copies of the table and the fonts are opened
			// with _async_file_only_if_absent, which fails if the file exists.
			if (file_ref_exists(&destination))
			{
				s_file_location old_files[k_font_table_slot_count];
				long old_count = file_search_list_files(k_file_search_files_only, &destination,
					k_font_table_slot_count, old_files);
				for (long i = 0; i < old_count; i++)
					file_ref_delete(&old_files[i]);
			}
			else
				file_ref_create_on_disk(&destination);

			// Write the table with its terminating zero.
			path[0] = 0;
			{
				char name[k_file_path_capacity];
				font_table_get_name(name, sizeof(name));
				string_copy_bounded(path, g_font_cache_directory, sizeof(path));
				string_append_suffix(path, name);
			}
			file_ref_clear(&output);
			file_ref_set_name(&output, path);
			async_create_file_blocking(&output, _async_file_access_write, _async_file_only_if_absent,
				_async_file_flag_sequential_access, _async_category_fonts, &table_or_source);
			dword text_size = strlen(text) + 1;
			async_write_queue_task_no_flush(table_or_source, text, text_size, 0, _async_category_fonts,
				k_font_waited_read_priority, &bytes_written, &done);
			font_copy_wait(&done);
			async_flush_file_blocking(table_or_source, _async_category_fonts);
			async_close_queue_task(table_or_source, _async_category_fonts, k_font_waited_read_priority, &done);
			font_copy_wait(&done);

			// Finish each font before opening the next one.
			for (long i = 0; i < count; i++)
			{
				s_file_handle target;

				async_create_file_blocking(&source_files[i], _async_file_access_read,
					_async_file_open_existing, _async_file_flag_sequential_access, _async_category_fonts, &table_or_source);
				result = table_or_source.handle != INVALID_HANDLE_VALUE;
				if (!result)
					goto failed;
				async_create_file_blocking(&destination_files[i], _async_file_access_write,
					_async_file_only_if_absent, _async_file_flag_sequential_access, _async_category_fonts, &target);
				result = target.handle != INVALID_HANDLE_VALUE;
				if (!result)
					goto failed;
				result = async_copy_file(table_or_source, target, _async_category_fonts);
				if (!result)
					goto failed;
				async_flush_file_blocking(target, _async_category_fonts);
				async_close_queue_task(table_or_source, _async_category_fonts, k_font_waited_read_priority, &done);
				font_copy_wait(&done);
				async_close_queue_task(target, _async_category_fonts, k_font_waited_read_priority, &done);
				font_copy_wait(&done);
			}

			// Record the language and timestamp for the next preferences write.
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

// Opens the font on the first call and reads the header on the second.
// Returns _async_callback_continue only after a successful open. All other calls finish the task.
// @retail 0x1222d0
long __stdcall font_header_read_work(s_async_task *task)
{
	s_font_cache_entry *entry = &g_font_loading_storage.entries[task->font_header_load.font_index];
	bool finished = false;

	if (entry->file.handle == INVALID_HANDLE_VALUE)
	{
		char path[k_file_path_capacity];

		string_format_bounded(path, sizeof(path), "%s%s", g_font_cache_directory, task->font_header_load.name);
		entry->file.handle = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_FLAG_RANDOM_ACCESS, NULL);
		if (entry->file.handle == INVALID_HANDLE_VALUE)
		{
			entry->is_requested = finished;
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
	return finished ? _async_callback_complete : _async_callback_continue;
}

// Queues a task to open a font file and read its header, and waits for it if asked.
// Only a caller that waits checks the header version. A mismatch forces a fresh copy at the next start.
// @retail 0x1223a0
void font_header_load(long file_index, char const *name, bool wait)
{
	s_font_cache_entry *entry = &g_font_loading_storage.entries[file_index];
	s_async_task task;

	// is_requested is set before task setup to match the original's code.
	// A failed open clears it. Reading the header leaves it set.
	*(volatile bool *)&entry->is_requested = true;
	memset(&task, 0, sizeof(task));
	string_copy_bounded(task.font_header_load.name, name, sizeof(task.font_header_load.name));
	task.font_header_load.font_index = file_index;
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
// entry with neither is_requested nor done set. A completed task can still have failed to open the file.
// @retail 0x1224c0
s_font_header *font_get(long file_index)
{
	s_font_cache_entry *entry = &g_font_loading_storage.entries[file_index];
	s_font_header *result = NULL;

	if (file_index >= 0 && file_index < k_maximum_font_count && (entry->done || entry->is_requested))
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

// Gets the height of a line of text in a font of the font table, or a fixed height if font_get returns NULL.
// @retail 0x122540
long font_table_entry_line_spacing(long font_slot)
{
	s_font_header *header = font_get(g_font_index_table[font_slot]);
	long result = k_line_spacing_without_font;

	if (header)
		result = header->leading_height + header->descending_height + header->ascending_height;
	return result;
}

// Finds how many pixels to move the second of two characters for their kerning pair, or 0.
// @retail 0x122570
short font_get_kerning(s_font_header const *header, dword first_character, dword second_character)
{
	short result = 0;

	if (header && first_character && second_character && first_character <= k_last_character_with_kerning &&
		second_character <= k_last_character_with_kerning &&
		(header->kerning_characters[first_character >> k_kerning_word_shift] & (1 << (first_character & k_kerning_bit_mask))))
	{
		// The bit test rules out absent first characters. Pairs are sorted by first character,
		// then by second, so each search stops as soon as it passes its target.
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

// Character pixels use one-byte codes. A zero-length clear run has two more bytes for a literal pixel.
// Each code uses two bits for the format and six for a run length or two three-bit fields.
enum
{
	k_font_pixel_type_shift = 6,
	k_font_run_length_mask = 0x3f,
	k_font_first_alpha_shift = 3,
	k_font_alpha_mask = 7,
	k_font_short_run_mask = 7,
	k_font_pixel_alpha_shift = 12,
	k_font_pixel_solid = 0xf000,
	k_font_pixel_color_mask = 0xfff
};

/* Packs a three-bit opacity and a 12-bit color into a 16-bit pixel.
   Repeats the low alpha bit to expand the opacity to four bits above the color. */
static inline word font_character_pixel(long alpha, long color)
{
	return (word)((((alpha << 1) | (alpha & 1)) << k_font_pixel_alpha_shift) | color);
}

/* The top two bits select a run, one pixel followed by an optional run, or two pixels.
   A zero-length clear run introduces a literal 16-bit pixel and changes the current color. */
enum e_font_pixel_code
{
	_font_pixels_clear_run = 0,
	_font_pixels_solid_run,
	_font_pixels_one_and_run,
	_font_pixels_two
};

// The low three bits after a single alpha describe the pixels that follow it.
enum e_font_short_run
{
	_font_run_none = 0,
	_font_run_four_solid,
	_font_run_three_solid,
	_font_run_two_solid,
	_font_run_five_clear,
	_font_run_four_clear,
	_font_run_three_clear,
	_font_run_two_clear
};

// Decodes size bytes to 16-bit pixels and returns the pixel count. A null destination only counts.
// The initial color is white. A three-bit alpha of zero is clear and all bits set means opaque.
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
		dword type = code >> k_font_pixel_type_shift;
		long code_bytes;

		// The high bit gives the first pixel its own opacity.
		if ((long)type > _font_pixels_solid_run)
		{
			if (type != _font_pixels_one_and_run)
			{
				// Both pixels use the current color, each with its own alpha.
				if (output)
				{
					*output++ = font_character_pixel((code >> k_font_first_alpha_shift) & k_font_alpha_mask, color);
					*output++ = font_character_pixel(*source & k_font_alpha_mask, color);
				}
				count += 2;
				code_bytes = 1;
			}
			else
			{
				long run;
				long pixel;

				if (output)
					*output++ = font_character_pixel((code >> k_font_first_alpha_shift) & k_font_alpha_mask, color);
				count++;

				// One pixel sets its own alpha. The optional run is entirely solid or clear.
				switch (*source & k_font_short_run_mask)
				{
				case _font_run_none:
					run = 0;
					break;
				case _font_run_five_clear:
					run = 5;
					pixel = color;
					break;
				case _font_run_four_solid:
					run = 4;
					pixel = color | k_font_pixel_solid;
					break;
				case _font_run_three_clear:
					run = 3;
					pixel = color;
					break;
				case _font_run_three_solid:
					run = 3;
					pixel = color | k_font_pixel_solid;
					break;
				case _font_run_two_solid:
					run = 2;
					pixel = color | k_font_pixel_solid;
					break;
				case _font_run_four_clear:
					run = 4;
					pixel = color;
					break;
				case _font_run_two_clear:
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
				code_bytes = 1;
			}
		}
		else
		{
			long run = code & k_font_run_length_mask;

			/* Runs hold up to 63 pixels. A zero-length clear run introduces a full pixel,
			   high byte first, whose color carries over to subsequent pixels. */
			if (run == 0 && type == _font_pixels_clear_run)
			{
				/* The original reads the high byte through a reference. */
				word high_bits = source[1] << 8;
				word const &high = high_bits;
				word literal_pixel = source[2] | high;

				color = literal_pixel & k_font_pixel_color_mask;
				if (output)
					*output++ = (word)literal_pixel;
				count++;
				code_bytes = 1 + (long)sizeof(word);
			}
			else
			{
				// An ordinary run repeats the current color without changing it.
				if (output)
				{
					byte alpha = type == _font_pixels_clear_run ? 0 : k_font_alpha_mask;
					word pixel = font_character_pixel(alpha, color);

					for (long i = 0; i < run; i++)
						output[i] = (word)pixel;
					output += run;
				}
				count += run;
				code_bytes = 1;
			}
		}
		remaining -= code_bytes;
		source += code_bytes;
	}
	return count;
}

s_font_loading_storage g_font_loading_storage;
