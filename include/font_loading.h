/* The fonts that are loaded at startup (src/font_loading.cpp): the header of a font file, the entry of an
   open font file, and the table of the game's fonts. */

#ifndef FONT_LOADING_H
#define FONT_LOADING_H

#include "base_definitions.h"
#include "job_queue.h"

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
extern long g_font_index_table[11];

/* Gets the header for a file index, waiting if needed. Returns NULL for an out-of-range index or an
   entry with neither pending nor done set. A completed task can still have failed to open the file. */
s_font_header *font_get(long font_index);

#include "font_loading_storage.h"
#endif
