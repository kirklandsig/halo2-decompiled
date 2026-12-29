/* Loads the headers and pixels of font characters on demand, or ahead of time for text that will need them.
   font_slot is a slot of the font table. g_font_index_table (font_loading.h) gives the file_index of its
   font file. Several slots can share one file. */

#ifndef FONT_CHARACTER_LOADING_H
#define FONT_CHARACTER_LOADING_H

#include "base_definitions.h"

/* The wait flag makes the caller wait for reads. The create flag allows a cache miss to add a character. */
struct s_font_cache_flags
{
	dword wait : 1;
	dword create : 1;
};

struct s_font_character_header;
struct s_font_prediction_argument;

/* Advances predicted character reads once per frame without waiting for them. Drops a prediction
   when its header and pixels are ready. Characters used this frame or last are safe from eviction. */
void __fastcall font_cache_update(void);

/* Returns the cache index once the header is ready. create allows a missing entry to be added.
   Returns NONE on a miss without create, when no cache slot is available, or while the header
   is unfinished without wait. Does not request pixels. */
long __fastcall font_cache_get_character(long font_slot, long character, s_font_cache_flags flags);

/* Requests the character's pixels and returns true if their read is complete, even if it was short.
   datum_index is a character cache index. Requests pixels only for a ready header and marks
   their block in use. With wait set, waits for the pixel read. Returns false for NONE or
   unavailable pixels. */
bool __fastcall font_cache_character_load_pixels(long datum_index, s_font_cache_flags flags);

/* Looks up a character and loads what is missing of its header and pixels. Returns the checked header
   once the pixel read finishes, or NULL until then. A short pixel read also counts as finished.
   With wait set, the call waits for the reads. NULL then means that the character is missing and create
   is not set, or that the cache has no room. */
s_font_character_header *__fastcall font_cache_get_character_header(
	long font_slot, long character, s_font_cache_flags flags);

/* Waits for the character's compressed pixels and returns true after decoding them to 16-bit
   pixels at destination. Returns false if the pixels are unavailable. The console does not
   check how many pixels it writes. The PC version also returns false if the header's width
   and height or the decoded data give more than k_font_character_pixel_limit. */
bool __fastcall font_cache_character_copy_pixels(long datum_index, void *destination);
/* The room that the caller has, in pixels. */
enum { k_font_character_pixel_limit = 4096 };

/* Create and free the lookup table, the character records and the predictions. The pixels have a
   lifetime of their own (font_cache_pixels_initialize). */
void __fastcall font_cache_initialize(void);
void __fastcall font_cache_dispose(void);

/* Returns an existing cache index by file and character code, or NONE. Starts no reads. */
long __fastcall font_cache_find_character(long file_index, long character);

/* Allocates the compressed pixel buffer, its page allocator and a pool with one record for each block of
   pixels in the buffer. */
void __fastcall font_cache_pixels_initialize(void);

/* Frees the allocator and the records. The buffer itself stays allocated. */
void __fastcall font_cache_pixels_dispose(void);

/* Requests a character ahead of time and returns true if its header and pixels are ready.
   Otherwise lists it for a retry by font_cache_update, unless it is already listed or the
   prediction pool is full. */
bool __fastcall font_cache_predict_character(
	s_font_prediction_argument font_slot, s_font_prediction_argument character);

#endif
