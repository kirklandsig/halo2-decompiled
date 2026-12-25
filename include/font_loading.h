/* The fonts that are loaded at startup (src/font_loading.cpp): the header of a font file, the entry of an
   open font file, and the table of the game's fonts. */

#ifndef FONT_LOADING_H
#define FONT_LOADING_H

#include "base_definitions.h"
#include "job_queue.h"

enum
{
	/* the fonts that the font table names, and the room for its text; two slots may name the same file */
	k_font_table_slot_count = 11,
	k_font_table_text_size = 0x800,
	k_unused_font_table_slot = -2,

	/* A font file: the header, then the place of the header of each character, in units of 16 bytes from 0x40400 on,
	   where the characters are. */
	k_font_file_header_offset = 0x200,
	k_font_file_characters_offset = 0x400,
	k_font_file_unit_shift = 4,
	k_font_file_first_character_unit = 0x40400 >> k_font_file_unit_shift,

	/* the reads of the fonts in the asynchronous queue: the category, and the priority without and with somebody who
	   waits */
	k_font_async_category = 7,
	k_font_read_priority = 2,
	k_font_waited_read_priority = 6
};

/* The offset moves the second character by this many pixels when it follows the first. */
struct s_kerning_pair
{
	byte first_character;
	byte second_character;
	short offset;
};

/* The header of a font file, which is at 0x200 in the file. The kerning pairs are in the order of their first
   and then their second character. kerning_characters has a bit for each character that starts a pair. */
struct s_font_header
{
	long version;
	short ascending_height;
	short descending_height;
	short leading_height;
	byte horizontal_inset[0x16];
	long kerning_pair_count;
	s_kerning_pair kerning_pairs[96];
	dword kerning_characters[8];
};

#define k_maximum_font_count 10

/* An open font file, from which src/font_character_loading.cpp reads the characters, and its header. done
   turns true when the task that reads the header has finished. pending is set when that task is queued, and
   cleared again if the file cannot be opened. */
struct s_font_cache_entry
{
	s_font_header header;
	s_file_handle file;
	bool volatile done;
	bool pending;
	long task;
};

/* Each table slot holds a file index or -2 for an unused slot. Identical names share a file index. */
extern long g_font_index_table[k_font_table_slot_count];

/* Gets the header for a file index, waiting if needed. Returns NULL for an out-of-range index or an
   entry with neither pending nor done set. A completed task can still have failed to open the file. */
s_font_header *font_get(long font_index);

#include "font_loading_storage.h"

/* Gets the name of the font table: font_table_<language>.txt if the disc has it, or else font_table.txt.
   The first call finds this out and sets g_font_active_locale to the language, or to 0 for
   font_table.txt. */
char *__fastcall font_table_get_name(char *buffer, long buffer_size);

/* Copies the font table and its fonts anew when the table's time or the language has changed. */
bool __fastcall fonts_copy_to_utility_drive(void);

/* Queues the task that opens a font file and reads its header, and waits for it if asked. Only then does
   it check the version of the header: a wrong one makes the next start copy the fonts from the disc
   again. */
void __fastcall font_header_load(long font_index, char const *name, bool wait);

/* Gets the height of a line of text in a font of the font table, or 10 without the font. */
long __fastcall font_table_entry_line_spacing(long font);

/* Finds how many pixels to move the second of two characters for their kerning pair, or 0. Only characters
   up to 0xff have pairs. */
short __fastcall font_get_kerning(s_font_header const *header, dword first_character, dword second_character);

/* Decodes size bytes to 16-bit pixels and returns the pixel count. */
long __fastcall font_character_decode_pixels(long size, void const *pixels, void *destination);

extern bool g_fonts_loaded;

#endif
