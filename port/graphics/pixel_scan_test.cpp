/* Check gradient colors, shadow scans and texture fills on padded rows, and the first mismatch in depth or color data.
   Build on 64-bit Linux with the command in pixel_read_test.cpp, replacing pixel_read_test
   with pixel_scan_test throughout. The lock needs x86_64 for a native pointer in pBits. */
#include "test_drawing.h"

extern "C" int __cdecl snprintf(char *to, size_t size, char const *format, ...);
static char diagnostic[128];
#define printf(...) snprintf(diagnostic, sizeof(diagnostic), __VA_ARGS__)
#include "pixel_test_stages.h"
#undef printf

static D3DTexture texture;
enum
{
	SHADOW_WIDTH = 64, SHADOW_HEIGHT = 32, PADDED_WIDTH = SHADOW_WIDTH + 1,
	FIRST_TRIANGLE_ROW = 18,
	BLOCK_WIDTH = 160, BLOCK_WORDS = BLOCK_WIDTH * 120,
	/* a caster's depth: the scan takes those between 1,000,000 and 4,000,000, above a stencil byte of 0 */
	CASTER_WORD = 2000000u << 8
};
static DWORD rows[SHADOW_HEIGHT][PADDED_WIDTH], block[BLOCK_WORDS];
static unsigned locks, unlocks;

/* Give each row of the shadow texture one extra word. Any other texture gets the block, which has no padding: the
   160 x 120 words that block_holds_words checks for test_targets_that_share_memory (pixel_test_memory.h). */
void WINAPI D3DTexture_LockRect(D3DTexture *source, UINT, D3DLOCKED_RECT *locked, void const *, DWORD)
{
	locks++;
	locked->pBits = source == &texture ? rows[0] : block;
	locked->Pitch = source == &texture ? sizeof(rows[0]) : BLOCK_WIDTH * sizeof(DWORD);
}

void WINAPI D3DTexture_UnlockRect(D3DTexture *, UINT)
{
	unlocks++;
}

static bool padding_intact()
{
	for (int y = 0; y < SHADOW_HEIGHT; y++)
		if (rows[y][SHADOW_WIDTH] != 1)
			return false;
	return true;
}

int main()
{
	TEST_CHECK("scan", "the tolerance includes its limit in either direction and in alpha",
		words_near(0x01000100, 0x00010001) && !words_near(0x02000000, 0) && !words_near(0, 0x02000000) &&
		words_near(0, LIGHT_STEPS, LIGHT_STEPS) && !words_near(LIGHT_STEPS + 1, 0, LIGHT_STEPS) &&
		!words_near(0, LIGHT_STEPS + 1, LIGHT_STEPS));
	DWORD gradient[] = { 0xff81807fu, 0xfe808080u, 0xff808082u };
	DWORD expected[3] = {};
	g_read = (BYTE *)gradient;
	g_expected = expected;
	TEST_CHECK("scan", "gradients allow one step in RGB, require opaque alpha and keep even mismatched pixels",
		check_gradient_pixel(0, 0, 0xff808080u) && !check_gradient_pixel(1, 0, 0xff808080u) &&
		!check_gradient_pixel(2, 0, 0xff808080u) && !memcmp(expected, gradient, sizeof(gradient)));
	TEST_CHECK("scan", "missing textures fail without locking",
		!slanted_depths_match(NULL) && !eye_pixels_match(NULL) && !locks && !unlocks);
	for (int y = 0; y < SHADOW_HEIGHT; y++)
		for (int x = 0; x < SHADOW_WIDTH; x++)
			rows[y][x] = CASTER_WORD;
	TEST_CHECK("scan", "caster depths skip the padding in one lock",
		slanted_depths_match(&texture) && locks == 1 && unlocks == 1);
	rows[SHADOW_HEIGHT - 1][SHADOW_WIDTH - 1] = 1;
	TEST_CHECK("scan", "the last invalid depth fails and releases the lock",
		!slanted_depths_match(&texture) && locks == 2 && unlocks == 2);

	memset(rows, 0, sizeof(rows));
	for (int y = 0; y < SHADOW_HEIGHT; y++)
		rows[y][SHADOW_WIDTH] = 1;
	/* eye_pixels_match samples the triangle here. Its two samples outside the triangle stay zero. */
	rows[22][48] = rows[30][48] = rows[31][30] = 0xffffffffu;
	TEST_CHECK("scan", "the clear rows and five samples use one lock",
		eye_pixels_match(&texture) && locks == 3 && unlocks == 3);
	rows[FIRST_TRIANGLE_ROW - 1][SHADOW_WIDTH - 1] = 1;
	TEST_CHECK("scan", "the last pixel above the triangle must be clear",
		!eye_pixels_match(&texture) && locks == 4 && unlocks == 4);

	D3DLOCKED_RECT const filled = fill_pattern_texture(&texture, xy_texel, 0x40);
	TEST_CHECK("scan", "the fill returns the same rows and leaves their padding alone",
		filled.pBits == rows[0] && filled.Pitch == sizeof(rows[0]) && locks == 5 && unlocks == 5 &&
		rows[0][0] == 0xff000040u && rows[SHADOW_HEIGHT - 1][SHADOW_WIDTH - 1] == 0xfffcf840u &&
		padding_intact());
	fill_pattern_texture(&texture, yx_texel, 0x80);
	bool const reversed = rows[SHADOW_HEIGHT - 1][0] == 0xfff80080u &&
		rows[SHADOW_HEIGHT - 1][SHADOW_WIDTH - 1] == 0xfff8fc80u && padding_intact();
	write_row(filled, SHADOW_HEIGHT - 1, 0xff10c040u);
	TEST_CHECK("scan", "the reversed pattern and the last row use the same pitch and preserve padding",
		reversed && locks == 6 && unlocks == 6 && rows[1][2] == 0xff080880u && rows[2][1] == 0xff100480u &&
		rows[SHADOW_HEIGHT - 1][0] == 0xff10c040u && rows[SHADOW_HEIGHT - 1][SHADOW_WIDTH - 1] == 0xff10c07fu &&
		padding_intact());
	print_locked_words(&texture, "padded");
	char original[sizeof(diagnostic)];
	memcpy(original, diagnostic, sizeof(original));
	rows[0][SHADOW_WIDTH]++;
	print_locked_words(&texture, "padded");
	bool const skipped_padding = !strcmp(original, diagnostic);
	rows[SHADOW_HEIGHT - 1][SHADOW_WIDTH - 1]++;
	print_locked_words(&texture, "padded");
	TEST_CHECK("scan", "the shadow checksum skips padding and includes the last pixel",
		skipped_padding && strcmp(original, diagnostic) && locks == 9 && unlocks == 9);

	depth_word_errors errors = {};
	record_depth_mismatch(&errors, 0, 1);
	record_depth_mismatch(&errors, 2, 3);
	TEST_CHECK("scan", "a zero first depth is retained when another depth differs",
		errors.wrong == 2 && errors.first_got == 0 && errors.first_wanted == 1);

	D3DTexture shared = {};
	for (DWORD i = 0; i < BLOCK_WORDS; i++)
		block[i] = shared_block_word(i);
	block[0] ^= 0x80;
	block[BLOCK_WORDS - 1] ^= 0x80;
	TEST_CHECK("scan", "a mismatch at word zero remains the first when the last also differs",
		!block_holds_words(&shared) && !strcmp(diagnostic, "note shared memory: 2 words wrong, the first at word 0\n"));
	printf("done %d failures\n", test_failures);
	return test_failures != 0;
}
