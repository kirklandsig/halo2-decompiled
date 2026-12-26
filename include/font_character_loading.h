/* Loading character headers and pixels on demand and predicting which characters text will need. */

#ifndef FONT_CHARACTER_LOADING_H
#define FONT_CHARACTER_LOADING_H

struct s_font_cache_flags;
struct s_font_character_header;
struct s_font_prediction_argument;

/* Moves the loading of the predicted characters on without waiting, and drops a prediction once its
   character is complete. This runs once a frame, and the count of these frames tells which characters
   are in use. */
void __fastcall font_cache_update(void);

/* Looks up a character by font table slot and character code. The create flag allows a new entry. With
   wait set, loading continues until the header is ready. Otherwise an unfinished read returns NONE. */
long __fastcall font_cache_get_character(long font_slot, long character, s_font_cache_flags flags);

/* Requests missing pixels and marks their block in use. Waits only with the wait flag.
   Returns false for NONE or unavailable pixels. */
bool __fastcall font_cache_character_load_pixels(long datum_index, s_font_cache_flags flags);

/* Gets a character's header once both the header and the pixels are loaded, or else NULL. */
s_font_character_header *__fastcall font_cache_get_character_header(
	long font_slot, long character, s_font_cache_flags flags);

/* Waits for the compressed pixels and decodes them to 16-bit pixels. Returns false if loading fails. */
bool __fastcall font_cache_character_copy_pixels(long datum_index, void *destination);

/* The lookup table, character records and predictions have a separate lifetime from the pixels. */
void __fastcall font_cache_initialize(void);
void __fastcall font_cache_dispose(void);

/* Returns an existing cache index by file and character code, or NONE. Starts no reads. */
long __fastcall font_cache_find_character(long file_index, long character);

/* Allocates the compressed pixel buffer, its page allocator and the records for pending reads. */
void __fastcall font_cache_pixels_initialize(void);

/* Frees the allocator and the records. The buffer itself stays allocated. */
void __fastcall font_cache_pixels_dispose(void);

/* Returns true if the header and pixels are ready. Otherwise it requests a retry by font_cache_update
   unless the character is already listed or the prediction pool is full. */
bool __fastcall font_cache_predict_character(
	s_font_prediction_argument font_slot, s_font_prediction_argument character);

#endif
