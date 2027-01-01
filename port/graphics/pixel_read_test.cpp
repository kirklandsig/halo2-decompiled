/* Check the pixel tests' diagnostics with a backend that can return a short frame.
   Build on 64-bit Linux after a run of port/graphics/test.py. It writes game_program.h, and its test of the Vulkan
   checking layer (build_layer_tests in card_tests.py) writes the headers under layer/.
   From the repository root, run

   out=build/port/graphics
   clang++ -std=gnu++11 -O1 -fms-extensions -fshort-wchar -fno-builtin -DGAME_BUILD=1 \
       -Wno-ignored-attributes -I$out/layer/words -I$out/layer/platform -I$out \
       port/graphics/pixel_read_test.cpp -o $out/pixel_read_test
   $out/pixel_read_test
*/
#include "test_drawing.h"

/* Capture the comparison's diagnostic separately from this test's own checks. */
extern "C" int __cdecl snprintf(char *to, size_t size, char const *format, ...);
static char diagnostic[256];
#define printf(...) snprintf(diagnostic, sizeof(diagnostic), __VA_ARGS__)
#include "pixel_test.h"
#undef printf

static DWORD expected[g_width * g_height], pixels[g_width * g_height];
static unsigned reads, missing;

extern "C" void __cdecl port_calls_finish(void) {}

/* Leave the supplied pixels in place and report how many bytes are valid.
   test_looks.h has a macro of this name that calls port_calls_finish first. The tests above go through the macro, so
   the empty function stands in for the device's. The macro must be gone before the function is defined. */
#undef port_backend_read_back_buffer
extern "C" unsigned __cdecl port_backend_read_back_buffer(unsigned char *, unsigned room)
{
	reads++;
	return room - missing;
}

int main()
{
	g_read = (unsigned char *)pixels;
	g_expected = expected;
	unsetenv("HALO2_PORT_VULKAN_LIGHT");
	TEST_CHECK("read", "an exact match takes one read", drawn_as_expected("match") && reads == 1 && !diagnostic[0]);
	pixels[g_width + 2] = 0x11223344;
	reads = 0;
	TEST_CHECK("read", "the first difference at 2, 1 comes from the same read",
		!drawn_as_expected("mismatch") && reads == 1 &&
		!strcmp(diagnostic, "note mismatch: first difference at 2, 1: 11223344, expected 00000000\n"));
	reads = 0;
	diagnostic[0] = 0;
	missing = sizeof(DWORD);
	TEST_CHECK("read", "a short read fails without a retry or a stale difference",
		!drawn_as_expected("short") && reads == 1 && !diagnostic[0]);

	/* A failed comparison in light mode must leave the new frame as the next reference. */
	setenv("HALO2_PORT_VULKAN_LIGHT", "1", 1);
	TEST_CHECK("read", "software fallback keeps the exact comparison", !light_asked_for());
	g_drawing = true;
	missing = 0;
	reads = 0;
	for (int i = 0; i < LIGHT_PIXELS; i++)
		pixels[i] = 0xffffffff;
	/* The pixel at (2, 1) still differs from the exact comparison above. */
	char prefix[64];
	snprintf(prefix, sizeof(prefix), "note the lighter way: %d pixels", LIGHT_PIXELS + 1);
	TEST_CHECK("read", "the lighter check reports its own differences and updates the copy",
		!drawn_as_expected("light") && reads == 1 && !memcmp(expected, pixels, sizeof(expected)) &&
		strstr(diagnostic, prefix) == diagnostic);
	reads = 0;
	diagnostic[0] = 0;
	TEST_CHECK("read", "the next frame matches the updated copy", drawn_as_expected() && reads == 1 && !diagnostic[0]);
	printf("done %d failures\n", test_failures);
	return test_failures != 0;
}
