// @flags /O2 /arch:SSE /Gr
#include "font_loading_storage.h"
/* FONT_LOADING.CPP: the fonts: the font table (font_table[_<language>].txt)
   names up to 11 font files, which are copied from the DVD (d:\maps\fonts\)
   to the utility drive (z:\fonts\) when the language or the files change, and
   whose headers (with the kerning pairs) are read asynchronously into a cache
   of 10 entries. */

#include "unknown_11c920.h"
#include "async.h"
#include "font_loading.h"
#include "language.h"
#include "unknown_120d80.h"
#include <xtl.h>
#include <string.h>
#include <stddef.h>

#define k_font_header_version 0xf0000001

struct s_type_acf665
{
	dword signature;
	word flags;
	short location;
	char path[256];
	byte unknown108[8];
};

char *function_11c9c0(char *buffer, long maximum_count, const char *format, ...);
char const *function_11cb00(long language);
void function_137320(char *path, const char *name);
void function_1373c0(char *path);
bool function_1368f0(s_type_acf665 *file);
char *function_122810(char *string, const char *suffix);
bool function_120ce0(long job, long priority);
void global_preferences_flush(void);


char const *g_4687f0 = "z:\\fonts\\";
char const *g_4687f4 = "d:\\maps\\fonts\\";
long g_4687f8 = NONE;
char const *g_55e718;

long g_4e28f4[11];
bool g_4e3b40;

static inline void csstrncpy(char *destination, char const *source, long size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
}

static inline void function_x454397(s_type_acf665 *reference)
{
	memset(reference, 0, sizeof(*reference));
	reference->signature = 'filo';
	reference->location = NONE;
}

static inline void function_x73bce5(s_type_acf665 *reference, char const *name)
{
	if (reference->flags & 1)
		function_1373c0(reference->path);
	function_137320(reference->path, name);
	reference->flags |= 1;
}

// @retail 0x121570
char *font_table_get_name(char *buffer, long buffer_size)
{
	char name[256];
	s_type_acf665 reference;
	char path[256];
	char const *language;

	name[0] = 0;
	language = function_11cb00(get_current_language());
	if (g_4687f8 != 0)
	{
		csstrncpy(name, "font_table", sizeof(name));
		if (*language)
		{
			function_122810(name, "_");
			function_122810(name, language);
		}
		function_122810(name, ".txt");
		if (g_4687f8 == NONE)
		{
			path[0] = 0;
			csstrncpy(path, g_4687f4, sizeof(path));
			function_122810(path, name);
			function_x454397(&reference);
			function_x73bce5(&reference, path);
			if (function_1368f0(&reference))
				g_4687f8 = get_current_language();
			else
				g_4687f8 = 0;
		}
	}
	if (g_4687f8 == 0)
	{
		csstrncpy(name, "font_table", sizeof(name));
		function_122810(name, ".txt");
	}
	csstrncpy(buffer, name, buffer_size);
	return buffer;
}

// @retail 0x121730
void fonts_get_source_directory(s_type_acf665 *reference)
{
	char directory[256];

	g_55e718 = "d:\\maps\\";
	function_11c9c0(directory, sizeof(directory), "%sfonts\\", "d:\\maps\\");
	function_x454397(reference);
	function_137320(reference->path, directory);
}

bool file_ref_modified_time(s_type_acf665 *file, FILETIME *time);

/* when the font table on the DVD was last written */
// @retail 0x1219b0
bool font_table_get_time(FILETIME *time)
{
	s_type_acf665 directory;
	s_type_acf665 reference;
	char name[256];

	time->dwLowDateTime = 0;
	fonts_get_source_directory(&directory);
	/* the reference without its file handle and position */
	memcpy(&reference, &directory, offsetof(s_type_acf665, unknown108));
	font_table_get_name(name, sizeof(name));
	function_x73bce5(&reference, name);
	return file_ref_modified_time(&reference, time);
}

static inline char *function_xe9ecc4(char *string, char const *delimiters, char **next)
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

struct file_reference_data;
void async_create_file_blocking(file_reference_data const *s_type_acf665, dword access_flags, long disposition, dword file_flags, long category, s_file_handle *file);

/* reads a small text file (the font table) into a string; false when it
   is missing or empty */
// @retail 0x121a40
bool file_read_string(s_type_acf665 const *reference, long size, char *buffer)
{
	bool result = false;
	s_file_handle file;
	long bytes_read = 0;
	bool volatile done;

	async_create_file_blocking((file_reference_data const *)reference, 1, 0, 4, 7, &file);
	if (file.handle != (void *)NONE)
	{
		function_1a0f10(file, buffer, size, 0, 7, 6, (dword *)&bytes_read, &done);
		function_120d50(&done, false);
		function_1a1550(file, 7, 6, &done);
		function_120d50(&done, false);
		buffer[bytes_read > size - 1 ? size - 1 : bytes_read] = 0;
		result = bytes_read != 0;
	}
	return result;
}

/* the font files a font table names (up to 11, each once), in the given
   directory; returns how many it names */
// @retail 0x121790
long font_table_parse(char const *text, s_type_acf665 const *directory, s_type_acf665 *files, long maximum_count)
{
	long count = 0;
	char *names[11];
	char *next;
	char buffer[0x800];
	char *token;

	strncpy(buffer, text, sizeof(buffer));
	buffer[sizeof(buffer) - 1] = 0;
	for (token = function_xe9ecc4(buffer, "\t\n\r ", &next); token; token = function_xe9ecc4(next, "\t\n\r ", &next))
	{
		bool found = false;

		for (long i = 0; i < (count > 11 ? 11 : count); i++)
		{
			csstrnlwr(token, 256);
			if (!strcmp(names[i], token))
			{
				found = true;
			}
		}
		if (!found && count < 11)
		{
			names[count] = token;
			if (count < maximum_count)
			{
				s_type_acf665 *file = &files[count];

				memcpy(file, directory, 0x108);
				if (file->flags & 1)
				{
					function_1373c0(file->path);
				}
				file_path_add_name_inline(file->path, token);
				file->flags |= 1;
			}
			count++;
		}
	}
	return count;
}

long function_136770(dword flags, file_reference_data *directory, long maximum_count, file_reference_data *files);
bool function_1367d0(s_type_acf665 *file);
bool file_ref_delete(s_type_acf665 *file);

static inline void font_copy_wait(bool volatile *done)
{
	if (!*done)
		while (!*done)
			SwitchToThread();
}

static __forceinline long font_table_language_121b00(void)
{
	if (g_4687f8 == NONE)
	{
		char name[256];
		font_table_get_name(name, sizeof(name));
	}
	return g_4687f8;
}

// score 4 (was 4): the three font file arrays sit in the frame in another
// order: retail puts the old directory's files first, then the source's,
// ours puts the source's first and the old ones in the middle.
// b14F (11-17) walk against retail, fast build on r847: the instructions match; the 4 differing lines are only the
// three arrays' frame offsets (retail 0x121c5e, 0x121ca3, 0x121e4d: old 0xf70, source 0x1b20, destination 0x26d0).
// Declaration order and scope of the arrays, the delete loop's spelling and the parse order change nothing. Only an
// extra use of the old array in the pointer loop `old_file < old_files + old_count` (score 227) moves it first, with
// different loop code.
// source file address from the record byte displacement 4; destination file address from the record byte
// displacement 4; shared per-file byte displacement for both copy lists 4; shared advancing record
// displacement with the ordinal bound 6; single copy displacement bounded by the parsed byte extent 281; old-
// file deletion by bounded record displacement 252; separate old-list and paired copy-list byte displacements
// 252; copy result formed after the two guarded opens 178. The indexed byte forms tie at four and leave the
// same slot exchange. The advancing displacement gains no slot and adds two differences. The extent bounds
// and joined copy result regress. Opening executable source restored.
// Matched in a full build with stand-in SDK headers (was 4): the language read with its lazy name load is one
// file-local helper used at both sites, and the name buffer of the path lives in its own block.
// @retail 0x121b00
bool function_121b00(void)
{
	s_type_acf665 source;
	s_type_acf665 destination;
	s_type_acf665 table;
	s_type_acf665 output;
	s_type_acf665 source_files[11];
	s_type_acf665 destination_files[11];
	char path[256];
	char table_name[256];
	char text[0x800];
	FILETIME time;
	FILETIME saved_time;
	bool done;
	s_file_handle input;
	dword bytes_written;
	bool result;
	fonts_get_source_directory(&source);
	function_x454397(&destination);
	function_137320(destination.path, g_4687f0);
	memcpy(&table, &source, 0x108);
	font_table_get_name(table_name, sizeof(table_name));
	function_x73bce5(&table, table_name);
	result = font_table_get_time(&time);
	if (result)
	{
		{
			long language = global_preferences_globals.current.unknown1c;
			memcpy(&saved_time, global_preferences_globals.current.unknown24, sizeof(saved_time));
			if (CompareFileTime(&saved_time, &time) == 0)
			{
				if (language == font_table_language_121b00()) return result;
			}
		}
		if (global_preferences_globals.current.unknown1c != NONE)
		{
			global_preferences_globals.current.unknown1c = NONE;
			global_preferences_globals.dirty = true;
			global_preferences_flush();
		}
		global_preferences_flush();
		result = file_read_string(&table, sizeof(text), text);
		if (result)
		{
			long count = font_table_parse(text, &source, source_files, 11);
			font_table_parse(text, &destination, destination_files, 11);
			if (function_1368f0(&destination))
			{
				s_type_acf665 old_files[11];
				long old_count = function_136770(0, (file_reference_data *)&destination, 11, (file_reference_data *)old_files);
				for (long i = 0; i < old_count; i++) file_ref_delete(&old_files[i]);
			}
			else function_1367d0(&destination);
			path[0] = 0;
			{
				char name[256];
				font_table_get_name(name, sizeof(name));
				csstrncpy(path, g_4687f0, sizeof(path));
				function_122810(path, name);
			}
			function_x454397(&output);
			function_x73bce5(&output, path);
			async_create_file_blocking((file_reference_data *)&output, 2, 2, 4, 7, &input);
			dword text_size = strlen(text) + 1;
			s_file_write_flags write_flags(0);
			function_1a1050(input, text, text_size, 0, write_flags, 7, 6, &bytes_written, &done);
			font_copy_wait(&done);
			async_flush_file_blocking(input, 7);
			function_1a1550(input, 7, 6, &done);
			font_copy_wait(&done);
			for (long i = 0; i < count; i++)
			{
				s_file_handle target;

				async_create_file_blocking((file_reference_data *)&source_files[i], 1, 0, 4, 7, &input);
				result = input.handle != INVALID_HANDLE_VALUE;
				if (!result) goto failed;
				async_create_file_blocking((file_reference_data *)&destination_files[i], 2, 2, 4, 7, &target);
				result = target.handle != INVALID_HANDLE_VALUE;
				if (!result) goto failed;
				result = async_copy_file(input, target, 7);
				if (!result) goto failed;
				async_flush_file_blocking(target, 7);
				function_1a1550(input, 7, 6, &done);
				font_copy_wait(&done);
				function_1a1550(target, 7, 6, &done);
				font_copy_wait(&done);
			}
			global_preferences_globals.current.unknown1c = font_table_language_121b00();
			memcpy(global_preferences_globals.current.unknown24, &time, sizeof(time));
			global_preferences_globals.dirty = true;
			return result;
		}
	}
failed:
	if (global_preferences_globals.current.unknown1c != NONE)
	{
		global_preferences_globals.current.unknown1c = NONE;
		global_preferences_globals.dirty = true;
		global_preferences_flush();
	}
	global_preferences_flush();
	return result;
}

// @retail 0x1222d0
long __stdcall function_1222d0(s_async_task *task)
{
	s_font_cache_entry *entry = &g_4e2920[task->function_1223a0.font_index];
	bool finished = false;

	if (entry->file.handle == INVALID_HANDLE_VALUE)
	{
		char path[256];

		function_11c9c0(path, sizeof(path), "%s%s", g_4687f0, task->function_1223a0.name);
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

		SetFilePointer(entry->file.handle, 0x200, NULL, FILE_BEGIN);
		ReadFile(entry->file.handle, &entry->header, sizeof(entry->header), &bytes_read, NULL);
		finished = true;
	}
	return finished ? 1 : 0;
}

// @retail 0x1223a0
void function_1223a0(long font_index, char const *name, bool wait)
{
	s_font_cache_entry *entry = &g_4e2920[font_index];
	s_async_task task;

	*(volatile bool *)&entry->pending = true;
	memset(&task, 0, sizeof(task));
	csstrncpy(task.function_1223a0.name, name, sizeof(task.function_1223a0.name));
	task.function_1223a0.font_index = font_index;
	entry->file.handle = INVALID_HANDLE_VALUE;
	entry->task = function_120ba0(wait ? 6 : 2, &task, 7, function_1222d0, &entry->done);
	if (wait)
	{
		function_120d50(&entry->done, false);
		if (entry->header.version != k_font_header_version && global_preferences_globals.current.unknown1c != NONE)
		{
			global_preferences_globals.current.unknown1c = NONE;
			global_preferences_globals.dirty = true;
			global_preferences_flush();
		}
	}
}

// @retail 0x1224c0
s_font_header *font_get(long font_index)
{
	s_font_cache_entry *entry = &g_4e2920[font_index];
	s_font_header *result = NULL;

	if (font_index >= 0 && font_index < k_maximum_font_count && (entry->done || entry->pending))
	{
		if (!entry->done)
		{
			function_120ce0(entry->task, 6);
			function_120d50(&entry->done, false);
		}
		result = &entry->header;
	}
	return result;
}

// @retail 0x122540
long function_122540(long font)
{
	s_font_header *header = font_get(g_4e28f4[font]);
	long result = 10;

	if (header)
		result = header->leading_height + header->descending_height + header->ascending_height;
	return result;
}

// @retail 0x122570
short function_122570(s_font_header const *header, dword first_character, dword second_character)
{
	short result = 0;

	if (header && first_character && second_character && first_character <= 0xff && second_character <= 0xff &&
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
					while (index < header->kerning_pair_count && header->kerning_pairs[index].first_character == first_character);
				}
				break;
			}
			index++;
		}
		while (index < header->kerning_pair_count);
	}
	return result;
}

/* a pixel of a character: 3 bits of alpha (widened to 4) over a 12 bit
   color */
static inline word font_character_pixel(long alpha, long color)
{
	return (word)((((alpha << 1) | (alpha & 1)) << 12) | color);
}

/* decodes a character's run-length coded pixels to 16 bit pixels; returns
   how many pixels there are (with no destination it only counts them) */
// The literal pixel joins a 16-bit low byte and the shifted high byte with a separate `or` (0x122744: movzx ax,
// [edi+2]; xor ecx, ecx; mov ch, [edi+1]; or eax, ecx): the high part is read through a const reference so the two
// byte loads are not combined into one register, and each arm sets its own length (retail keeps the arms' tails
// apart).
// @retail 0x122610
long function_122610(long size, void const *pixels, void *destination)
{
	long remaining = size;
	long count = 0;
	byte const *source = (byte const *)pixels;
	word *output = (word *)destination;
	long color = 0xfff;

	while (remaining > 0)
	{
		dword code = *source;
		dword type = code >> 6;
		long length;

		if ((long)type > 1)
		{
			if (type != 2)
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
					pixel = color | 0xf000;
					break;
				case 6:
					run = 3;
					pixel = color;
					break;
				case 2:
					run = 3;
					pixel = color | 0xf000;
					break;
				case 3:
					run = 2;
					pixel = color | 0xf000;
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

			if (run == 0 && type == 0)
			{
				word high_bits = source[1] << 8;
				word const &high = high_bits;
				word value = source[2] | high;

				color = value & 0xfff;
				if (output)
					*output++ = (word)value;
				count++;
				length = 3;
			}
			else
			{
				if (output)
				{
					byte alpha = type == 0 ? 0 : 7;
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
