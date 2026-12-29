/* Check texture cache decisions that a finished picture cannot show.
   Also check how the backend counts copies from the card back to the game's memory.
   Include the backend to reach its private tables. port/graphics/alone_tests.py
   builds and runs the test without a driver or a game device. */
#include "../graphics_vulkan.c"
#define TEST_NAME "texture cache"
#include "host_test.h"

/* Check when a stage can use a copy of a target as it is. The current draw is number 7, and 6 is an earlier one.
   A copy survives between draws. This check accepts only a copy already validated and read in the same draw. */
static void check_copy(void)
{
	struct port_vulkan_image held = {0}, other = {0};
	struct port_vulkan_texture copy = {.snapshot_of = &held, .snapshot_at = 7, .used_at = 7};
	test_check("another stage already copied this target", port_vk_copy_used_by_draw(&copy, &held, 7));
	test_check("a missing copy or another target needs a copy",
		!port_vk_copy_used_by_draw(NULL, &held, 7) && !port_vk_copy_used_by_draw(&copy, &other, 7));
	copy.snapshot_at = 6;
	test_check("a read alone cannot renew a copy", !port_vk_copy_used_by_draw(&copy, &held, 7));
	copy.snapshot_at = 7;
	copy.used_at = 6;
	test_check("the last read must also be current", !port_vk_copy_used_by_draw(&copy, &held, 7));
}

/* Check which bytes of a cube map are measured, copied and compared. Each of its six faces takes 16 bytes: four texels
   of level 0 at offset 0 and one texel of level 1 at offset 8. The rest are gaps. Format 0x0b has one byte per texel,
   an index into the palette. The comparison copy omits the gaps and ends with the palette. */
static void check_source_bytes(void)
{
	BYTE bits[6 * 16] = {0};
	DWORD palette[256] = {0};
	BYTE kept[6 * 5 + sizeof(palette)];
	struct port_sampler s = {.bits = bits, .cube = 1, .face_bytes = 16, .size = 4, .width = 2, .height = 2,
		.mip_levels = 2, .palette = palette, .format = 0x0b};
	struct port_vk_texture_upload upload;
	s.mips[1] = (struct port_sampler_level){.width = 1, .height = 1, .offset = 8, .size = 1};
	port_vk_texture_bytes_mode = 1;
	port_vk_measure_texture(&s, &upload);
	test_check("the span ends at the last face's last level",
		upload.span == 5 * 16 + 8 + 1 && upload.runs == 6 && upload.need == 6 * 5 * 4);
	test_check("count and copy include each palette entry once",
		port_vk_texture_spans(&s, 2, 6, NULL, PORT_VK_SPANS_COUNT) == sizeof(kept) &&
		port_vk_texture_spans(&s, 2, 6, kept, PORT_VK_SPANS_COPY) == sizeof(kept));
	bits[7]++;
	test_check("a gap is ignored", !port_vk_texture_spans(&s, 2, 6, kept, PORT_VK_SPANS_COMPARE));
	palette[255]++;
	test_check("a change in the last palette entry counts", port_vk_texture_spans(&s, 2, 6, kept, PORT_VK_SPANS_COMPARE));
	bits[0]++;
	port_vk_memory_compares[PORT_COMPARED_TEXTURE_BYTES] = 0;
	test_check("comparison stops after the first changed run",
		port_vk_texture_spans(&s, 2, 6, kept, PORT_VK_SPANS_COMPARE) &&
		port_vk_memory_compares[PORT_COMPARED_TEXTURE_BYTES] == s.size);
}

/* Check the report of copies from the card back to the game's memory (port_vk_back_kinds).
   Copies of one image get a row for each reason, here a clear and another target over the same memory.
   Each row has the shape of the image and its own count. */
static void check_reports(void)
{
	struct port_vulkan_image image = {.width = 5, .height = 3, .pitch = 32, .depth = 1};
	struct port_target other = {.width = 4, .height = 4, .pitch = 16};
	struct port_vk_back_kind const *clear = port_vk_back_kinds, *retired = clear + 1;
	port_vk_back_kind_count(PORT_DOWNLOAD_CLEAR, &image, NULL, 3);
	port_vk_back_kind_retired(&image, &other);
	port_vk_back_kind_count(PORT_DOWNLOAD_CLEAR, &image, NULL, 3);
	test_check("the same clear counts twice", clear->count == 2 && clear->what == PORT_DOWNLOAD_CLEAR &&
		clear->format == 3 && clear->target_depth && clear->target_width == 5 && clear->target_height == 3 &&
		clear->target_pitch == 32 && !clear->target_swizzled);
	test_check("retirement records both targets", retired->count == 1 && retired->what == PORT_DOWNLOAD_RETIRED &&
		retired->target_width == 5 && retired->target_height == 3 && retired->target_pitch == 32 &&
		retired->target_depth && !retired->target_swizzled && retired->width == 4 && retired->pitch == 16);
}

int main(void)
{
	check_copy();
	check_source_bytes();
	check_reports();
	return test_done();
}
