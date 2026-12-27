// A letter of a font. The game unpacks it into room for 4,096 dots before it takes it over into the picture that holds
// all letters in use. The font file says how large the letter is, up to 128 by 128, and its packed dots can be more still.
// @with src/render_device.cpp

#include "../../../src/font_loading.cpp"
#include "../../../src/font_character_loading.cpp"
#include "../../../include/bitmap_texture_fetch.h"
#include "../../../include/bitmap_sequences.h"
#include "../network_limits/limits.h"

void __stdcall font_render_cache_add_character(long character_index);

enum { ROOM = 4096, SIDE = k_glyph_bitmap_size, DOT = 0xffff, NO_DOT = 0x0fff };

extern real const g_real_math_two_pi = 6.2831855f;     /* read when the program starts */
long g_texture_cache_frame_index;

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }

static word *picture;
void WINAPI D3DTexture_LockRect(D3DTexture *, UINT, D3DLOCKED_RECT *locked, void const *, DWORD)
{
	locked->Pitch = SIDE * sizeof(word);
	locked->pBits = picture;
}

static s_font_character *letter;

/* Packs a letter of so many full dots into its cache. */
static void letter_of(short width, short height, long dots)
{
	byte *packed = g_font_cache_pixel_buffer;

	for (; dots > 0; dots -= k_font_run_length_mask)
		*packed++ = (byte)(_font_pixels_solid_run << k_font_pixel_type_shift |
			(dots < k_font_run_length_mask ? dots : k_font_run_length_mask));
	letter->header.width = width;
	letter->header.height = height;
	letter->header.pixels_size = (word)(packed - g_font_cache_pixel_buffer);
	letter->render_index = NONE;
	g_glyph_cache.cursor.pair = g_glyph_cache.oldest = 0;
	g_glyph_cache.cursor.fields.x = g_glyph_cache.y = 1;
	g_glyph_cache.line_height = 0;
	for (long i = 0; i < SIDE * SIDE; i++)
		picture[i] = NO_DOT;
}

/* Returns true if the letter takes the first slot, both opposite corners have ink,
   and the dot just to the right of the top row stays blank. */
static bool shows(short width, short height, long dots)
{
	letter_of(width, height, dots);
	font_render_cache_add_character(0);
	return letter->render_index == 0 && g_glyph_cache.cursor.fields.next == 1 && picture[SIDE + 1] == DOT &&
		picture[height * SIDE + width] == DOT && picture[SIDE + width + 1] == NO_DOT;
}

/* Tells whether it stays out, without a place in the picture. */
static bool stays_out(short width, short height, long dots)
{
	letter_of(width, height, dots);
	font_render_cache_add_character(0);
	return letter->render_index == NONE && g_glyph_cache.cursor.fields.next == 0 && picture[SIDE + 1] == NO_DOT;
}

static s_record_pool *pool_of(void *records)
{
	s_record_pool *pool = (s_record_pool *)memory_before_a_wall(sizeof(s_record_pool));
	pool->data = (byte *)records;
	return pool;
}

static void port_test(void)
{
	static s_page_cache_allocator cache;
	static s_physical_block block;
	static s_font_pixels pixels;
	static long bitmap[64];

	letter = (s_font_character *)memory_before_a_wall(sizeof(s_font_character));
	letter->state = _font_character_state_ready;
	pixels.ready = true;
	cache.blocks = pool_of(&block);
	g_font_glyph_records = pool_of(letter);
	g_font_cache_pixel_records = pool_of(&pixels);
	g_font_cache_pixel_allocator = &cache;
	g_font_cache_pixel_buffer = memory_before_a_wall(k_font_pixels_size);
	picture = (word *)memory_before_a_wall(SIDE * SIDE * sizeof(word));
	((s_bitmap_element *)bitmap)->width = ((s_bitmap_element *)bitmap)->height = SIDE;
	((s_bitmap_predict_view *)bitmap)->texture = (D3DTexture *)bitmap;
	((s_bitmap_predict_view *)bitmap)->last_valid_frame = 1;
	g_glyph_cache.bitmap = (s_bitmap_view *)bitmap;

	limit_check(shows(20, 30, 600), "a letter of 20 by 30 dots shows");
	limit_check(shows(64, 64, ROOM), "so does the largest one, 64 by 64");
	limit_check(told == 0, "nothing is said");
	word *room = (word *)memory_before_a_wall(ROOM * sizeof(word));
	letter_of(65, 64, 65 * 64);
	limit_check(!font_cache_character_copy_pixels(0, room), "one of 65 by 64 is not unpacked");
	letter_of(8, 8, 50000);
	limit_check(!font_cache_character_copy_pixels(0, room), "nor is a small one with 50,000 packed dots");
	limit_check(told == 2, "the limit is told");
	limit_check(stays_out(128, 128, 128 * 128) && stays_out(65, 64, 100) && stays_out(8, 8, ROOM + 1),
		"such letters stay out of the picture");
	limit_check(shows(20, 30, 600), "the next letter shows");
}
