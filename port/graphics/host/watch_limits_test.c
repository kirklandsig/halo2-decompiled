/* Check limits and failure paths of the Vulkan watch without submitting work.
   Start with main for the checks on cards, memory, fences, buffer accesses,
   barriers and copies. test_watch_reports checks the log for all six faults
   that the earlier checks deliberately cause.

   Run from the root with WATCH_ settings unset. The test supplies the driver
   calls it uses, so it can run even if the watch finds no 32-bit loader.

   clang -std=gnu99 -O1 port/graphics/host/watch_limits_test.c port/graphics/host/vulkan_watch*.c \
       -ldl -pthread -o build/watch_limits_test
   build/watch_limits_test */

#include "vulkan_watch.h"
#include <unistd.h>

enum { TEST_REFUSED = -3 };

#define TEST_NAME "watch"
#include "host_test.h"

/* Call the watch directly. Its real_vk... pointers below lead to test functions. */
#define X(name, result, arguments) extern result name arguments;
PORT_VULKAN_CALLS(X)
#undef X

/* Supply a driver whose limits exceed every simulated card's except for viewport height. */
static void test_properties(VkPhysicalDevice device, port_vk_physical_device_properties *p)
{
	port_vk_limits_start *limits = &p->rest.limits;
	memset(p, 0, sizeof(*p));
	limits->maxImageDimension2D = limits->maxViewportDimensions[0] = 65536;
	limits->maxFramebufferWidth = limits->maxFramebufferHeight = 65536;
	limits->maxViewportDimensions[1] = 4096;
}

/* Check the limits of each card and the exact memory types eligible for images. */
static void test_card_limits(void)
{
	static struct { int card; uint32_t side, images; } const cases[] = {
		{ GREEN, 32768, 0x02 }, { RED, 16384, 0x0f }, { BLUE, 16384, 0x07 },
		{ POWER, 8192, 0x06 }, { ADRENO, 16384, 0x0f }, { MALI, 16384, 0x03 }
	};
	port_vk_physical_device_properties p;
	port_vk_limits_start const *limits = &p.rest.limits;
	unsigned k;
	real_vkGetPhysicalDeviceProperties = test_properties;
	for (k = 0; k < sizeof(cases) / sizeof(cases[0]); k++)
	{
		uint32_t const side = cases[k].side;
		card_played = cases[k].card;
		kinds_set();
		vkGetPhysicalDeviceProperties(NULL, &p);
		test_check(made_cards[card_played].word, image_kinds == cases[k].images &&
			limits->maxImageDimension2D == side && limits->maxViewportDimensions[0] == side &&
			limits->maxViewportDimensions[1] == 4096 && limits->maxFramebufferWidth == side &&
			limits->maxFramebufferHeight == side);
	}
	card_played = NO_CARD;
	option_kinds = option_not_coherent = 1;
	option_seen_mb = 1;
	kinds_set();
	test_check("only device-local memory by default", image_kinds == 1);
	setenv("WATCH_IMAGES_ANY", "1", 1);
	kinds_set();
	test_check("only the uncached coherent host type is added", image_kinds == (1 | (1 << 2)));
	unsetenv("WATCH_IMAGES_ANY");
}

/* Give images and buffers identical driver requirements before the simulated masks apply. */
static void test_requirements(VkDevice device, uint64_t handle, VkMemoryRequirements *m)
{
	m->size = 1024;
	m->alignment = 64;
	m->memoryTypeBits = 0xff;
}

/* Use the same handle for an image and a buffer to catch a lookup by the wrong kind. */
static void test_recorded_requirements(void)
{
	struct object *image = object_make(IMAGE, 1), *buffer = object_make(BUFFER, 1);
	VkMemoryRequirements m;
	real_vkGetImageMemoryRequirements = real_vkGetBufferMemoryRequirements = test_requirements;
	vkGetImageMemoryRequirements(NULL, 1, &m);
	test_check("image requirements", m.memoryTypeBits == image_kinds && image->kinds_allowed == image_kinds &&
		image->alignment == 64 && image->needed == 1024);
	vkGetBufferMemoryRequirements(NULL, 1, &m);
	test_check("buffer requirements", m.memoryTypeBits == buffer_kinds && buffer->kinds_allowed == buffer_kinds &&
		buffer->alignment == 64 && buffer->needed == 1024 && image->kinds_allowed == image_kinds);
	option_kinds = option_not_coherent = 0;
	kinds_set();
	vkGetBufferMemoryRequirements(NULL, 1, &m);
	test_check("driver types without simulation", m.memoryTypeBits == 0xff && buffer->kinds_allowed == 0xff);
	object_drop(IMAGE, 1);
	object_drop(BUFFER, 1);
}

/* Check that neither fence operation acts on the first fence when the second is missing. */
static void test_watch_fences(void)
{
	VkFence const fences[] = { 1, 2, 3 };
	struct object *first = object_make(FENCE, fences[0]);
	first->pending = 1;
	first->submission = submission_recorded;
	test_check("reset stops at the missing fence", vkResetFences(NULL, 3, fences) == TEST_REFUSED && first->pending);
	test_check("wait stops at the missing fence", vkWaitForFences(NULL, 3, fences, 1, 0) == TEST_REFUSED &&
		submission_finished < first->submission);
	object_drop(FENCE, fences[0]);
}

/* Count dispatches and copies forwarded to the driver. */
static int dispatches, copies;
static void test_dispatch(VkCommandBuffer c, uint32_t x, uint32_t y, uint32_t z)
{
	dispatches++;
}

static void test_copy_queries(VkCommandBuffer c, VkQueryPool q, uint32_t f, uint32_t n, VkBuffer b,
	VkDeviceSize offset, VkDeviceSize stride, VkFlags flags)
{
	copies++;
}

/* Check the dispatch with and without a descriptor set and the exact ranges the commands accessed. */
static void test_buffer_accesses(void)
{
	struct object *buffer = object_make(BUFFER, 1), *memory = object_make(MEMORY, 1);
	struct object *queries = object_make(QUERIES, 1);
	buffer->memory = memory->handle;
	buffer->memory_serial = memory->serial;
	buffer->usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
	buffer->size = 64;
	queries->size = 2;
	real_vkCmdDispatch = test_dispatch;
	real_vkCmdCopyQueryPoolResults = test_copy_queries;
	compute_pipeline = object_make(PIPELINE, 1);
	compute_pipeline->bindings = 1;
	vkCmdDispatch(NULL, 1, 1, 1);
	test_check("dispatch without a set", dispatches == 1 && !buffer->count);
	compute_set = object_make(SET, 1);
	compute_set->slots[0].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	compute_set->slots[0].buffer = buffer->handle;
	compute_set->slots[0].range = 16;
	vkCmdDispatch(NULL, 1, 1, 1);
	test_check("compute reads and writes the bound range", dispatches == 2 && buffer->count == 1 &&
		buffer->list[0].access == (VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT) &&
		buffer->list[0].start == 0 && buffer->list[0].end == 16);
	vkCmdCopyQueryPoolResults(NULL, 1, 0, 2, 1, 32, 8, VK_QUERY_RESULT_64_BIT);
	test_check("query results write the destination range", copies == 1 && buffer->count == 2 &&
		buffer->list[1].access == VK_ACCESS_TRANSFER_WRITE_BIT && buffer->list[1].start == 32 && buffer->list[1].end == 48);
	compute_set = NULL;
	submissions_end(submission_recorded++);
	object_drop(SET, 1);
	object_drop(PIPELINE, 1);
	object_drop(QUERIES, 1);
	object_drop(BUFFER, 1);
	object_drop(MEMORY, 1);
}

/* A source must cover both the stage and the access unless a previous barrier made the write available. */
static void test_barrier_sources(void)
{
	struct object *image = object_make(IMAGE, 1);
	struct object *memory = object_make(MEMORY, 1);
	uint32_t const transfer = VK_PIPELINE_STAGE_TRANSFER_BIT, fragment = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	image->memory = memory->handle;
	image->memory_serial = memory->serial;
	access_check(image, transfer, VK_ACCESS_TRANSFER_WRITE_BIT, 1, 0, VK_WHOLE_SIZE, "test write");
	access_order(image, transfer, VK_ACCESS_TRANSFER_READ_BIT, fragment, VK_ACCESS_SHADER_READ_BIT, 1);
	test_check("source access must cover the write", !image->list[0].avail);
	access_order(image, transfer, VK_ACCESS_TRANSFER_WRITE_BIT, fragment, VK_ACCESS_SHADER_READ_BIT, 1);
	test_check("matching source makes the write available", image->list[0].avail);
	image_change_layout(image, fragment, 0, transfer, VK_ACCESS_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
		"test layout change");
	test_check("layout change follows the first barrier", image->count == 1 && image->list[0].avail &&
		image->list[0].seen_access == VK_ACCESS_TRANSFER_READ_BIT);
	submissions_end(submission_recorded++);
	object_drop(IMAGE, 1);
	object_drop(MEMORY, 1);
}

/* Count copies that reach the driver, including those with a misaligned offset. */
static unsigned uploads, downloads;

static void test_copy_to_image(VkCommandBuffer c, VkBuffer b, VkImage i, uint32_t layout, uint32_t n,
	VkBufferImageCopy const *regions)
{
	uploads++;
}

static void test_copy_from_image(VkCommandBuffer c, VkImage i, uint32_t layout, VkBuffer b, uint32_t n,
	VkBufferImageCopy const *regions)
{
	downloads++;
}

/* A missing end stops either direction. A stencil byte needs four-byte alignment and a float vector needs sixteen. */
static void test_watch_copies(void)
{
	struct object *buffer = object_make(BUFFER, 1), *image = object_make(IMAGE, 1);
	struct object *memory = object_make(MEMORY, 1);
	VkBufferImageCopy region = { 0 };
	real_vkCmdCopyBufferToImage = test_copy_to_image;
	real_vkCmdCopyImageToBuffer = test_copy_from_image;
	vkCmdCopyBufferToImage(NULL, 2, 1, VK_IMAGE_LAYOUT_GENERAL, 0, NULL);
	vkCmdCopyImageToBuffer(NULL, 2, VK_IMAGE_LAYOUT_GENERAL, 1, 0, NULL);
	test_check("missing endpoints stop both copies", !uploads && !downloads);

	buffer->memory = image->memory = memory->handle;
	buffer->memory_serial = image->memory_serial = memory->serial;
	buffer->size = 64;
	buffer->usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	image->usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	image->width = image->height = image->levels = image->layers = 1;
	image->layout = VK_IMAGE_LAYOUT_GENERAL;
	region.imageExtent.width = region.imageExtent.height = region.imageExtent.depth = 1;
	region.imageSubresource.layerCount = 1;
	image->depth = 1;
	image->format = VK_FORMAT_D24_UNORM_S8_UINT;
	region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
	region.bufferOffset = 1;
	vkCmdCopyBufferToImage(NULL, 1, 1, image->layout, 1, &region);
	test_check("stencil upload reads one byte", uploads == 1 && buffer->count == 1 && buffer->list[0].end == 2);
	submissions_end(submission_recorded++);

	image->depth = 0;
	image->format = VK_FORMAT_R32G32B32A32_SFLOAT;
	region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region.bufferOffset = 4;
	vkCmdCopyImageToBuffer(NULL, 1, image->layout, 1, 1, &region);
	test_check("float download writes sixteen bytes", downloads == 1 && buffer->count == 1 && buffer->list[0].end == 20);
	submissions_end(submission_recorded++);
	object_drop(BUFFER, 1);
	object_drop(IMAGE, 1);
	object_drop(MEMORY, 1);
}

/* Check the diagnostics from the deliberately invalid operations in this run. */
static void test_watch_reports(char const *path)
{
	char text[2048] = { 0 };
	FILE *file;
	write_log();
	file = fopen(path, "r");
	if (file)
	{
		fread(text, 1, sizeof(text) - 1, file);
		fclose(file);
	}
	test_check("both fence operations name the missing fence", strstr(text, "a wait: a fence that is gone") &&
		strstr(text, "a fence taken back: a fence that is gone"));
	test_check("each copy names the missing end", strstr(text, "a copy: a buffer that is gone") &&
		strstr(text, "a copy: an image that is gone"));
	test_check("both alignments reported and no other faults", strstr(text, "no multiple of the pixel's 4 bytes") &&
		strstr(text, "no multiple of the pixel's 16 bytes") && strstr(text, "TOTAL reports 6,"));
}

int main(void)
{
	char path[] = "build/watch-limits-XXXXXX";
	int fd = mkstemp(path);
	if (fd < 0)
		return 1;
	close(fd);
	setenv("WATCH_LOG", path, 1);
	test_card_limits();
	test_recorded_requirements();
	test_watch_fences();
	test_buffer_accesses();
	test_barrier_sources();
	test_watch_copies();
	test_watch_reports(path);
	unsetenv("WATCH_LOG");
	remove(path);
	return test_done();
}
