/* Check the Linux gamepad folder and the text read from a controller map file.
   Run on 64-bit Linux with
   clang -O1 -Wno-ignored-attributes -Iport/platform -ffunction-sections -Wl,--gc-sections \
       port/runtime/linux/gamepad_settings_test.c -o build/gamepad_settings_test && build/gamepad_settings_test */
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>

/* A file can shrink between measuring it and reading it. Give the reader
   the original size while the stream holds only the bytes left. */
static long original_size;
#define ftell(file) (original_size ? original_size : ftell(file))
#include "../gamepad_evdev_search.c"
#undef ftell

/* Check both the default and an override without touching any devices. */
static void check_input_folder(void)
{
	assert(unsetenv("HALO2_PORT_INPUT_DIR") == 0);
	assert(strcmp(port_evdev_folder(), "/dev/input") == 0);
	assert(setenv("HALO2_PORT_INPUT_DIR", "", 1) == 0);
	assert(strcmp(port_evdev_folder(), "/dev/input") == 0);
	assert(setenv("HALO2_PORT_INPUT_DIR", "test input", 1) == 0);
	assert(strcmp(port_evdev_folder(), "test input") == 0);
}

/* Read the bytes as a file and check the result including its final zero. */
static void check_map_text(const char *bytes, size_t size, const char *expected)
{
	FILE *file = fmemopen((void *)bytes, size, "rb");
	char *text;
	assert(file);
	text = port_map_file_text(file);
	if (expected)
		assert(text && strcmp(text, expected) == 0);
	else
		assert(!text);
	free(text);
}

int main(void)
{
	/* Both byte orders spell A, two non-ASCII values and a colon.
	   The last byte has no partner and must be ignored. */
	static const char little[] = "\xff\xfe" "A\0\x80\0\x01\x01:\0!";
	static const char big[] = "\xfe\xff\0A\0\x80\x01\x01\0:!";
	check_input_folder();
	check_map_text("", 0, NULL);
	check_map_text("x", 1, "x");
	check_map_text("\xef\xbb\xbf:x", 5, ":x");
	check_map_text(little, 2, "");
	check_map_text(little, sizeof(little) - 1, "A??:");
	check_map_text(big, sizeof(big) - 1, "A??:");
	original_size = PORT_MAP_FILE_MAX_BYTES;
	check_map_text(big, sizeof(big) - 1, "A??:");
	original_size = PORT_MAP_FILE_MAX_BYTES + 1;
	check_map_text("x", 1, NULL);
	return 0;
}
