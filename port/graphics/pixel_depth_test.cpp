/* Check the pixel tests' depth diagnostics and the stencil settings for unknown modes.
   Build on 64-bit Linux with the command in pixel_read_test.cpp, replacing pixel_read_test
   with pixel_depth_test throughout. */
#include "test_drawing.h"

extern "C" int __cdecl snprintf(char *to, size_t size, char const *format, ...);
static char diagnostic[128];
static int reports;
#define printf(...) (++reports, snprintf(diagnostic, sizeof(diagnostic), __VA_ARGS__))
#include "pixel_test_depth.h"
#undef printf

static unsigned waits, reads, missing;
static bool first_matches;
extern "C" void __cdecl port_calls_finish(void) { waits++; }

/* Leave zeroes in the buffer so several samples disagree. A short read must report none of them.
   test_looks.h has a macro of this name that calls port_calls_finish first. pixel_test_depth.h reads through the macro,
   so each read also adds to waits. The macro must be gone before the function is defined. */
#undef port_backend_read_depth_buffer
extern "C" unsigned __cdecl port_backend_read_depth_buffer(unsigned char *words, unsigned room)
{
	reads++;
	memset(words, 0, room);
	if (first_matches)
		((DWORD *)words)[10 * g_width + 10] = CLEARED_DEPTH;
	return room - missing;
}

/* Record the calls in order, counting any extra calls too. */
enum { STENCIL_STATES = 8 };
struct setting { DWORD state, value; };
static setting calls[STENCIL_STATES];
static int count;
void WINAPI D3DDevice_SetRenderState(D3DRENDERSTATETYPE state, DWORD value)
{
	if (count < STENCIL_STATES)
		calls[count] = { (DWORD)state, value };
	count++;
}

int main()
{
	missing = sizeof(DWORD);
	TEST_CHECK("depth", "a short read stops before comparing samples",
		!depth_samples_match() && waits == 1 && reads == 1 && !reports);
	missing = 0;
	TEST_CHECK("depth", "only the first mismatched sample is reported",
		!depth_samples_match() && waits == 2 && reads == 2 && reports == 1 &&
		!strcmp(diagnostic, "depth word at 10 10: 00000000, not ffffff00\n"));
	first_matches = true;
	reports = 0;
	TEST_CHECK("depth", "a matching first sample leaves the second sample to check",
		!depth_samples_match() && waits == 3 && reads == 3 && reports == 1 &&
		!strcmp(diagnostic, "depth word at 30 30: 00000000, not 00177000\n"));

	static DWORD pixels[g_width * g_height];
	g_read = (unsigned char *)pixels;
	memset(pixels, 0xff, sizeof(pixels));
	pixels[40 * g_width + 20] = pixels[119 * g_width + 299] = 0xff0000ff;
	pixels[120 * g_width + 20] = pixels[40 * g_width + 300] = 0;
	TEST_CHECK("depth", "only missed pixels inside the slanted layer count", missed_layer_pixels() == 2);

	stencil_mode(0);
	TEST_CHECK("depth", "mode zero disables the stencil without setting anything else",
		count == 1 && calls[0].state == D3DRS_STENCILENABLE && calls[0].value == FALSE);
	count = 0;
	stencil_mode(3);
	setting reference[STENCIL_STATES];
	memcpy(reference, calls, sizeof(reference));
	bool same = count == STENCIL_STATES;
	int const unknown[] = { -1, 7 };
	for (int mode : unknown)
	{
		count = 0;
		stencil_mode(mode);
		same = same && count == STENCIL_STATES && !memcmp(reference, calls, sizeof(reference));
	}
	TEST_CHECK("depth", "modes outside the table set the same states in the same order as mode 3", same);
	printf("done %d failures\n", test_failures);
	return test_failures != 0;
}
