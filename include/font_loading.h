/* Loads fonts through the font table, manages their copies on the utility drive and decodes
   character pixels. The table maps text styles to files. Each file supplies line heights,
   kerning pairs and the locations of its characters. */

#ifndef FONT_LOADING_H
#define FONT_LOADING_H

#include "base_definitions.h"
#include "job_queue.h"
#include "layout_checks.h"

#define k_maximum_font_count 10


enum
{
	/* Several slots may name the same file. At most k_maximum_font_count distinct files fit. */
	k_font_table_slot_count = 11,
	k_font_table_text_size = 0x800,
	k_unused_font_table_slot = -2,

	/* The layout of a font file. At k_font_file_characters_offset lies a table with a long for each character.
	   It gives the position of the character's own header in 16-byte units from 0x40400. */
	k_font_file_header_offset = 0x200,
	k_font_file_characters_offset = 0x400,
	k_font_file_unit_shift = 4,
	k_font_file_first_character_unit = 0x40400 >> k_font_file_unit_shift,

	k_font_kerning_pair_limit = 96,
	k_font_kerning_mask_words = 8,

	/* Waiting for a font read raises its priority. */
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

/* The header at k_font_file_header_offset gives the line heights in pixels: ascending_height above the
   baseline, descending_height below it and leading_height as the gap between two lines. Kerning pairs are
   sorted by first character, then second. kerning_characters has a bit for each character
   that starts a pair. */
struct s_font_header
{
	long version;
	short ascending_height;
	short descending_height;
	short leading_height;
	short horizontal_inset;        /* pixels between the edge of a line and text aligned to it */
	byte unknown0c[0x20 - 0x0c];
	long kerning_pair_count;
	s_kerning_pair kerning_pairs[k_font_kerning_pair_limit];
	dword kerning_characters[k_font_kerning_mask_words];
};
CHECK_OFFSET(s_font_header, horizontal_inset, 0xa);
CHECK_OFFSET(s_font_header, kerning_pair_count, 0x20);
CHECK_SIZE(s_font_header, 0x1c4);

/* The loader keeps one entry per file. Queueing sets is_requested and a failed open clears it.
   done marks task completion, even on failure. */
struct s_font_cache_entry
{
	s_font_header header;
	s_file_handle file;
	bool volatile done;
	bool is_requested;
	long task;
};

/* The storage array needs the complete entry type above. */
#include "font_loading_storage.h"

/* Set after the first attempt to load the table, even if the table read failed. */
extern bool g_font_table_load_attempted;

/* Each slot holds a file index or k_unused_font_table_slot. Identical names share a file index. */
extern long g_font_index_table[k_font_table_slot_count];

/* Gets the header for a file index, waiting if needed. Returns NULL for an out-of-range index or an
   entry with neither is_requested nor done set. A completed task can still have failed to open the file. */
s_font_header *font_get(long file_index);

/* Returns buffer with font_table_<language>.txt, or font_table.txt for English or a missing
   translation. The first call checks the disc and remembers the choice. buffer_size is in bytes. */
char *__fastcall font_table_get_name(char *buffer, long buffer_size);

/* Copies the font table and its fonts from the disc to the utility drive if the table's timestamp
   or language differs from the saved preferences. A match skips the check of the cached files.
   Returns true on a match or if every font copy reports success.
   Returns false on a missing timestamp, table read failure, failed font open or reported
   copy failure. A short write can count as a successful copy. The table write itself is unchecked. */
bool __fastcall fonts_copy_to_utility_drive(void);

/* Queues the file open and header read. Only a waiting caller checks the version.
   A mismatch forces a fresh copy from disc at the next start. */
void __fastcall font_header_load(long file_index, char const *name, bool wait);

/* Returns ascent plus descent plus leading in pixels, or 10 without a font header. */
long __fastcall font_table_entry_line_spacing(long font_slot);

/* Finds how many pixels to move the second of two characters for their kerning pair, or 0. Only characters
   from 1 through 0xff have pairs. */
short __fastcall font_get_kerning(s_font_header const *header, dword first_character, dword second_character);

/* Decodes size bytes to 16-bit pixels and returns the pixel count. The high four bits hold alpha
   and the low twelve hold color, initially white. A NULL destination only counts. */
long __fastcall font_character_decode_pixels(long size, void const *pixels, void *destination);

#endif
