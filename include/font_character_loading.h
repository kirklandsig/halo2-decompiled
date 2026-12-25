/* The font character cache. */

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
long __fastcall font_cache_get_character(long font_index, long character, s_font_cache_flags flags);

/* Starts to load a character's pixels if they are not in the buffer, and marks them as used. Returns
   whether they are loaded. */
bool __fastcall font_cache_character_load_pixels(long datum_index, s_font_cache_flags flags);

/* Gets a character's header once both the header and the pixels are loaded, or else NULL. */
s_font_character_header *__fastcall font_cache_get_character_header(
	long font_index, long character, s_font_cache_flags flags);

/* Loads a character's pixels, waiting for them, and decodes them to 16 bit pixels at the destination. */
bool __fastcall font_cache_character_copy_pixels(long datum_index, void *destination);

void __fastcall font_cache_initialize(void);
void __fastcall font_cache_dispose(void);
long __fastcall font_cache_find_character(long font_index, long character);
void __fastcall font_cache_pixels_initialize(void);

/* Frees the allocator and the records. The buffer itself stays allocated. */
void __fastcall font_cache_pixels_dispose(void);

/* Returns true if the header and pixels are ready. Otherwise it requests a retry by font_cache_update
   unless the character is already listed or the prediction pool is full. */
bool __fastcall font_cache_predict_character(
	s_font_prediction_argument font_index, s_font_prediction_argument character);

#endif
