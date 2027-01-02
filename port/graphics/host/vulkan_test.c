/* Test the Vulkan backend's tables and draw settings without opening a device.
   Start with main for the checks on device setup, fences, queries, deadlines, texture limits,
   image storage, pixel differences, allocation, drawing and shader preparation.
   The Python runner checks that the eighth and ninth stencil differences together
   produce exactly one report naming the expected pixel.
   It sets HALO2_PORT_VULKAN_TEXTURE_ROOM to "5,4099". main checks what the
   backend makes of that.

   Run with python3 -B port/graphics/host/vulkan_test.py. This file includes the
   backend so the tests can supply driver calls and inspect its private state.
   Every function marked PORT_VKAPI stands in for a driver call. main calls the
   tests and makes a few checks itself. With the word orders behind it
   the built program runs the order search alone. The word cache selects
   the search of saved files and workers in cache_order_test.h.
   The words failures and compilers select the driver failures and
   compiler threads in vulkan_failure_test.h. */
/* Hold the clock just for the deadline check. The worker threads need real time. */
#define _GNU_SOURCE
#include <time.h>
static int fixed_time;
static int deadline_clock(clockid_t clock, struct timespec *now)
{
	if (!fixed_time || clock != CLOCK_MONOTONIC)
		return clock_gettime(clock, now);
	*now = (struct timespec){ 5, 999000000 };
	return 0;
}
#define clock_gettime deadline_clock
#include "../../runtime/monotonic.h"
#undef clock_gettime

#define PORT_VK_CLOCK test_vk_clock
/* Build the backend as a phone's. With no setting and no subgroup size it then shades the lighter way
   (../docs/shaders.md), which test_device_setup expects. */
#define PORT_VK_PHONE 1
#include "../graphics_vulkan.c"
#include "../graphics_level_internal.h"
#include "../graphics_plan.h"
#include "../graphics_triangles_internal.h"
#include "../graphics_shader_internal.h"

#define TEST_NAME "vulkan"
#include "host_test.h"

/* Offer one device with more queue families than the backend keeps. */
static VkResult PORT_VKAPI test_physical_devices(VkInstance instance, uint32_t *count, VkPhysicalDevice *devices)
{
	if (devices)
		devices[0] = NULL;
	*count = 1;
	return VK_SUCCESS;
}

static void PORT_VKAPI test_device_properties(VkPhysicalDevice device, port_vk_physical_device_properties *properties)
{
	memset(properties, 0, sizeof(*properties));
	properties->rest.limits.maxStorageBufferRange = 128u << 20;
}

/* Only the last family that fits can both draw and compute. */
enum { TEST_FAMILY_COUNT = 16, TEST_LAST_FAMILY = TEST_FAMILY_COUNT - 1 };
static void PORT_VKAPI test_queue_families(VkPhysicalDevice device, uint32_t *count, VkQueueFamilyProperties *families)
{
	if (!families)
	{
		*count = TEST_FAMILY_COUNT + 1;
		return;
	}
	if (*count != TEST_FAMILY_COUNT)
	{
		*count = 0;
		return;
	}
	memset(families, 0, *count * sizeof(*families));
	families[0].queueCount = families[TEST_LAST_FAMILY].queueCount = 1;
	families[0].queueFlags = VK_QUEUE_GRAPHICS_BIT;
	families[TEST_LAST_FAMILY].queueFlags = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
}

/* Use a time just short of the next second to test truncation in the recovery clock. */
static long elapsed;
int test_vk_clock(clockid_t which, struct timespec *out)
{
	*out = (struct timespec){ 123 + elapsed, 999999999 };
	return 0;
}

/* Simulate a card with precise queries, anisotropic filtering and transient tile memory. */
static int feature_queries, memory_queries, probe_closed;
static void PORT_VKAPI test_device_features(VkPhysicalDevice physical, port_vk_physical_device_features *features)
{
	feature_queries++;
	features->words[PORT_VK_FEATURE_OCCLUSION_QUERY_PRECISE] = 1;
	features->words[PORT_VK_FEATURE_SAMPLER_ANISOTROPY] = 1;
}

enum { TEST_LAZY_KIND, TEST_DEVICE_LOCAL_KIND, TEST_MEMORY_KINDS };

static void PORT_VKAPI test_device_memory(VkPhysicalDevice physical, VkPhysicalDeviceMemoryProperties *memory)
{
	memory_queries++;
	memory->memoryTypeCount = TEST_MEMORY_KINDS;
	memory->memoryTypes[TEST_LAZY_KIND].propertyFlags = VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT;
	memory->memoryTypes[TEST_DEVICE_LOCAL_KIND].propertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
}

/* Open the device for a request as the port makes it, or refuse. It asks for one queue at priority 1: at the start from the last
   family that fits, which can compute, with exact queries and the anisotropic filter and without depth clamp, and as it
   probes a lost card from the first family with no features. */
static VkResult PORT_VKAPI test_open_device(VkPhysicalDevice physical, VkDeviceCreateInfo const *info,
	void const *allocator, VkDevice *device)
{
	VkDeviceQueueCreateInfo const *queue = info->pQueueCreateInfos;
	port_vk_physical_device_features const *wanted = info->pEnabledFeatures;
	if (info->queueCreateInfoCount != 1 || !queue || queue->queueCount != 1 || !queue->pQueuePriorities ||
		*queue->pQueuePriorities != 1.0f || queue->queueFamilyIndex != (wanted ? TEST_LAST_FAMILY : 0))
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	if (wanted && (!wanted->words[PORT_VK_FEATURE_OCCLUSION_QUERY_PRECISE] ||
		!wanted->words[PORT_VK_FEATURE_SAMPLER_ANISOTROPY] || wanted->words[PORT_VK_FEATURE_DEPTH_CLAMP]))
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	*device = (VkDevice)1;
	return VK_SUCCESS;
}

static void PORT_VKAPI test_device_queue(VkDevice device, uint32_t family, uint32_t index, VkQueue *queue)
{
	if (device && family == TEST_LAST_FAMILY && !index)
		*queue = (VkQueue)1;
}

static void PORT_VKAPI test_probe_close(VkDevice device, void const *allocator)
{
	probe_closed = device != NULL;
}

static void test_device_setup(void)
{
	vkGetPhysicalDeviceFeatures = test_device_features;
	vkGetPhysicalDeviceMemoryProperties = test_device_memory;
	vkCreateDevice = test_open_device;
	vkGetDeviceQueue = test_device_queue;
	vkDestroyDevice = test_probe_close;
	test_check("device setup asks once for features and once for memory",
		port_vk_prepare_device() && port_vk_queue && port_vk_light && port_vk_kinds_usable == 1u << TEST_DEVICE_LOCAL_KIND &&
		feature_queries == 1 && memory_queries == 1);
	test_check("recovery opens and closes the first graphics queue without requesting features",
		port_vk_ask_card(NULL) && probe_closed);
}

/* Capture the exact list passed to a wait, including after a refused submission. */
static VkFence waited_fences[PORT_VULKAN_SUBMITS + 1];
static uint32_t waited_count;
static VkResult reset_result, submit_result, wait_result;
static VkFence reset_fence;

static VkResult PORT_VKAPI test_reset_fences(VkDevice device, uint32_t count, VkFence const *fences)
{
	reset_fence = count == 1 && reset_result == VK_SUCCESS ? fences[0] : 0;
	return reset_result;
}

static VkResult PORT_VKAPI test_queue_submit(VkQueue queue, uint32_t count, VkSubmitInfo const *info, VkFence fence)
{
	test_check("each submission resets its own fence first", fence && fence == reset_fence);
	reset_fence = 0;
	return submit_result;
}

static VkResult PORT_VKAPI test_wait_fences(VkDevice device, uint32_t count, VkFence const *fences, VkBool32 all,
	uint64_t timeout)
{
	waited_count = count;
	if (count > PORT_VULKAN_SUBMITS + 1 || !all)
		return VK_ERROR_DEVICE_LOST;
	memcpy(waited_fences, fences, count * sizeof(*fences));
	return wait_result;
}

static void test_pending_fences(void)
{
	enum { FIRST_FRAME_FENCE = 1, SECOND_FRAME_FENCE, IDLE_FENCE };
	char const *what;
	vkResetFences = test_reset_fences;
	vkQueueSubmit = test_queue_submit;
	vkWaitForFences = test_wait_fences;
	port_vk_idle_fence = IDLE_FENCE;
	port_vk_fences[0] = FIRST_FRAME_FENCE;
	port_vk_fences[1] = SECOND_FRAME_FENCE;
	port_vk_pending[0] = port_vk_pending[1] = 1;
	test_check("a successful submission waits for the idle fence before both frame fences",
		port_vk_wait_idle(0, NULL, &what) == VK_SUCCESS && waited_count == 3 &&
		waited_fences[0] == IDLE_FENCE && waited_fences[1] == FIRST_FRAME_FENCE && waited_fences[2] == SECOND_FRAME_FENCE);
	submit_result = VK_ERROR_OUT_OF_DEVICE_MEMORY;
	port_vk_pending[0] = 0;
	test_check("a refused submission waits only for pending frames",
		port_vk_wait_idle(0, NULL, &what) == submit_result && waited_count == 1 &&
		waited_fences[0] == SECOND_FRAME_FENCE);
	port_vk_pending[1] = 0;
	waited_count = 0;
	test_check("nothing pending after a refusal skips the wait",
		port_vk_wait_idle(0, NULL, &what) == submit_result && !waited_count);
	submit_result = VK_SUCCESS;
	reset_result = VK_ERROR_OUT_OF_HOST_MEMORY;
	test_check("a refused reset leaves no idle fence to wait for",
		port_vk_wait_idle(0, NULL, &what) == reset_result && !waited_count && !port_vk_idle_out);
	port_vk_pending[1] = 1;
	test_check("a refused reset still waits for the earlier picture",
		port_vk_wait_idle(0, NULL, &what) == reset_result && waited_count == 1 &&
		waited_fences[0] == SECOND_FRAME_FENCE && !port_vk_idle_out);
	reset_result = VK_ERROR_DEVICE_LOST;
	waited_count = 0;
	test_check("loss at reset leaves the wait to device cleanup",
		port_vk_wait_idle(0, NULL, &what) == reset_result && !waited_count && !port_vk_idle_out);
	reset_result = VK_SUCCESS;
	port_vk_processor = port_vk_idle_out = port_vk_pending[1] = 1;
	port_vk_leave_hung();
	test_check("a hung software driver leaves the idle fence last",
		port_vk_left_at_work.count == 2 && port_vk_left_at_work.fences[0] == SECOND_FRAME_FENCE &&
		port_vk_left_at_work.fences[1] == IDLE_FENCE && !port_vk_idle_out);
	port_vk_processor = 0;
	port_vk_idle_out = 1;
	port_vk_leave_hung();
	test_check("a hung card leaves no fences to wait for", !port_vk_left_at_work.count && !port_vk_idle_out);
	port_vk_leave_all(0);
	port_vk_pending[1] = port_vk_idle_fence = 0;
}

/* Fill the table with one-byte gaps, then bridge several ranges in one insertion. */
static void test_ranges(void)
{
	struct port_vk_ranges set = { 0 }, full;
	int i;
	for (i = 0; i < PORT_VULKAN_RANGES; i++)
		port_vk_ranges_add(&set, 2 * i, 2 * i + 1);
	full = set;
	test_check("a full table rejects a new range without losing any bytes",
		set.count == PORT_VULKAN_RANGES && !port_vk_ranges_add(&set, 500, 501) &&
		port_vk_ranges_add(&set, 5, 5) && port_vk_ranges_add(&set, 6, 4) && !memcmp(&full, &set, sizeof(set)));
	test_check("adjacency merges but shares no bytes",
		!port_vk_ranges_overlap(&set, 1, 2) && port_vk_ranges_add(&set, 1, 6) &&
		set.count == PORT_VULKAN_RANGES - 3 && port_vk_ranges_overlap(&set, 1, 2));
	test_check("only disjoint ranges go back before a split",
		port_vk_carry_selected(full.at[0], 1, 4, 1) && !port_vk_carry_selected(full.at[1], 1, 4, 1) &&
		port_vk_carry_selected(full.at[1], 1, 4, 0) && !port_vk_carry_selected(full.at[2], 1, 4, 0));
}

/* Check which target images go when their memory is forgotten or handed on, when the device is released and at
   shutdown. Also check that a returning target parks the image that overlaps it.
   A parked image is kept for its shape while another target is over its memory. Parked images share addresses
   with active ones but have no newer pixels to count. */
static void test_disposal(void)
{
	struct port_vulkan_image *images = port_vulkan_images;
	struct port_vulkan_image active = { .used = 1, .physical = 32, .pitch = 16, .height = 2, .image_newer = 1 };
	struct port_target target = { .physical = 32, .pitch = 16, .height = 2, .width = 4 };
	port_vulkan_state = 1;
	images[0] = images[1] = images[2] = active;
	images[0].parked = 1;
	images[2].physical = 64;
	port_vk_ranges_add(&port_vk_carried, 32, 96);
	port_vulkan_forget(63);
	test_check("forget drops both images and preserves bytes at the exclusive end",
		!images[0].used && !images[1].used && images[2].used && port_vk_carried.count == 1 &&
		port_vk_carried.at[0].start == 64 && port_vk_carried.at[0].end == 96);
	images[0] = images[2];
	images[0].parked = 1;
	test_check("handing on counts only active images and ignores an empty range",
		!port_vulkan_handed_on(64, 0) && images[0].used && images[2].used &&
		port_vulkan_handed_on(64, 32) == 1 && !images[0].used && !images[2].used &&
		port_target_counts.images_dropped_newer == 1 && !port_vk_carried.count);
	images[0] = images[1] = active;
	images[1].physical = 64;
	port_vk_memory_handed_on((void *)(uintptr_t)(PORT_VIDEO_WRITE_COMBINED | 63), 1, 0);
	test_check("handing on one byte through the write-combined view spares its neighbor on the same page",
		!images[0].used && images[1].used);
	active.image_newer = 0;
	images[0] = images[1] = active;
	images[0].width = 2;
	images[1].width = 4;
	images[1].parked = 1;
	test_check("reusing a parked target parks the overlapping image first",
		!port_vk_image_of(&target, 0) && !images[0].parked && port_vk_image_of(&target, 1) == &images[1] &&
		images[0].parked && !images[1].parked && images[1].memory_newer);
	port_vulkan_forget(32);
	images[0] = images[PORT_VULKAN_IMAGES - 1] = active;
	port_vk_ranges_add(&port_vk_carried, 32, 96);
	port_vulkan_forget_all();
	test_check("device release discards all targets and carried bytes",
		!images[0].used && !images[PORT_VULKAN_IMAGES - 1].used && !port_vk_carried.count);
	images[PORT_VULKAN_IMAGES - 1] = active;
	port_vk_release_images();
	test_check("shutdown discards the last target too", !images[PORT_VULKAN_IMAGES - 1].used);
	port_vulkan_state = 0;
}

/* Stop at buffer creation so both paths report their space request without recording commands. */
static VkDeviceSize requested_bytes;
static VkResult PORT_VKAPI refuse_buffer(VkDevice device, VkBufferCreateInfo const *info, void const *allocator,
	VkBuffer *buffer)
{
	requested_bytes = info->size;
	return VK_ERROR_OUT_OF_DEVICE_MEMORY;
}

/* A partial second group still needs two full groups of input and output. */
static void test_depth_buffer_room(void)
{
	struct port_vulkan_image depth = { .depth = 1, .width = PORT_SHADER_WORDS_GROUP + 1, .height = 1 };
	VkDeviceSize const bytes = 2 * PORT_SHADER_WORDS_GROUP * (4 + 1 + 4);
	vkCreateBuffer = refuse_buffer;
	port_vk_words_state = 1;
	test_check("depth conversion reserves whole groups of depths, stencils and output words",
		!port_vk_depth_words_ready(&depth) && requested_bytes == bytes);
	requested_bytes = 0;
	port_vk_words_state = -1;
	test_check("stencil copies reserve the same room without compute support",
		!port_vk_stencils_move(&depth, 1) && requested_bytes == bytes && !depth.stencils_apart);
	port_vk_words_state = 0;
}

/* Row padding belongs to game memory. The copy buffer holds four depths followed by four stencil bytes. */
static void test_depth_rows(void)
{
	DWORD const rows[2][3] = { { 0x123401, 0x567802, 7 }, { 0x9abc03, 0xdef004, 8 } };
	DWORD output[2][3] = { { 0, 0, 7 }, { 0, 0, 8 } };
	BYTE const stencils[4] = { 1, 2, 3, 4 };
	uint32_t staging[5] = { 0 };
	struct port_vulkan_image image = { .depth = 1, .width = 2, .height = 2, .pitch = sizeof(rows[0]),
		.staging_bytes = (BYTE *)staging };
	VkBufferImageCopy regions[2];
	port_vk_depth_to_staging(&image, (BYTE const *)rows, image.pitch);
	test_check("stencil bytes follow the depths without row padding",
		port_vk_copy_regions(&image, regions) == 2 && regions[1].bufferOffset == 16 &&
		staging[3] == 0xdef0 && !memcmp(staging + 4, stencils, sizeof(stencils)));
	port_vk_depth_from_staging(&image, (BYTE *)output, image.pitch);
	test_check("depth and stencil words return to their padded rows", !memcmp(output, rows, sizeof(rows)));
}

/* Group copies by the sampler's mip level count. Use one if mip reads are off or the count is zero. */
static void test_copy_levels(void)
{
	struct port_vulkan_image image = { 0 };
	struct port_sampler s = { .mip_levels = 3 };
	port_vk_back_kind_count(PORT_DOWNLOAD_TEXTURE, &image, &s, 0);
	s.mip_reads = 1;
	port_vk_back_kind_count(PORT_DOWNLOAD_TEXTURE, &image, &s, 0);
	s.mip_levels = 0;
	port_vk_back_kind_count(PORT_DOWNLOAD_TEXTURE, &image, &s, 0);
	test_check("disabled mip reads and zero levels both count as level zero alone",
		port_vk_back_kinds[0].levels == 1 && port_vk_back_kinds[0].count == 2 &&
		port_vk_back_kinds[1].levels == 3 && port_vk_back_kinds[1].count == 1);
	memset(port_vk_back_kinds, 0, sizeof(port_vk_back_kinds));
}

/* Several tests may mark a pixel. The first explains the difference, and every test gets a count. */
static void test_differences(void)
{
	static unsigned char marks[PORT_CLOSE_SIDE * PORT_CLOSE_SIDE];
	struct port_vulkan_image image = { .depth = 1, .width = 5, .height = 3 };
	struct port_vk_difference pixel = { 4, 2, 0x123400, 0x123600 };
	struct port_vk_compared found = { 0 };
	port_close_map = marks;
	marks[2 * PORT_CLOSE_SIDE + 4] = PORT_CLOSE_FAR | PORT_CLOSE_DEPTH | PORT_CLOSE_ALPHA_FOUR;
	port_vk_depth_differs(&found, &pixel);
	port_vk_close_calls_done(&image);
	test_check("the far plane precedes depth and the four-step alpha mark",
		found.far_by[PORT_VK_BY_FAR_PLANE] == 1 && !found.far_by[PORT_VK_BY_DEPTH] &&
		port_vk_pixel_count[PORT_VKP_MARK_FAR_PLANE] == 1 && port_vk_pixel_count[PORT_VKP_MARK_TEST] == 1 &&
		port_vk_pixel_count[PORT_VKP_MARK_ALPHA_FOUR] == 1 && !marks[2 * PORT_CLOSE_SIDE + 4]);
	port_close_map = NULL;
	pixel.column = 3;
	port_vk_depth_differs(&found, &pixel);
	test_check("equal depth differences keep the first pixel", found.steps == 2 && found.most.column == 4);
	pixel.kept = pixel.drawn + 4;
	port_vk_color_differs(&found, &pixel);
	test_check("a larger color difference replaces the previous maximum", found.steps == 4 && found.most.column == 3);
	pixel.column = 4;
	memset(&found, 0, sizeof(found));
	pixel.kept = pixel.drawn + 1;
	found.first = pixel;
	found.pixels = 1;
	port_vk_depth_differs(&found, &pixel);
	test_check("a stencil change alone has zero depth steps", found.far && found.stencils == 1 && !found.steps);
	/* The eighth difference gets a line and the ninth does not. The runner expects exactly one. */
	port_target_counts.depth_different = 7;
	port_vk_compared_tell(&image, &found);
	found.first.column = 3;  /* A report of the ninth cannot stand in for the eighth. */
	port_vk_compared_tell(&image, &found);
}

/* A failing first allocation must not stop the ordinary allocator from trying the next eligible type.
   Each decimal digit records one type index in call order. This test offers types 0 through 4.
   The requirements allow types 1 through 4 (0x1e). The backend can use all but type 1 (0x1d).
   Only type 3 has memory left. */
enum { TEST_ALLOCATION_BYTES = 16 };
static unsigned attempted_types;
static VkResult PORT_VKAPI allocate(VkDevice device, VkMemoryAllocateInfo const *info, void const *allocator,
	VkDeviceMemory *memory)
{
	if (info->sType != VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO || info->pNext || info->allocationSize != TEST_ALLOCATION_BYTES)
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	attempted_types = 10 * attempted_types + info->memoryTypeIndex;
	if (info->memoryTypeIndex != 3)
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	*memory = 1;
	return VK_SUCCESS;
}

static void test_allocations(void)
{
	VkMemoryRequirements requirements = { .size = TEST_ALLOCATION_BYTES, .memoryTypeBits = 0x1e };
	VkFlags const wanted = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
		VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	VkDeviceMemory memory = 0;
	int i;
	vkAllocateMemory = allocate;
	port_vk_memory.memoryTypeCount = 5;
	port_vk_kinds_usable = 0x1d;
	for (i = 0; i < 5; i++)
		port_vk_memory.memoryTypes[i].propertyFlags = i == 2 ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT : wanted;
	test_check("memory type and property masks both apply",
		port_vk_allocate(&requirements, wanted, &memory) && attempted_types == 3);
	port_vk_memory.memoryTypes[2].propertyFlags = wanted;
	attempted_types = 0;
	test_check("written memory stops at the first eligible type",
		!port_vk_allocate_written(&requirements, &memory) && attempted_types == 2);
	attempted_types = 0;
	test_check("ordinary memory retries after a failure",
		port_vk_allocate(&requirements, wanted, &memory) && attempted_types == 10 * 2 + 3);
}

/* Refuse every block and record the first two memory types tried for a one-megabyte allocation. */
static unsigned block_types[2], block_attempts;
static VkResult PORT_VKAPI refuse_block(VkDevice device, VkMemoryAllocateInfo const *info, void const *allocator,
	VkDeviceMemory *memory)
{
	if (block_attempts < 2 && info->sType == VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO &&
		!info->pNext && info->allocationSize == (1u << 20))
		block_types[block_attempts] = info->memoryTypeIndex;
	block_attempts++;
	return VK_ERROR_OUT_OF_DEVICE_MEMORY;
}

/* The image excludes type 0, the device excludes 1, and type 2 lacks local memory. */
static void test_texture_blocks(void)
{
	struct port_vulkan_texture texture = { 0 };
	VkMemoryRequirements wanted = { .size = PORT_VK_BLOCK_UNIT, .memoryTypeBits = 0x1e };
	vkAllocateMemory = refuse_block;
	port_vk_block_megabytes = 1;
	port_vk_memory.memoryTypeCount = 5;
	port_vk_kinds_usable = 0x1d;
	for (unsigned i = 0; i < 5; i++)
		port_vk_memory.memoryTypes[i].propertyFlags = i == 2 ? 0 : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
	test_check("a refused block tries only eligible local types in order and releases its slot",
		!port_vk_block_take(&texture, &wanted) && block_attempts == 2 && block_types[0] == 3 && block_types[1] == 4 &&
		!texture.block && !port_vk_blocks[0].busy);
	port_vk_block_megabytes = -1;
	port_vk_block_refused = 0;
	vkAllocateMemory = allocate;
}

/* Stand in for port_pixel_push_words and count the calls. vulkan_test.py links with --wrap, which sends the
   backend's calls here. Give each stage a distinct first word so a reused row shows up in the uniforms. */
static int pushes;
void __wrap_port_pixel_push_words(DWORD words[PORT_TEXTURE_STAGES][4])
{
	int stage;
	pushes++;
	memset(words, 0, PORT_TEXTURE_STAGES * sizeof(*words));
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		words[stage][0] = stage + 1;
}

static void test_draws(void)
{
	struct port_pixel_state pixel = { 0 };
	struct port_vulkan_pipeline_key key;
	enum { WRITE_RED = 1, WRITE_GREEN = 2, WRITE_BLUE = 4, WRITE_ALPHA = 8 };
	enum { never, less, equal, less_equal, greater, not_equal, greater_equal };
	static struct { DWORD function; uint32_t expected; } const reversed[] = {
		{ PORT_SHADER_COMPARE_NEVER, never },
		{ PORT_SHADER_COMPARE_LESS, greater },
		{ D3DCMP_EQUAL, equal },
		{ D3DCMP_LESSEQUAL, greater_equal },
		{ D3DCMP_GREATER, less },
		{ D3DCMP_NOTEQUAL, not_equal },
		{ D3DCMP_GREATEREQUAL, less_equal },
		{ D3DCMP_ALWAYS, VK_COMPARE_OP_ALWAYS }
	};
	enum { comparisons = sizeof(reversed) / sizeof(reversed[0]) };
	float uniforms[PORT_VULKAN_UNIFORM_SLOT / sizeof(float)];
	DWORD words[PORT_TEXTURE_STAGES][4];
	int i;
	float other[PORT_VULKAN_UNIFORM_SLOT / sizeof(float)];
	memset(uniforms, 0x55, sizeof(uniforms));
	memset(other, 0xaa, sizeof(other));
	port_vk_pixel_uniforms(&pixel, NULL, uniforms);
	port_vk_pixel_uniforms(&pixel, NULL, other);
	test_check("no prior draw changes the constants compared for joining", !memcmp(uniforms, other, port_vk_uniform_size(0)));
	test_check("no bump stages need no matrix", !pushes);
	pixel.texture_modes[1] = pixel.texture_modes[3] = PORT_MODE_BUMP;
	port_vk_pixel_uniforms(&pixel, NULL, uniforms);
	memcpy(words, uniforms + 4 * PORT_U_PUSH, sizeof(words));
	test_check("two bump stages fetch once and keep separate rows",
		pushes == 1 && !words[0][0] && words[1][0] == 2 && !words[2][0] && words[3][0] == 4);
	pixel.depth = D3DZB_USEW;
	for (i = 0; i < comparisons; i++)
	{
		pixel.depth_function = reversed[i].function;
		port_vk_states_of(&pixel, PORT_VK_PASS_COLOR_DEPTH, 0, 1, &key);
		if (key.depth_compare != reversed[i].expected)
			break;
	}
	test_check("reciprocal depths reverse the four ordered comparisons", i == comparisons);
	test_check("a partial byte still selects its channel",
		port_vk_color_writes(0x80010002) == (WRITE_RED | WRITE_BLUE | WRITE_ALPHA) &&
		port_vk_color_writes(0x00008000) == WRITE_GREEN);
}

static void test_sampling(void)
{
	enum { CUBE_DIRECT = 3, CUBE_DOT_PRODUCTS = 11, CUBE_REFLECTION = 12 };
	struct port_sampler sampler = { .on = 1, .mip_levels = 1, .lod_bias = 1, .address_u = PORT_VK_ADDRESS_MIRROR };
	struct port_vk_sampler_state state;
	int mode, mag, min;
	int good = 1;
	port_vk_fixed_state = 1;
	for (mode = 0; mode < 16; mode++)
	{
		DWORD const fixed = port_vk_fixed_of(&sampler, mode, 0, 0, NULL, 0);
		int const cube = mode == CUBE_DIRECT || mode == CUBE_DOT_PRODUCTS || mode == CUBE_REFLECTION;
		port_vk_sampler_state_of(&sampler, mode, &state);
		good &= ((fixed >> PORT_FIXED_ADDRESS_U) & 15) == (cube ? 0 : PORT_VK_ADDRESS_MIRROR);
		good &= state.address[0] == (cube ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE :
			VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT);
	}
	test_check("shader and sampler agree on cube faces", good);
	good = 1;
	for (mag = 0; mag <= 3; mag++)
		for (min = 0; min <= 3; min++)
		{
			DWORD fixed;
			sampler.mag_filter = mag;
			sampler.min_filter = min;
			fixed = port_vk_fixed_of(&sampler, 1, 0, 0, NULL, 0);
			good &= ((fixed & PORT_FIXED_NO_BIAS) != 0) == ((mag == D3DTEXF_LINEAR) == (min == D3DTEXF_LINEAR));
		}
	test_check("one level ignores bias exactly when both filters agree", good);
	sampler.spread = 4;
	good = PORT_FIXED_SPREAD_OF(port_vk_fixed_of(&sampler, 1, 0, 0, NULL, 0)) == 4;
	port_vk_light = 1;
	test_check("a stage that the lighter way reads by hand takes one read, where the exact way takes four", good &&
		PORT_FIXED_SPREAD_OF(port_vk_fixed_of(&sampler, 1, 0, 0, NULL, 1)) == 1);
	sampler.format = PORT_SHADOW_FORMAT;
	sampler.mag_filter = sampler.min_filter = sampler.mip_filter = D3DTEXF_LINEAR;
	port_vk_sampler_state_of(&sampler, PORT_MODE_VOLUME, &state);
	test_check("shadow comparisons leave all three sampler filters at nearest",
		state.magnified == VK_FILTER_NEAREST && state.minified == VK_FILTER_NEAREST &&
		state.between == VK_SAMPLER_MIPMAP_MODE_NEAREST);
	port_vk_light = 0;
}

/* A shape made ahead has to be the one that the draw asks for (port_vk_draw_depth). In the lighter way a depth buffer without
   floats holds no depth on w, so the draw's shader converts it (the shape's depth is 1).
   The buffer's Size word stands for 64 by 64 pixels and 256 bytes a row. */
static void test_level_depth(void)
{
	struct D3DSurface buffer = { .Format = PORT_DEPTH_FORMAT << 8, .Data = 0x61000, .Size = 63 | 63 << 12 | 3 << 24 };
	struct port_level_pass const pass = { 0 };
	struct port_vk_shape_record on_w[2], on_z;
	int floats, made = 1;
	port_graphics.depth_target = &buffer;
	D3D__RenderState[D3DRS_COLORWRITEENABLE] = 0x1010101;
	D3D__RenderState[D3DRS_ZENABLE] = D3DZB_USEW;
	port_vk_light = 1;
	for (floats = 0; floats < 2; floats++)
	{
		port_vk_depth_float = floats;
		made &= port_vk_pass_record(&pass, &on_w[floats]);
	}
	port_vk_depth_float = 0;
	D3D__RenderState[D3DRS_ZENABLE] = 1;
	made &= port_vk_pass_record(&pass, &on_z);
	test_check("a level's shapes with the depth on w convert it where the buffer has no floats",
		made && on_w[0].shape.depth == 1 && on_w[1].shape.depth == 0 && on_z.shape.depth == 0);
	test_check("current lighter shapes can be made ahead", port_vk_shapes_fits(&on_z.shape));
	on_z.shape.light = 1;
	test_check("old eight-vector shapes are skipped", !port_vk_shapes_fits(&on_z.shape));
	port_vk_light = 0;
	port_graphics.depth_target = NULL;
	D3D__RenderState[D3DRS_COLORWRITEENABLE] = D3D__RenderState[D3DRS_ZENABLE] = 0;
}

/* Count calls to port_triangle_perspective during depth image lookup.
   Expect none because the corner writer decides how to interpolate each triangle. */
static int perspective_calls;
int __real_port_triangle_perspective(struct port_triangle const *triangle);
int __wrap_port_triangle_perspective(struct port_triangle const *triangle)
{
	perspective_calls++;
	return __real_port_triangle_perspective(triangle);
}

static void test_draw_depth(void)
{
	BYTE bits[4];
	struct port_target target = { .width = 1, .height = 1, .pitch = 4 };
	struct port_pixel_state pixel = { .depth = PORT_VK_DEPTH_Z, .depth_bits = bits,
		.depth_width = 1, .depth_height = 1, .depth_pitch = 4 };
	struct port_triangle triangles[] = { { .w = { 2, 3, 4 } }, { .w = { 2, 2, 0 } } };
	struct port_vk_draw draw = { .target = &target, .pixel = &pixel, .depth_only = 1,
		.shape.depth = PORT_VK_DEPTH_Z, .triangles = triangles, .count = 2 };
	port_vk_depth_format = VK_FORMAT_D24_UNORM_S8_UINT;
	port_vulkan_images[0] = (struct port_vulkan_image){ .used = 1, .depth = 1, .width = 1, .height = 1, .pitch = 4 };
	perspective_calls = 0;
	test_check("finding the depth image skips per-triangle perspective tests",
		!port_vk_draw_depth(&draw) && draw.depth == &port_vulkan_images[0] && !perspective_calls);
	port_vulkan_images[0] = (struct port_vulkan_image){ 0 };
	port_vk_depth_format = 0;
}

/* Check how the pixel program selects fields, independently of the
   writer and the vertex shader checked together by corners_test. */
static void test_light_inputs(void)
{
	struct port_shader_key key = { 0 };
	struct port_light_layout layout = port_light_layout(&key);
	test_check("without a program only the vertex color follows position",
		layout.vectors == 2 && layout.input[0] == PORT_LIGHT_COLOR);
	key.program = key.fog = 1;
	key.final_abcd = PORT_REG_FOG;
	key.final_efg = 5;   /* flags, not a specular input */
	test_check("fog RGB is a constant", port_light_layout(&key).vectors == 1);
	key.final_abcd = PORT_REG_V1R0;
	key.final_efg = (16 | PORT_REG_FOG) << 8;
	layout = port_light_layout(&key);
	test_check("the final sum needs specular and G takes fog alpha", layout.vectors == 3 &&
		layout.input[0] == PORT_LIGHT_SPECULAR && layout.input[1] == PORT_LIGHT_FOG);
	key.fog = 0;
	test_check("disabled fog has no corner field", port_light_layout(&key).vectors == 2);
	key.final_abcd = key.final_efg = 0;
	key.combiners = 1;
	key.stage_rgb_in[0] = PORT_REG_V0;
	key.stage_alpha_in[0] = PORT_REG_V1 | 16;
	key.modes[0] = PORT_MODE_FLAT;
	key.modes[1] = PORT_MODE_DOT;
	key.modes[2] = PORT_MODE_COORDINATES;
	layout = port_light_layout(&key);
	test_check("both halves and unsampled coordinates and dot products", layout.vectors == 5 &&
		layout.input[0] == PORT_LIGHT_COLOR && layout.input[1] == PORT_LIGHT_SPECULAR &&
		layout.input[2] == PORT_LIGHT_TEXTURE + 1 && layout.input[3] == PORT_LIGHT_TEXTURE + 2);
	key.reads = 1;
	test_check("a flat stage needs coordinates when sampled", port_light_layout(&key).vectors == 6);
}

/* Compare all three corners with the old rule, rounding the assembled coordinates a second time.
   Include half steps, the origin, and both sides of the backend's rounding limit. */
static void test_light_places(void)
{
	struct port_shader_key const key = { 0 };
	struct port_vk_light_writer const writer = port_vk_light_writer(&key);
	struct port_pixel_state pixel = { .depth = D3DZB_USEW, .depth_far = 100 };
	struct port_triangle triangle = { .w = { 2, 3, 7 } };
	struct port_vk_corners from;
	float made[PORT_VULKAN_LIGHT_FLOATS], twice[PORT_VULKAN_LIGHT_FLOATS];
	int i, same = 1;
	for (i = -512; i <= 512; i++)
	{
		float const d = (float)i / (2 * PORT_RASTER_STEP);
		__m128 x = port_step_in_range(_mm_setr_ps(d, -17.25f + d, PORT_VK_SNAP_LIMIT + d, 0));
		__m128 y = port_step_in_range(_mm_setr_ps(-d, 479.5f + d, -PORT_VK_SNAP_LIMIT + d, 0));
		float a[4], b[4];
		int k;
		_mm_storeu_ps(a, x);
		_mm_storeu_ps(b, y);
		for (k = 0; k < 3; k++)
		{
			triangle.x[k] = a[k];
			triangle.y[k] = b[k];
			a[k] = port_vk_on_step(a[k]) / PORT_HOST_VIEWPORT_HALF;
			b[k] = port_vk_on_step(b[k]) / PORT_HOST_VIEWPORT_HALF;
		}
		port_vk_corners_of_triangle(&triangle, &from);
		port_vk_record_light(&pixel, &from, &writer, made, made);
		port_vk_light_store(&from, _mm_loadu_ps(a), _mm_loadu_ps(b), port_vk_light_depths(&pixel, &from), from.w, &writer, twice);
		same &= !memcmp(made, twice, 3 * writer.step * sizeof(float));
	}
	test_check("light corners keep the same words without a second rounding", same);
}

/* A vertex used both ways has just one slot. A far cut follows those
   slots, and only the six corners made by the cut are already finished. */
static void test_chip_numbers(void)
{
	struct port_shader_key const key = { 0 };
	struct port_vk_light_writer const writer = port_vk_light_writer(&key);
	struct port_pixel_state const pixel = { .depth = PORT_VK_DEPTH_W, .depth_far = 10 };
	struct port_vertex_out const v[] = { { .w = 3 }, { .w = 3 }, { .w = 3 }, { .w = 7 }, { .w = 12 } };
	unsigned const places[][3] = { {0,1,2}, {0,1,3}, {1,3,4} };
	float data[11 * PORT_PIXEL_CORNER_FLOATS];
	uint32_t numbers[12];
	struct port_vk_light_out out = { data, 2, 13, numbers, numbers + 12, &writer };
	port_vk_corner_mode = PORT_VK_CHIP;
	unsigned done = port_vk_record_lights(&pixel, NULL, v, 5, places, 3, &out);
	test_check("one raw vertex serves both equal and unequal w at a nonzero base",
		done == 3 && out.next == 13 && out.numbers == numbers + 12 && numbers[0] == 2 &&
		numbers[3] == (2 | PORT_VK_CORNER_USE_W) && numbers[5] == (5 | PORT_VK_CORNER_USE_W) &&
		data[2] == 1.0f / 3.0f);
	int cut = done == 3;
	for (unsigned i = 0; i < 6 && cut; i++)
		cut = numbers[6 + i] == ((7 + i) | PORT_VK_CORNER_FINISHED);
	test_check("both triangles made by a far cut have finished corners", cut);

	/* Force the gather path by leaving no room for a dense list and
	   a cut. Three distinct vertices wait for a fourth across the cut. */
	unsigned const sparse[][3] = { {0,1,2}, {1,3,4}, {0,1,3} };
	float small[15 * PORT_PIXEL_CORNER_FLOATS];
	uint32_t scattered[15];
	out = (struct port_vk_light_out){ small, 0, 15, scattered, scattered + 15, &writer };
	struct port_vertex_out many[16] = { 0 };
	memcpy(many, v, sizeof(v));
	done = port_vk_record_lights(&pixel, NULL, many, 16, sparse, 3, &out);
	test_check("a group of four depths can straddle six finished corners",
		done == 3 && out.next == 10 && scattered[9] == PORT_VK_CORNER_USE_W &&
		scattered[11] == (9 | PORT_VK_CORNER_USE_W) &&
		small[9 * writer.step + 2] == 1.0f / 7.0f);
	port_vk_corner_mode = PORT_VK_OWN;
}

/* For a constant z the lighter path can skip the fragment depth conversion.
   The corner itself must then carry exactly the fraction used by the clear. */
static void test_light_z(void)
{
	static DWORD const words[] = { 0, 1, 2, 0x800000, PORT_DEPTH_MAX - 1, PORT_DEPTH_MAX };
	struct port_triangle triangle = { .x = { 0, 1, 0 }, .y = { 0, 0, 1 }, .w = { 1, 1, 1 } };
	struct port_pixel_state pixel = { .depth = PORT_VK_DEPTH_Z };
	struct port_vulkan_image image = { .depth = 1 };
	int const saved = port_vk_depth_float;
	int floats;
	for (floats = 0; floats <= 1; floats++)
	{
		unsigned i;
		int match = 1;
		port_vk_depth_float = floats;
		for (i = 0; i < sizeof(words) / sizeof(words[0]); i++)
		{
			struct port_vk_corners from;
			triangle.z[0] = triangle.z[1] = triangle.z[2] = (float)words[i];
			port_vk_corners_of_triangle(&triangle, &from);
			match &= _mm_cvtss_f32(port_vk_light_depths(&pixel, &from)) == port_vk_depth_held(&image, words[i]);
		}
		test_check(floats ? "light z corners match float clears" : "light z corners match 24-bit clears", match);
	}
	port_vk_depth_float = saved;
}

/* Equal positive w values require division for texture planes but no perspective interpolation.
   With depth on w only the exact writer keeps the original w in the recorded corners. */
static void test_equal_w(void)
{
	struct port_shader_key const key = { 0 };
	struct port_vk_light_writer const writer = port_vk_light_writer(&key);
	struct port_triangle triangle = { .x = { 0, 1, 0 }, .y = { 0, 0, 1 }, .w = { 2, 2, 2 } };
	struct port_pixel_state pixel = { .depth = D3DZB_USEW, .depth_far = 10 };
	float exact[PORT_PIXEL_TRIANGLE_FLOATS] = { 0 }, light[PORT_VULKAN_LIGHT_FLOATS];
	unsigned long counts[5];
	struct port_vk_corners from;
	triangle.texture[0][0][0] = 6;
	pixel.samplers[0].on = 1;
	pixel.texture_modes[0] = PORT_MODE_CUBE;  /* A cube map needs planes even without perspective. */
	port_vulkan_record_test(&pixel, 0, &triangle, NULL, NULL, 1, exact, 0, counts);
	test_check("equal positive w divides the cube coordinates without perspective interpolation",
		counts[4] == 1 && exact[PORT_PIXEL_RECORD + PORT_PIXEL_RECORD_LOD_PLANES] == 3 &&
		exact[PORT_PIXEL_RECORD + PORT_PIXEL_RECORD_THROUGH_W] == 0);
	port_vk_corners_of_triangle(&triangle, &from);
	test_check("only the exact writer keeps equal w for depth on w",
		port_vk_record_light(&pixel, &from, &writer, light, light) == PORT_VK_WITHIN &&
		exact[PORT_PIXEL_CORNER_W] == 2 && light[PORT_PIXEL_CORNER_W] == 1);

	/* Depth on z leaves the decision to divide entirely to the three w values. */
	pixel.depth = PORT_VK_DEPTH_Z;
	port_vulkan_record_test(&pixel, 0, &triangle, NULL, NULL, 1, exact, 0, counts);
	test_check("equal positive w still divides the cube coordinates with depth on z",
		exact[PORT_PIXEL_RECORD + PORT_PIXEL_RECORD_LOD_PLANES] == 3 && exact[PORT_PIXEL_CORNER_W] == 1);
	triangle.w[2] = 0;
	port_vulkan_record_test(&pixel, 0, &triangle, NULL, NULL, 1, exact, 0, counts);
	test_check("one zero w leaves all cube coordinates undivided with depth on z",
		exact[PORT_PIXEL_RECORD + PORT_PIXEL_RECORD_LOD_PLANES] == 6 &&
		exact[PORT_PIXEL_RECORD + PORT_PIXEL_RECORD_THROUGH_W] == 0);
}

/* Try the exact end of the carry buffer, then cross it by one byte or by a full 32-bit wrap. */
static void test_carry_bounds(void)
{
	struct port_vulkan_image image = { .width = 8, .height = 8, .pitch = 32,
		.physical = PORT_VULKAN_CARRY_BYTES - 256 };
	test_check("a packed image fits up to the last byte", port_vk_carriable(&image));
	image.swizzled = 1;
	test_check("a packed swizzled image needs the ordering shader",
		!port_vk_carriable(&image) && port_vk_swizzled_carriable(&image));
	image.physical++;
	test_check("one byte beyond the buffer needs memory", !port_vk_swizzled_carriable(&image));
	image.swizzled = 0;
	image.physical = 0;
	image.height = 1u << 27;
	test_check("carry size uses the full product", !port_vk_carriable(&image));
	image.height = 8;
	image.pitch++;
	test_check("row padding prevents a direct copy", !port_vk_carriable(&image) && port_vk_image_end(&image) == 33 * 8);
	image.pitch--;
	image.shadow = (unsigned char *)&image;
	test_check("the software comparison keeps its own copy", !port_vk_carriable(&image));
}

/* A failed wait stops a download. A discard still removes the superseded bytes. */
static void test_carry_split(void)
{
	struct port_vulkan_image image = { .physical = 4, .pitch = 4, .height = 1 };
	int i;
	port_vk_ranges_add(&port_vk_carried, 0, 12);
	for (i = 1; i < PORT_VULKAN_RANGES - 1; i++)
		port_vk_ranges_add(&port_vk_carried, 12 + 2 * i, 13 + 2 * i);
	port_vk_hung = 1;
	test_check("a failed wait leaves the original range for a later download",
		!port_vk_copy_back(&image, PORT_DOWNLOAD_RETIRED) && port_vk_carried.count == PORT_VULKAN_RANGES - 1 &&
		port_vk_ranges_overlap(&port_vk_carried, 4, 8));
	port_vk_carry_drop(4, 8);
	test_check("discard can still split into the last free slot", port_vk_carried.count == PORT_VULKAN_RANGES &&
		!port_vk_ranges_overlap(&port_vk_carried, 4, 8) && port_vk_ranges_overlap(&port_vk_carried, 0, 4) &&
		port_vk_ranges_overlap(&port_vk_carried, 8, 12));
	port_vk_hung = 0;
	port_vk_carried.count = 0;
}

/* Check that the texture key records signed channels, that each channel
   uses its own divisor and that the upload includes every volume slice.
   The volume forces the float decoder. A white texel maps to each
   channel's divisor. */
static void test_texture_keys(void)
{
	DWORD white = 0xffffffffu;
	struct port_sampler sampler = { .width = 1, .height = 1, .volume = 1, .depth = 1, .format = D3DFMT_A8R8G8B8,
		.bits = (BYTE const *)&white, .kind = PORT_TEXEL_ARGB8888, .signs = 2 };
	struct port_vulkan_texture texture;
	struct port_vk_texture_upload upload;
	float by[4] = { 15, 255, 63, 31 };
	BYTE bytes[4];
	port_vk_texture_init_from_sampler(&texture, &sampler, 16, NULL);
	test_check("a signed texture matches its own key", port_vk_texture_has_key(&texture, &sampler, 1, 16));
	sampler.signs = 0;
	test_check("the same bytes read unsigned need another key", !port_vk_texture_has_key(&texture, &sampler, 1, 16));
	test_check("channel divisors select independent tables", port_vk_texels_to_bytes(&sampler, 0, 0, 1, by, bytes) &&
		bytes[0] == 15 && bytes[1] == 255 && bytes[2] == 63 && bytes[3] == 31);
	by[2] = 17;
	test_check("unknown divisor refuses byte encoding", !port_vk_texels_to_bytes(&sampler, 0, 0, 1, by, bytes));
	sampler.mip_levels = 3;
	sampler.depth = 4;
	sampler.mips[1] = (struct port_sampler_level){ .width = 1, .height = 1, .depth = 2 };
	sampler.mips[2] = (struct port_sampler_level){ .width = 1, .height = 1 };
	port_vk_measure_texture(&sampler, &upload);
	test_check("volume levels need four, two and one slice", upload.runs == 1 && upload.need == 7 * 16);
}

/* A signed zero is stored as 128. Check each sign against both the encoded mip and the shader's scale and bias. */
static void test_signed_channels(void)
{
	DWORD pixels[3] = { 0, 0, 0 };
	struct port_sampler sampler = { .width = 2, .height = 1, .bytes = 4, .pitch = 8, .mip_levels = 2,
		.bits = (BYTE const *)pixels, .kind = PORT_TEXEL_ARGB8888 };
	struct port_pixel_state pixel = { 0 };
	struct port_shader_key shape = { 0 };
	struct port_vulkan_texture texture = { .texel_bytes = PORT_VK_BYTE_TEXEL, .divisors = { 15, 31, 63, 255 } };
	struct port_vulkan_texture *textures[PORT_TEXTURE_STAGES] = { &texture };
	float uniforms[PORT_VULKAN_UNIFORM_SLOT / sizeof(float)] = { 0 };
	float const *scale = uniforms + 4 * PORT_U_LIGHT_SCALE;
	unsigned const signs[4] = { 2, 4, 8, 1 };
	int good = 1;
	sampler.mips[1] = (struct port_sampler_level){ .width = 1, .height = 1, .pitch = 4, .offset = 8 };
	for (int channel = 0; channel < 4; channel++)
	{
		BYTE bytes[8];
		memset(bytes, 1, sizeof(bytes));
		texture.biased = sampler.signs = signs[channel];
		good &= port_vk_texels_rounded(&sampler, 1, 0, bytes) && bytes[4] == 1;
		port_vk_light_numbers(&pixel, &shape, textures, uniforms);
		for (int c = 0; c < 4; c++)
			good &= c == channel ? bytes[c] == 128 && scale[c] == 2 && scale[4 + c] == -256.0f / 255.0f :
				bytes[c] == 0 && scale[c] == 255.0f / texture.divisors[c] && scale[4 + c] == 0;
	}
	test_check("each signed RGBA channel has its own byte offset and shader correction", good);
}

/* Capture the image description and refuse allocation before the test needs device memory. */
static VkImageCreateInfo requested_image;
static VkResult PORT_VKAPI test_new_image(VkDevice device, VkImageCreateInfo const *info, void const *allocator,
	VkImage *image)
{
	requested_image = *info;
	return VK_ERROR_OUT_OF_DEVICE_MEMORY;
}

/* Check that each image's usage follows its own read flag. Device setup enables depth reads only with color reads. */
static void test_image_usage(void)
{
	struct port_vulkan_image target = { .width = 8, .height = 6 };
	int depth, reads;
	vkCreateImage = test_new_image;
	for (depth = 0; depth <= 1; depth++)
		for (reads = 0; reads <= 1; reads++)
		{
			VkFlags expected = depth ? PORT_VK_DEPTH_USES : PORT_VK_COLOR_USES;
			if (reads)
				expected |= VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT;
			target.depth = depth;
			port_vk_depth_reads = depth ? reads : !reads;
			port_vk_blend_reads = !port_vk_depth_reads;
			requested_image.usage = 0;
			port_vk_image_with_memory(&target, depth ? VK_FORMAT_D24_UNORM_S8_UINT : VK_FORMAT_B8G8R8A8_UNORM);
			test_check(depth ? "depth image uses match the early test" : "color image uses match shader blending",
				requested_image.usage == expected && requested_image.imageType == VK_IMAGE_TYPE_2D &&
				requested_image.extent.width == 8 && requested_image.extent.height == 6 &&
				requested_image.extent.depth == 1 && requested_image.arrayLayers == 1 && requested_image.mipLevels == 1);
		}
	port_vk_depth_reads = port_vk_blend_reads = 0;
}

/* Capture both ends of the texture barrier as the driver receives them. */
static VkFlags from_stage, to_stage;
static VkImageMemoryBarrier texture_barrier;
static void PORT_VKAPI test_record_barrier(VkCommandBuffer commands, VkFlags from, VkFlags to, VkFlags flags,
	uint32_t memory_count, void const *memory, uint32_t buffer_count, void const *buffers,
	uint32_t image_count, VkImageMemoryBarrier const *images)
{
	from_stage = from;
	to_stage = to;
	if (image_count == 1)
		texture_barrier = images[0];
}

/* Follow one texture through its first upload, a shader read and a second upload. */
static void test_texture_layouts(void)
{
	struct port_vulkan_texture texture = { .levels = 3, .layers = 6, .layout = VK_IMAGE_LAYOUT_UNDEFINED };
	vkCmdPipelineBarrier = test_record_barrier;
	port_vk_texture_layout(NULL, &texture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	test_check("first upload has no prior access and covers every level and face",
		from_stage == VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT && !texture_barrier.srcAccessMask &&
		texture_barrier.subresourceRange.levelCount == 3 && texture_barrier.subresourceRange.layerCount == 6);
	port_vk_texture_layout(NULL, &texture, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	test_check("shader reads wait for the upload", from_stage == VK_PIPELINE_STAGE_TRANSFER_BIT &&
		texture_barrier.srcAccessMask == VK_ACCESS_TRANSFER_WRITE_BIT && to_stage == VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT &&
		texture_barrier.dstAccessMask == VK_ACCESS_SHADER_READ_BIT);
	port_vk_texture_layout(NULL, &texture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	test_check("another upload waits for shader reads", from_stage == VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT &&
		texture_barrier.srcAccessMask == VK_ACCESS_SHADER_READ_BIT && to_stage == VK_PIPELINE_STAGE_TRANSFER_BIT &&
		texture_barrier.dstAccessMask == VK_ACCESS_TRANSFER_WRITE_BIT);
}

/* Inspect the requested view without giving the texture table a live handle. */
static VkImageViewCreateInfo requested_view;
static VkResult PORT_VKAPI test_new_view(VkDevice device, VkImageViewCreateInfo const *info, void const *allocator,
	VkImageView *view)
{
	requested_view = *info;
	return VK_ERROR_OUT_OF_DEVICE_MEMORY;
}

/* Give the image a handle and memory, then refuse its view to exercise cleanup halfway through creation. */
static VkResult PORT_VKAPI make_test_image(VkDevice device, VkImageCreateInfo const *info, void const *allocator,
	VkImage *image)
{
	requested_image = *info;
	*image = 2;
	return VK_SUCCESS;
}

static void PORT_VKAPI image_requirements(VkDevice device, VkImage image, VkMemoryRequirements *requirements)
{
	*requirements = (VkMemoryRequirements){ .size = TEST_ALLOCATION_BYTES, .alignment = 1, .memoryTypeBits = 1u << 3 };
}

static int refuse_image_bind;
static VkResult PORT_VKAPI bind_test_image(VkDevice device, VkImage image, VkDeviceMemory memory, VkDeviceSize offset)
{
	return !refuse_image_bind && image == 2 && memory == 1 && !offset ? VK_SUCCESS : VK_ERROR_OUT_OF_DEVICE_MEMORY;
}

/* Record the handles in release order, one digit per handle. */
static unsigned released;
static void PORT_VKAPI release_handle(VkDevice device, uint64_t handle, void const *allocator)
{
	released = 10 * released + (unsigned)handle;
}

static void test_cube_views(void)
{
	static struct
	{
		char const *what;
		DWORD shape;
		int light;
		DWORD layers, view;
	} const cases[] = {
		{ "a cube read repeats a rectangular image", 2 << 4, 1, 1, VK_IMAGE_VIEW_TYPE_2D },
		{ "a cube read repeats the first rectangular slice", (3 << 4) | (1 << 28), 1, 1, VK_IMAGE_VIEW_TYPE_2D },
		{ "six square faces use the card's cube", (2 << 4) | PORT_FORMAT_CUBEMAP | (1 << 24), 1, 6, VK_IMAGE_VIEW_TYPE_CUBE },
		{ "six distinct rectangular faces stay in software", (2 << 4) | PORT_FORMAT_CUBEMAP, 1, 0, 0 },
		{ "the exact shader still selects an array layer", 2 << 4, 0, 6, VK_IMAGE_VIEW_TYPE_2D_ARRAY }
	};
	struct D3DBaseTexture header = { .Data = PORT_PHYSICAL_START };
	int const light = port_vk_light;
	port_graphics.textures[0] = &header;
	for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); i++)
	{
		struct port_sampler s;
		struct port_vulkan_texture texture;
		struct port_vk_texture_upload upload;
		int const cube = cases[i].view == VK_IMAGE_VIEW_TYPE_CUBE;
		port_vk_light = cases[i].light;
		header.Format = (D3DFMT_A8R8G8B8 << 8) | (1 << 16) | (3 << 20) | (2 << 24) | cases[i].shape;
		port_sampler_setup(0, &s, PORT_IMAGE_CUBE);
		port_vk_measure_texture(&s, &upload);
		DWORD const fixed = port_vk_fixed_of(&s, PORT_MODE_CUBE, 0, 0, NULL, 0);
		requested_image.arrayLayers = requested_view.image = 0;
		port_vk_texture_create(&texture, &s, PORT_VK_FLOAT_TEXEL, NULL);
		if (!cases[i].layers)
			test_check(cases[i].what, s.on && s.face_bytes && !requested_image.arrayLayers && !requested_view.image);
		else
			test_check(cases[i].what, s.on && s.cube && upload.faces == cases[i].layers &&
				requested_image.arrayLayers == upload.faces && !!(requested_image.flags & VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT) == cube &&
				requested_view.image && requested_view.viewType == cases[i].view &&
				(!port_vk_light || PORT_LIGHT_KIND_OF(fixed) == (cube ? PORT_IMAGE_CUBE : PORT_IMAGE_FLAT)));
		port_vk_texture_destroy(&texture);
	}
	port_graphics.textures[0] = NULL;
	port_vk_light = light;
}

static void test_image_views(void)
{
	struct port_vulkan_image depth = { .used = 1, .depth = 1, .width = 8, .height = 4 };
	struct port_sampler sampler = { .mip_levels = 3, .format = PORT_VK_LINEAR_XRGB8888 };
	vkCreateImage = make_test_image;
	vkGetImageMemoryRequirements = image_requirements;
	vkAllocateMemory = allocate;
	port_vk_memory.memoryTypeCount = 4;
	port_vk_memory.memoryTypes[3].propertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
	port_vk_kinds_usable = 1u << 3;
	vkBindImageMemory = bind_test_image;
	vkCreateImageView = test_new_view;
	vkDestroyImage = vkFreeMemory = release_handle;
	refuse_image_bind = 1;
	requested_view.image = 0;
	released = 0;
	test_check("a failed bind frees the copy without asking for a view",
		!port_vk_copy_make(&sampler, &depth, 1, sampler.format, PORT_VK_COPY_LEVELS) &&
		!requested_view.image && released == 21);
	refuse_image_bind = 0;
	released = 0;
	test_check("a refused stencil view releases its single-channel image and memory",
		!port_vk_stencils_make(&depth) && !depth.stencils && released == 21 &&
		requested_view.image == 2 && requested_view.format == VK_FORMAT_R8_UNORM &&
		requested_view.viewType == VK_IMAGE_VIEW_TYPE_2D && requested_view.subresourceRange.levelCount == 1 &&
		requested_view.subresourceRange.layerCount == 1 &&
		requested_view.subresourceRange.aspectMask == VK_IMAGE_ASPECT_COLOR_BIT);
	released = 0;
	test_check("the opaque target copy exposes all mip levels",
		!port_vk_copy_make(&sampler, &depth, 1, sampler.format, PORT_VK_COPY_LEVELS) && released == 21 &&
		requested_image.extent.width == 8 && requested_image.extent.height == 4 && requested_image.mipLevels == 3 &&
		requested_image.usage == (VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT) &&
		requested_view.image == 2 && requested_view.format == VK_FORMAT_B8G8R8A8_UNORM &&
		requested_view.subresourceRange.levelCount == 3 && requested_view.components.a == VK_COMPONENT_SWIZZLE_ONE);
	sampler.format = PORT_SHADOW_FORMAT;
	released = 0;
	test_check("a raw depth copy reads one float in every channel",
		!port_vk_copy_make(&sampler, &depth, 2, sampler.format, PORT_VK_COPY_RAW) && released == 21 &&
		requested_image.format == VK_FORMAT_R32_SFLOAT && requested_view.format == requested_image.format &&
		requested_image.mipLevels == 1 && requested_view.subresourceRange.levelCount == 1 &&
		requested_view.components.r == VK_COMPONENT_SWIZZLE_R && requested_view.components.g == VK_COMPONENT_SWIZZLE_R &&
		requested_view.components.b == VK_COMPONENT_SWIZZLE_R && requested_view.components.a == VK_COMPONENT_SWIZZLE_R);
	test_cube_views();
	port_vk_texture_top = 0;
}

/* Number handles in the order in which they must be released. A view of a target borrows the image. */
static void test_image_release(void)
{
	struct port_vulkan_image depth = { .used = 1, .depth = 1 };
	struct port_vulkan_image *other = &port_vulkan_images[0];
	struct port_vulkan_texture texture = { .used = 1, .view = 1, .image = 2, .target = other };
	vkDestroyFramebuffer = vkDestroyImageView = vkDestroyImage = vkDestroyBuffer = vkFreeMemory = release_handle;
	released = 0;
	port_vk_texture_destroy(&texture);
	test_check("a texture releases its view and leaves the target image alive", released == 1 && !texture.used);
	texture = (struct port_vulkan_texture){ .used = 1, .view = 1, .image = 2, .memory = 3 };
	released = 0;
	port_vk_texture_destroy(&texture);
	test_check("a texture releases its own image before its memory", released == 123 && !texture.used);
	depth.framebuffer = 1;
	depth.both_framebuffer = 2;
	*other = (struct port_vulkan_image){ .used = 1, .both_framebuffer = 3, .both_depth_view = 4 };
	depth.view = 4;
	depth.depth_view = 5;
	depth.image = 6;
	depth.image_memory = 7;
	depth.staging = 8;
	depth.staging_memory = 9;
	released = 0;
	port_vk_image_destroy(&depth);
	port_vk_image_destroy(&depth);
	test_check("target destruction releases all framebuffers before the views and frees each handle once",
		released == 123456789 && !depth.used && !other->both_framebuffer && !other->both_depth_view);
	memset(other, 0, sizeof(*other));
}

static VkResult PORT_VKAPI fail_command_end(VkCommandBuffer commands)
{
	return VK_ERROR_OUT_OF_DEVICE_MEMORY;
}

static void PORT_VKAPI destroy_after_wait(VkDevice device, VkImage image, void const *allocator)
{
	test_check("the earlier frame finishes before its image is destroyed",
		waited_count == 1 && waited_fences[0] == port_vk_fences[1] && wait_result == VK_SUCCESS);
	release_handle(device, image, allocator);
}

/* The first frame still uses this target when the next command buffer cannot be ended. */
static void test_image_in_use(void)
{
	struct port_vulkan_image target = { .used = 1, .image = 1 };
	vkCmdPipelineBarrier = test_record_barrier;
	vkEndCommandBuffer = fail_command_end;
	vkDestroyImage = destroy_after_wait;
	vkWaitForFences = test_wait_fences;
	port_vk_fences[1] = 1;
	port_vk_idle_fence = 2;
	port_vk_pending[1] = port_vk_given_since_flush = port_vk_recording = 1;
	port_vk_numbers[1] = ++port_vk_submitted;
	waited_count = released = 0;
	port_vk_image_destroy(&target);
	test_check("a failed command buffer still allows safe cleanup", released == 1 && !target.used);

	/* A reset fails before submission. Neither wait can confirm that the older frame is done. */
	target = (struct port_vulkan_image){ .used = 1, .image = 2 };
	reset_result = wait_result = VK_ERROR_OUT_OF_HOST_MEMORY;
	waited_count = released = 0;
	port_vk_image_destroy(&target);
	test_check("a refused reset and failed waits leave the older picture's image with the driver",
		port_vk_hung && waited_count == 1 && waited_fences[0] == port_vk_fences[1] &&
		!port_vk_idle_out && !released && !target.used);
	port_vk_leave_all(0);
	reset_result = VK_SUCCESS;

	/* A previous flush submitted work but could not wait for it. The wait fails again. */
	target = (struct port_vulkan_image){ .used = 1, .image = 2 };
	port_vk_pending[1] = port_vk_given_since_flush = 0;
	port_vk_idle_out = 1;
	wait_result = VK_ERROR_OUT_OF_HOST_MEMORY;
	waited_count = released = 0;
	port_vk_image_destroy(&target);
	test_check("a failed wait leaves the image with the driver and clears its slot",
		waited_count == 1 && waited_fences[0] == port_vk_idle_fence && !released && !target.used);
	port_vk_leave_all(0);
	wait_result = VK_SUCCESS;
}

static void test_pair_shapes(void)
{
	DWORD const volume = (0x28 << 8) | (1 << 16) | (3 << 4) | (1 << 28);
	struct D3DBaseTexture header = { .Data = PORT_PHYSICAL_START };
	struct port_level_pass const pass = { 0 };
	struct port_vk_shape_record record;
	struct port_vulkan_texture texture;
	struct port_sampler s;
	BYTE const pair[] = { 0, 0, 0xfe, 0xc0 };
	BYTE bytes[4];
	float by[4];
	port_graphics.textures[0] = &header;
	D3D__TextureState[0][D3DTSS_COLORSIGN] = 12u << 28;
	for (int linear = 0; linear <= 1; linear++)
	{
		header.Format = linear ? (0x17 << 8) | (1 << 16) | (2 << 4) : volume;
		port_sampler_setup(0, &s, PORT_IMAGE_VOLUME);
		s.bits = linear ? pair + 2 : pair;
		port_vk_texture_init_from_sampler(&texture, &s, port_vk_texel_encoding(&s, by), by);
		test_check(linear ? "signed linear pair in a volume" : "signed swizzled pair in a volume",
			s.on && s.volume && s.depth == (linear ? 1 : 2) && texture.texel_bytes == PORT_VK_BYTE_TEXEL &&
			port_vk_texels_rounded(&s, 0, !linear, bytes) &&
			!memcmp(bytes, (BYTE[]){254, 64, 126, 192}, 4) && texture.biased == 12);
	}
	header.Format = (0x28 << 8) | (1 << 16) | (2 << 4) | PORT_FORMAT_CUBEMAP;
	port_graphics.has_pixel_shader_program = 1;
	port_graphics.pixel_shader_program.PSTextureModes = PORT_MODE_CUBE;
	D3D__TextureState[0][D3DTSS_ADDRESSU] = D3DTADDRESS_BORDER;
	D3D__TextureState[0][D3DTSS_MAGFILTER] = D3DTEXF_LINEAR;
	port_vk_float_linear = 1;
	test_check("a filterable cube gets a pipeline", port_vk_pass_record(&pass, &record) && record.shape.reads == 1);
	port_vk_float_linear = 0;
	test_check("a cube needing software takes no pipeline slot", !port_vk_pass_record(&pass, &record));
	port_graphics.pixel_shader_program.PSTextureModes = PORT_MODE_FLAT;
	test_check("a flat float texture can filter by hand", port_vk_pass_record(&pass, &record) &&
		(record.shape.fixed[0] & PORT_FIXED_SET));
	header.Format = volume;
	port_graphics.pixel_shader_program.PSTextureModes = PORT_MODE_VOLUME;
	test_check("a volume rounded to bytes keeps its pipeline", port_vk_pass_record(&pass, &record) &&
		record.shape.reads == 1 && !(record.shape.fixed[0] & PORT_FIXED_SET));
	port_graphics.has_pixel_shader_program = port_graphics.pixel_shader_program.PSTextureModes = 0;
	port_graphics.textures[0] = NULL;
	memset(D3D__TextureState[0], 0, sizeof(D3D__TextureState[0]));
}

/* Staging may still supply floats after the first choice of bytes. */
static void test_pair_filtering(void)
{
	static struct
	{
		char const *what;
		DWORD format, mag, min, mip, address;
		DWORD can_filter, bytes, by_hand_if_floats;
	} const cases[] = {
		{ "the card can filter pairs as floats", 0x28, 2, 2, 2, D3DTADDRESS_WRAP, 1, 16, 0 },
		{ "point reads keep floats", 0x17, 1, 1, 0, D3DTADDRESS_CLAMP, 0, 16, 0 },
		{ "magnifying pairs in rows", 0x17, 2, 1, 0, D3DTADDRESS_CLAMP, 0, 4, 1 },
		{ "minifying swizzled pairs", 0x28, 1, 2, 0, D3DTADDRESS_WRAP, 0, 4, 1 },
		{ "filtering between levels alone", 0x28, 1, 1, 2, D3DTADDRESS_WRAP, 0, 4, 1 },
		{ "a border keeps its own color", 0x28, 2, 2, 0, D3DTADDRESS_BORDER, 0, 16, 1 }
	};
	int const linear = port_vk_float_linear;
	for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); i++)
	{
		struct port_sampler s = { .format = cases[i].format, .kind = PORT_TEXEL_PAIR + 12,
			.mag_filter = cases[i].mag, .min_filter = cases[i].min, .mip_filter = cases[i].mip,
			.address_u = cases[i].address };
		float by[4];
		port_vk_float_linear = cases[i].can_filter;
		test_check(cases[i].what, port_vk_texel_encoding(&s, by) == cases[i].bytes &&
			(cases[i].bytes != 4 || port_vk_byte_signs(&s) == 12) &&
			port_vk_light_by_hand(&s, 0, 1, 0) == cases[i].by_hand_if_floats);
	}
	test_pair_shapes();
	port_vk_float_linear = linear;
}

/* Check both paths at the boundary of the table of formats that failed byte encoding. */
static void test_texel_encoding(void)
{
	struct port_sampler s = { .format = D3DFMT_A8R8G8B8 };
	float by[4];
	int const mode = port_vk_texture_bytes_mode;
	port_vk_texture_bytes_mode = 1;
	test_check("unsigned color fits in bytes", port_vk_texel_encoding(&s, by) == 4 && by[0] == 255);
	s.signs = 8;
	test_check("a signed channel needs floats on the exact path", port_vk_texel_encoding(&s, by) == 16);
	s.signs = 16;
	test_check("only the four channel bits request rounding", !port_vk_rounds(&s) && port_vk_texel_encoding(&s, by) == 16);
	s.signs = 0;
	s.format = 0x05;
	test_check("RGB565 keeps the independent channel divisors", port_vk_texel_encoding(&s, by) == 4 &&
		by[0] == 31 && by[1] == 63 && by[2] == 31 && by[3] == 255);
	port_vk_bytes_refused[s.format] = 1;
	test_check("a refused format needs floats on the exact path", port_vk_texel_encoding(&s, by) == 16);
	port_vk_light = 1;
	test_pair_filtering();
	test_check("the lighter path rounds a refused format", port_vk_texel_encoding(&s, by) == 4);
	port_vk_bytes_refused[s.format] = 0;
	s.format = sizeof(port_vk_bytes_refused);
	test_check("a format beyond the table rounds without a lookup", port_vk_texel_encoding(&s, by) == 4);
	port_vk_light = 0;
	test_check("a format beyond the table takes floats on the exact path", port_vk_texel_encoding(&s, by) == 16);
	port_vk_texture_bytes_mode = mode;
}

/* Reuse a view only for the target's layout. A swizzled mip read needs a target for each level.
   In the calls, 7 to 11 are draw numbers and 16 is the address of the target that the draw draws into. */
static void test_target_reads(void)
{
	struct port_vulkan_image *held = &port_vulkan_images[0];
	struct port_vulkan_texture *view = &port_vk_textures[0];
	struct port_sampler sampler = { .width = 2, .height = 2, .pitch = 8, .format = D3DFMT_A8R8G8B8, .swizzled = 1 };
	*held = (struct port_vulkan_image){ .used = 1, .swizzled = 1, .width = 2, .height = 2, .pitch = 8,
		.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
	*view = (struct port_vulkan_texture){ .used = 1, .format = sampler.format, .target = held };
	port_vk_texture_top = port_vk_recording = 1;
	test_check("matching swizzled target reuses its view", port_vk_target_texture(&sampler, 7, 16) == view);
	sampler.mip_reads = 1;
	sampler.mip_levels = 2;
	sampler.mips[1].offset = 16;
	test_check("a missing mip target prevents reuse", !port_vk_target_texture(&sampler, 8, 16));
	sampler.mip_reads = sampler.swizzled = 0;
	test_check("swizzled format needs swizzled addressing", !port_vk_target_texture(&sampler, 8, 16));
	sampler.linear = 1;
	sampler.format = view->format = PORT_VK_LINEAR_ARGB8888;
	test_check("a linear format cannot read a swizzled target", !port_vk_target_texture(&sampler, 8, 16));
	held->swizzled = 0;
	test_check("matching linear target reuses its view", port_vk_target_texture(&sampler, 8, 16) == view);
	sampler.pitch++;
	test_check("linear rows must have the same pitch", !port_vk_target_texture(&sampler, 9, 16));
	vkCreateImageView = test_new_view;
	held->image = 7;
	sampler.pitch = held->pitch;
	test_check("a target view keeps the alpha of ARGB pixels",
		!port_vk_target_view(&sampler, held, 10, sampler.format) && requested_view.image == held->image &&
		requested_view.format == VK_FORMAT_B8G8R8A8_UNORM && !requested_view.components.a &&
		requested_view.subresourceRange.aspectMask == VK_IMAGE_ASPECT_COLOR_BIT &&
		requested_view.subresourceRange.levelCount == 1 && requested_view.subresourceRange.layerCount == 1);
	sampler.format = PORT_VK_LINEAR_XRGB8888;
	test_check("a target view makes XRGB pixels opaque",
		!port_vk_target_view(&sampler, held, 11, sampler.format) && requested_view.components.a == VK_COMPONENT_SWIZZLE_ONE);
	port_vk_texture_top = port_vk_recording = 0;
	memset(held, 0, sizeof(*held));
	memset(view, 0, sizeof(*view));
}

/* A failed attempt to make room stops the draw, but an empty draw needs no room. */
static void test_record_failure(void)
{
	struct port_vulkan_image image = { .width = 1, .height = 1 };
	struct port_pixel_state pixel = { 0 };
	struct port_vk_draw draw = { .pixel = &pixel, .drawn = &image, .x1 = 1, .y1 = 1 };
	struct port_vulkan_pipeline entry = { 0 };
	port_vk_pipeline_table = &entry;
	port_vk_pipeline_last = 0;
	port_vulkan_state = port_vk_hung = 1;
	port_vk_uniform_used = PORT_VULKAN_UNIFORM_SLOTS;
	test_check("empty draw skips a full ring", port_vk_draw_record(&draw));
	port_vk_light = 1;
	port_pixel_counts.past_level0 = 7;
	test_check("light draws leave the exact writer's level count alone",
		port_vk_draw_record(&draw) && port_pixel_counts.past_level0 == 7);
	port_pixel_counts.past_level0 = 0;
	port_vk_light = 0;
	draw.count = 1;
	test_check("a failed ring turn stops recording", !port_vk_draw_record(&draw));
	port_vk_pipeline_table = NULL;
	port_vulkan_state = port_vk_hung = port_vk_uniform_used = 0;
}

/* Count releases of temporary modules, including after a pipeline failure. */
static unsigned modules_destroyed;
static void PORT_VKAPI destroy_module(VkDevice device, VkShaderModule module, void const *allocator)
{
	__atomic_add_fetch(&modules_destroyed, 1, __ATOMIC_RELAXED);
}

static VkResult PORT_VKAPI create_module(VkDevice device, VkShaderModuleCreateInfo const *info,
	void const *allocator, VkShaderModule *module)
{
	*module = 1;
	return info->codeSize ? VK_SUCCESS : VK_ERROR_OUT_OF_DEVICE_MEMORY;
}

/* Refuse the first pipeline, then accept the next. */
static VkResult PORT_VKAPI create_pipeline(VkDevice device, VkPipelineCache cache, uint32_t count,
	VkGraphicsPipelineCreateInfo const *info, void const *allocator, VkPipeline *pipeline)
{
	if (!modules_destroyed)
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	*pipeline = 2;
	return VK_SUCCESS;
}

static void test_worker_pipeline(void)
{
	struct port_vk_shape_record record = { 0 };
	vkCreateShaderModule = create_module;
	vkCreateGraphicsPipelines = create_pipeline;
	vkDestroyShaderModule = destroy_module;
	test_check("a refused pipeline releases its module", !port_vk_shapes_make(&record) && modules_destroyed == 1);
	test_check("a successful pipeline releases its module", port_vk_shapes_make(&record) == 2 && modules_destroyed == 2);
	record.shape.light = PORT_LIGHT_VERSION;
	test_check("a lighter pipeline made ahead releases both modules",
		port_vk_shapes_make(&record) == 2 && modules_destroyed == 4);
}

/* Check when a shader's slot is freed and used again. A refusal is a table entry whose pipeline the driver did not
   make. A refusal has no shader reference. Two refusals may share a slot with each other or with a live pipeline. */
static void test_shader_slots(void)
{
	static struct port_vulkan_shader shaders[2];
	static struct port_vulkan_pipeline entries[3];
	struct port_vk_shape_record record = { 0 };
	unsigned long counts[5];
	int i;
	port_vk_shaders = shaders;
	port_vk_pipeline_table = entries;
	port_vk_pixel_ready = 1;
	port_vk_shader_count = 2;
	port_vk_pipeline_count = 3;
	shaders[1].pipelines = 2;
	entries[2].key.shader = 1;
	port_vk_refusals_forget();
	test_check("only the unreferenced shader leaves with the refusals", !port_vk_pipeline_count &&
		port_vk_shaders_gone == 1 && shaders[0].gone && shaders[1].pipelines == 2);
	port_vk_shader_leave(1);
	test_check("a shared shader stays until the last reference", !shaders[1].gone && shaders[1].pipelines == 1);
	port_vk_shader_leave(1);
	test_check("the last pipeline releases the slot", shaders[1].gone && port_vk_shaders_gone == 2);
	port_vk_own_done = 1;
	record.shape.fixed[0] = PORT_FIXED_SET;
	/* A search for a missing key checks the hinted slot first, then both slots.
	   That makes three failed hash comparisons per search. */
	test_check("looking for an open shape allocates nothing and counts one lookup",
		port_vk_pipeline_open(&record) < 0 && port_vk_shaders_gone == 2 &&
		port_vk_lookups[0] == 1 && port_vk_lookups[1] == 3 && port_vk_lookups[2] == 0);
	test_check("a normal lookup reuses the free slot and counts the hit",
		port_vk_shader_of(&record.shape) == 0 && port_vk_shader_of(&record.shape) == 0 &&
		port_vk_lookups[0] == 3 && port_vk_lookups[1] == 6 && port_vk_lookups[2] == 1);
	for (i = 0; i < 5; i++)
		port_vk_shapes_counts[i] = i + 1;
	port_vulkan_shapes_counts(counts);
	test_check("the five shape counters keep their order", !memcmp(counts, port_vk_shapes_counts, sizeof(counts)));
	port_vk_own_done = port_vk_pixel_ready = port_vk_shader_count = port_vk_shaders_gone = 0;
	memset(port_vk_shapes_counts, 0, sizeof(port_vk_shapes_counts));
	memset(port_vk_lookups, 0, sizeof(port_vk_lookups));
}

static int orders;
int __real_pthread_create(pthread_t *thread, pthread_attr_t const *attr, void *(*start)(void *), void *argument);

/* The order and hung driver tests run real threads. The worker count test
   simulates two successful starts followed by a refusal. */
int __wrap_pthread_create(pthread_t *thread, pthread_attr_t const *attr, void *(*start)(void *), void *argument)
{
	if (orders)
		return __real_pthread_create(thread, attr, start, argument);
	return (intptr_t)argument >= 2;
}

static void test_shapes(void)
{
	static struct port_vulkan_pipeline entries[3];
	static struct port_vulkan_shader shaders[2];
	struct port_vk_shape_record record;
	port_vk_pipeline_table = entries;
	port_vk_shaders = shaders;
	shaders[1].key.reads = 3;
	entries[2].key.shader = 1;
	entries[2].made = 1;
	entries[0].stands = 1;
	port_vk_pipeline_count = 3;
	port_vk_pipeline_hashes[2] = 42;
	port_vk_pipeline_record(&entries[2].key, &record);
	port_vk_pipeline_reference(&entries[2], &record);
	port_vk_pipeline_remove(1);
	test_check("moving an entry preserves the hash, shader reference and drawing history",
		port_vk_drawing_pipelines() == 2 && port_vk_pipeline_count == 2 && port_vk_pipeline_hashes[1] == 42 &&
		entries[1].key.shader == 1 && shaders[1].pipelines == 1 && entries[1].drawn == 1 &&
		port_vk_drawn[0].record.shape.reads == 3 && !port_vk_drawn[0].record.pipeline.shader);
	port_vk_pipeline_remove(1);
	test_check("the last slot also comes out", port_vk_pipeline_count == 1 && entries[0].stands);
	port_vk_level_prepare();
	/* 9 shapes, less the 4 listed before the level, plus 3 from the file, less the 2 extra ones that do not count.
	   That makes 6, which is the limit. */
	port_vk_shapes_count = 9;
	port_vk_shapes_listed = 4;
	port_vk_level_knew = 3;
	port_vk_level_extra = 2;
	port_vk_level_limit = 6;
	test_check("level limit excludes extra shapes", port_vk_level_records && port_vk_level_counted() == 6 &&
		port_vk_level_full());
	test_check("a failed worker start keeps both counts accurate", port_vk_shapes_start(4) == 2 &&
		port_vk_shapes_alive == 2 && port_vk_shapes_hurry);
	free(port_vk_level_records);
	free(port_vk_drawn);
}

/* A thread that is too many for play sleeps once the menus' shapes are made. The next level waits for its end, so the
   end of the time beside the game has to wake it. */
static void test_worker_ends_beside_the_game(void)
{
	struct timespec const rest = { 0, 5000000 };
	pthread_t worker;
	int ended = 0;
	port_vk_shapes_stay = 1;
	port_vk_shapes_alive = 1;
	port_vk_level_seconds = 600.0;
	port_vk_level_wait(port_vk_nanoseconds(), 1, 1);
	if (__real_pthread_create(&worker, NULL, port_vk_shapes_main, (void *)(intptr_t)1) == 0)
	{
		nanosleep(&rest, NULL);
		test_check("a thread too many for play stays beside the game", port_vk_shapes_alive == 1);
		port_vk_level_beside_ends();
		for (int i = 0; i < 400 && !ended; i++, nanosleep(&rest, NULL))
			ended = __atomic_load_n(&port_vk_shapes_alive, __ATOMIC_ACQUIRE) == 0;
		if (ended)
			pthread_join(worker, NULL);
	}
	test_check("and ends with that time, so the next level need not wait for it", ended);
	port_vk_shapes_alive = port_vk_shapes_stay = 0;
	port_vk_level_seconds = -1.0;
}

/* After a film all workers can make menu shapes beside the game. Only the extra workers leave when that time ends. */
static void test_level_after_a_film(void)
{
	DWORD *scenario = port_video_alloc(PORT_VIDEO_PAGE, PORT_VIDEO_PAGE);
	test_check("room for a scenario", scenario != NULL);
	if (!scenario)
		return;
	port_level_scenario = PORT_STORE(scenario);
	scenario[4] = 2;      /* the menus' kind of level */
	test_check("menus without a film before them wait", !port_vk_level_beside());
	port_film_came_last = 1;
	test_check("menus that follow a film do not, and only the first time", port_vk_level_beside() && !port_vk_level_beside());
	scenario[4] = 0;
	port_film_came_last = 1;
	test_check("another level waits after a film too", !port_vk_level_beside() && !port_film_came_last);
	port_level_scenario = 0;
	port_video_free(scenario);

	port_vk_shapes_count = 1;
	port_vk_shapes[0].level = 1;
	port_vk_shapes[0].turn = 0;
	port_vk_shapes[0].state = PORT_VK_SHAPE_WAITS;
	port_vk_level_seconds = 600.0;
	port_vk_level_wait(port_vk_nanoseconds(), 1, 1);
	test_check("a list beside the game keeps all threads at work", port_vk_shapes_to_come(1) == 1 && port_vk_shapes_hurry &&
		port_vk_level_beside_until > port_vk_nanoseconds());
	port_vk_level_beside_ends();
	test_check("and fewer after the time limit", !port_vk_shapes_hurry && !port_vk_level_beside_until);
	port_vk_level_seconds = 0.0;
	port_vk_level_wait(port_vk_nanoseconds(), 1, 0);
	test_check("a wait that is over leaves no thread beside", !port_vk_shapes_hurry && !port_vk_level_beside_until);
	port_vk_shapes[0].level = port_vk_shapes[0].state = 0;
	port_vk_shapes_count = 0;
	port_vk_level_seconds = -1.0;
}

/* Inspect the references while their render pass is being created. The driver keeps none of these pointers. */
static VkResult PORT_VKAPI test_make_pass(VkDevice device, VkRenderPassCreateInfo const *info, void const *allocator,
	VkRenderPass *pass)
{
	VkSubpassDescription const *sub = info->pSubpasses;
	VkSubpassDependency const *order = info->pDependencies;
	VkAttachmentDescription const *parts = info->pAttachments;
	test_check("external dependencies cover attachment writes and shader reads",
		info->dependencyCount == (sub->inputAttachmentCount ? 3u : 2u) &&
		order[0].srcSubpass == VK_SUBPASS_EXTERNAL && !order[0].dstSubpass &&
		(order[0].dstAccessMask & VK_ACCESS_INPUT_ATTACHMENT_READ_BIT) && !order[1].srcSubpass &&
		order[1].dstSubpass == VK_SUBPASS_EXTERNAL && (order[1].srcAccessMask & VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT));
	if (sub->colorAttachmentCount)
	{
		test_check("clear color, keep depth and read both in attachment order",
			info->attachmentCount == 2 && parts[0].loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR &&
			parts[1].loadOp == VK_ATTACHMENT_LOAD_OP_LOAD && parts[1].stencilLoadOp == VK_ATTACHMENT_LOAD_OP_LOAD &&
			sub->pColorAttachments->attachment == 0 && sub->pDepthStencilAttachment->attachment == 1 &&
			sub->inputAttachmentCount == 2 && sub->pInputAttachments[0].attachment == 0 &&
			sub->pInputAttachments[1].attachment == 1 && sub->pInputAttachments[0].layout == VK_IMAGE_LAYOUT_GENERAL &&
			sub->pInputAttachments[1].layout == VK_IMAGE_LAYOUT_GENERAL);
		test_check("a subpass whose shaders read its images has a dependency on itself, for the barrier after a clear",
			!order[2].srcSubpass && !order[2].dstSubpass && order[2].srcStageMask == PORT_VK_PASS_STAGES &&
			order[2].srcAccessMask == PORT_VK_PASS_WRITES &&
			order[2].dstStageMask == VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT &&
			order[2].dstAccessMask == VK_ACCESS_INPUT_ATTACHMENT_READ_BIT &&
			order[2].dependencyFlags == VK_DEPENDENCY_BY_REGION_BIT);
		*pass = 1;
		return VK_SUCCESS;
	}
	test_check("depth alone uses attachment zero and no shader inputs",
		info->attachmentCount == 1 && !sub->inputAttachmentCount && !sub->pInputAttachments &&
		sub->pDepthStencilAttachment->attachment == 0 &&
		sub->pDepthStencilAttachment->layout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL &&
		parts[0].stencilLoadOp == VK_ATTACHMENT_LOAD_OP_CLEAR);
	return VK_ERROR_OUT_OF_DEVICE_MEMORY;
}

/* The backend checks the sampled-image bit for optimal tiling even when linear tiling has it. */
static void PORT_VKAPI test_format(VkPhysicalDevice device, uint32_t format, VkFormatProperties *properties)
{
	properties->linearTilingFeatures = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
	properties->optimalTilingFeatures = format == VK_FORMAT_R8G8B8A8_UNORM ? VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT :
		VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
}

/* Use the driver's blend mask as the handle to check the cached pipeline and its table index together. */
static VkResult PORT_VKAPI test_pipeline(VkDevice device, VkPipelineCache cache, uint32_t count,
	VkGraphicsPipelineCreateInfo const *info, void const *allocator, VkPipeline *out)
{
	*out = info->pColorBlendState->pAttachments->colorWriteMask;
	return VK_SUCCESS;
}

static VkResult PORT_VKAPI test_no_pipeline_memory(VkDevice device, VkPipelineCache cache, uint32_t count,
	VkGraphicsPipelineCreateInfo const *info, void const *allocator, VkPipeline *out)
{
	return VK_ERROR_OUT_OF_DEVICE_MEMORY;
}

/* Stand in for vkGetPipelineCacheData of a driver that hangs in the first call while the game's thread gives up the card.
   The second call has to name the same device and cache. calls_for_hung_card counts the calls that name them. The second call
   fails, so that no file is written. */
enum { TEST_CODE_DEVICE = 5, TEST_CODE_CACHE = 6 };
static int calls_for_hung_card;
static VkResult PORT_VKAPI test_code_data(VkDevice device, VkPipelineCache cache, size_t *size, void *out)
{
	calls_for_hung_card += device == (VkDevice)TEST_CODE_DEVICE && cache == TEST_CODE_CACHE;
	port_vk_device = NULL;
	port_vk_code = VK_NULL_HANDLE;
	*size = 64;
	return out ? VK_ERROR_DEVICE_LOST : VK_SUCCESS;
}

static void test_code_of_a_hung_card(void)
{
	vkGetPipelineCacheData = test_code_data;
	port_vk_device = (VkDevice)TEST_CODE_DEVICE;
	port_vk_code = TEST_CODE_CACHE;
	port_vk_code_write(port_vk_device, port_vk_code);
	test_check("both questions for the driver's code name the card that hung, though it was given up between them",
		calls_for_hung_card == 2);
}

/* Check the last element of each counter array and the separate byte total after the comparison counts. */
static void test_counters(void)
{
	unsigned long compared[4], carried[7];
	unsigned long long bytes[4], four[2], lookups[3], memory[6];
	port_vk_byte_counts[3] = 11;
	port_vk_four_counts[1] = 12;
	port_vk_lookups[2] = 13;
	port_vk_memory_compares[5] = 14;
	port_vk_carry_count[6] = 15;
	port_vk_compare_count[2] = 16;
	port_vk_texture_top = 1;
	port_vk_textures[0].kept_size = 17;
	port_vulkan_texture_byte_counts(bytes);
	port_vulkan_texture_four_counts(four);
	port_vulkan_lookup_counts(lookups);
	port_vulkan_memory_compare_counts(memory);
	port_vulkan_carry_counts(carried);
	port_vulkan_texture_compare_counts(compared);
	test_check("counter snapshots include the last element of each array",
		bytes[3] == 11 && four[1] == 12 && lookups[2] == 13 && memory[5] == 14 && carried[6] == 15 &&
		compared[2] == 16 && compared[3] == 17);
}

/* The last byte of the palette can invalidate a comparison, but the next byte cannot. */
static void test_palette(void)
{
	DWORD palette[257];
	BYTE const *end = (BYTE const *)(palette + 256);
	struct port_vulkan_texture *texture = &port_vk_textures[0];
	port_vulkan_state = port_vk_texture_top = 1;
	texture->used = texture->compared_epoch = 1;
	texture->palette = palette;
	texture->kept_low = texture->kept_high = (BYTE const *)palette;
	test_check("palette overlap ends after 256 entries",
		!port_vulkan_memory_marked(end, 1) && port_vulkan_memory_marked(end - 1, 1) == 1 &&
		!port_vulkan_memory_marked(end - 1, 1));
	memset(texture, 0, sizeof(*texture));
	port_vulkan_state = port_vk_texture_top = 0;
}

static void test_passes(void)
{
	VkRenderPass pass = VK_NULL_HANDLE;
	struct port_vulkan_image image = { .width = 8, .height = 6 };
	vkCreateGraphicsPipelines = test_pipeline;
	port_vk_passes[PORT_VK_KEPT][PORT_VK_ABSENT] = 1;
	test_check("only the low four write bits reach the pipeline and its cache",
		port_vk_pipeline(UINT32_MAX) == 15 && port_vk_pipelines[15] == 15);
	vkCreateGraphicsPipelines = test_no_pipeline_memory;
	port_vulkan_state = 1;
	test_check("with no memory for its pipeline a clear is the processor's, and the card goes on drawing",
		!port_vk_pipeline(1) && port_vulkan_state == 1);
	vkCreateGraphicsPipelines = test_pipeline;
	test_check("the next clear asks for the pipeline again", port_vk_pipeline(1) == 1);
	port_vk_passes[PORT_VK_KEPT][PORT_VK_ABSENT] = port_vk_pipelines[15] = port_vk_pipelines[1] = 0;
	port_vulkan_state = 0;
	vkCreateRenderPass = test_make_pass;
	port_vk_depth_format = VK_FORMAT_D24_UNORM_S8_UINT;
	port_vk_blend_reads = port_vk_depth_reads = 1;
	test_check("pass creation returns the driver's handle",
		port_vk_pass_make(VK_FORMAT_B8G8R8A8_UNORM, PORT_VK_CLEARED, PORT_VK_KEPT, &pass) && pass == 1);
	test_check("a failed pass clears the old handle",
		!port_vk_pass_make(0, PORT_VK_ABSENT, PORT_VK_CLEARED, &pass) && !pass);
	port_vk_depth_format = port_vk_blend_reads = port_vk_depth_reads = 0;
	vkGetPhysicalDeviceFormatProperties = test_format;
	test_check("the sampled-image bit must apply to optimal tiling",
		port_vk_can_sample(VK_FORMAT_R8G8B8A8_UNORM) && !port_vk_can_sample(VK_FORMAT_R32G32B32A32_SINT));
	test_check("only a full clear can discard the old pixels",
		port_vk_whole_image(&image, 0, 0, 8, 6) && !port_vk_whole_image(&image, 1, 0, 8, 6) &&
		!port_vk_whole_image(&image, 0, 1, 8, 6) && !port_vk_whole_image(&image, 0, 0, 7, 6) &&
		!port_vk_whole_image(&image, 0, 0, 8, 5));
}

/* Count the starts, clears and barriers of passes and keep the last barrier. A barrier counts only if it is one memory
   barrier alone, from the stages in which a pass writes its images to the fragment shader. */
static int pass_starts, pass_clears, pass_barriers;
static VkMemoryBarrier pass_barrier;
static VkFlags pass_barrier_flags;
static void PORT_VKAPI test_pass_start(VkCommandBuffer commands, VkRenderPassBeginInfo const *info, uint32_t contents)
{
	pass_starts++;
}

static void PORT_VKAPI test_pass_end(VkCommandBuffer commands)
{
}

static void PORT_VKAPI test_pass_clear(VkCommandBuffer commands, uint32_t count, VkClearAttachment const *clears,
	uint32_t rectangles, VkClearRect const *at)
{
	pass_clears++;
}

static void PORT_VKAPI test_pass_barrier(VkCommandBuffer commands, VkFlags from, VkFlags to, VkFlags flags,
	uint32_t memory_count, void const *memory, uint32_t buffer_count, void const *buffers, uint32_t image_count,
	VkImageMemoryBarrier const *images)
{
	pass_barriers += memory_count == 1 && !buffer_count && !image_count && from == PORT_VK_PASS_STAGES &&
		to == VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	pass_barrier = *(VkMemoryBarrier const *)memory;
	pass_barrier_flags = flags;
}

/* A shader that reads its own targets finds a clear of the same pass there: one barrier follows the clears, before the
   first draw that reads what they wrote. */
static void test_clears_before_reads(void)
{
	struct port_vulkan_image depth = { .depth = 1, .width = 8, .height = 6, .clear_waits = 1,
		.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
	VkClearAttachment again = { .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT };
	vkCmdBeginRenderPass = test_pass_start;
	vkCmdEndRenderPass = test_pass_end;
	vkCmdClearAttachments = test_pass_clear;
	vkCmdPipelineBarrier = test_pass_barrier;
	depth.clear.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
	depth.cleared.rect.extent.width = 8;
	depth.cleared.rect.extent.height = 3;
	port_vk_pass_on(NULL, &depth);
	port_vk_clears_before_reads(VK_IMAGE_ASPECT_COLOR_BIT);
	test_check("a draw that reads no cleared part needs no barrier",
		pass_starts == 1 && pass_clears == 1 && !pass_barriers);
	port_vk_clears_before_reads(VK_IMAGE_ASPECT_DEPTH_BIT);
	port_vk_clears_before_reads(VK_IMAGE_ASPECT_DEPTH_BIT);
	test_check("one barrier brings the clear at a pass's start to the shaders that read the depth", pass_barriers == 1 &&
		pass_barrier.srcAccessMask == PORT_VK_PASS_WRITES &&
		pass_barrier.dstAccessMask == VK_ACCESS_INPUT_ATTACHMENT_READ_BIT &&
		pass_barrier_flags == VK_DEPENDENCY_BY_REGION_BIT);
	port_vk_clear_rectangle(&depth, &again, 0, 0, 8, 6);
	port_vk_clears_before_reads(VK_IMAGE_ASPECT_DEPTH_BIT);
	test_check("a clear in the open pass needs another", pass_starts == 1 && pass_clears == 2 && pass_barriers == 2);
	port_vk_clear_rectangle(&depth, &again, 0, 0, 8, 6);
	port_vk_close_pass();
	port_vk_clears_before_reads(VK_IMAGE_ASPECT_DEPTH_BIT);
	test_check("the end of the pass leaves none to bring", pass_clears == 3 && pass_barriers == 2);
}

/* Simulate a driver that binds a buffer but can return a null mapping even on success. */
static int maps;
static VkResult PORT_VKAPI test_bind_buffer(VkDevice device, VkBuffer buffer, VkDeviceMemory memory, VkDeviceSize offset)
{
	return buffer && memory && !offset ? VK_SUCCESS : VK_ERROR_OUT_OF_DEVICE_MEMORY;
}

static VkResult PORT_VKAPI test_map(VkDevice device, VkDeviceMemory memory, VkDeviceSize offset, VkDeviceSize size,
	VkFlags flags, void **mapped)
{
	maps++;
	*mapped = !offset && size == VK_WHOLE_SIZE ? &maps : NULL;
	return VK_SUCCESS;
}

static void test_mapping(void)
{
	void *mapped = NULL;
	vkBindBufferMemory = test_bind_buffer;
	vkMapMemory = test_map;
	test_check("a failed binding skips the map", !port_vk_bind_and_map(0, 1, 16, &mapped) && !maps);
	test_check("a null mapping still fails", !port_vk_bind_and_map(1, 1, 16, &mapped) && maps == 1);
	test_check("the host buffer maps the whole allocation",
		port_vk_bind_and_map(1, 1, VK_WHOLE_SIZE, &mapped) && mapped == &maps);
}

static uint32_t window_pixels[4];
static VkResult PORT_VKAPI make_window_buffer(VkDevice device, VkBufferCreateInfo const *info, void const *allocator,
	VkBuffer *buffer)
{
	test_check("the old window buffer goes before the larger one", released == 23 && info->size == sizeof(window_pixels));
	*buffer = 4;
	return VK_SUCCESS;
}

static VkResult PORT_VKAPI map_window_buffer(VkDevice device, VkDeviceMemory memory, VkDeviceSize offset,
	VkDeviceSize size, VkFlags flags, void **mapped)
{
	*mapped = window_pixels;
	return VK_SUCCESS;
}

static void PORT_VKAPI copy_window_image(VkCommandBuffer commands, VkImage image, uint32_t layout, VkBuffer buffer,
	uint32_t count, VkBufferImageCopy const *region)
{
	test_check("the copy follows the draws in the same recording", port_vk_recording && image == 5 && buffer == 4 &&
		layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL && count == 1 && region->bufferRowLength == 2 &&
		region->imageExtent.width == 2 && region->imageExtent.height == 2);
	for (unsigned i = 0; i < 4; i++)
		window_pixels[i] = 5 + i;
}

/* A returned window buffer is too small. Its copy is over but the next
   picture's commands are still being recorded. Only the next present
   should need to wait for that picture. */
static void test_window_growth(void)
{
	struct port_vulkan_image image = { .image = 5, .width = 2, .height = 2, .pitch = 12,
		.layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL };
	struct port_target target = { .format = PORT_VK_LINEAR_XRGB8888 };
	unsigned char const *pixels;
	unsigned long frame;
	DWORD width, height, format;
	port_vk_window_copies[0] = (struct port_vk_window_copy){ .buffer = 2, .memory = 3, .size = 4 };
	port_vk_memory.memoryTypeCount = 4;
	port_vk_memory.memoryTypes[3].propertyFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
		VK_MEMORY_PROPERTY_HOST_CACHED_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	port_vk_kinds_usable = 1u << 3;
	vkDestroyBuffer = vkFreeMemory = release_handle;
	vkCreateBuffer = make_window_buffer;
	vkGetBufferMemoryRequirements = image_requirements;
	vkAllocateMemory = allocate;
	vkBindBufferMemory = test_bind_buffer;
	vkMapMemory = map_window_buffer;
	vkCmdCopyImageToBuffer = copy_window_image;
	vkWaitForFences = test_wait_fences;
	vkCmdPipelineBarrier = test_record_barrier;
	vkEndCommandBuffer = fail_command_end;
	port_vulkan_state = port_vk_recording = 1;
	released = waited_count = 0;
	test_check("growing a free slot leaves the frame open", port_vk_window_record(&image, &target, 7) &&
		port_vk_recording && port_vk_window_copies[0].number == port_vk_submitted + 1);
	port_vk_recording = 0;
	port_vk_pending[0] = 1;
	port_vk_fences[0] = 9;
	port_vk_numbers[0] = ++port_vk_submitted;
	test_check("the current picture is left for later", !port_vulkan_window_frame(7, 6, &pixels, &width, &height,
		&format, &frame) && !waited_count);
	int got = port_vulkan_window_frame(8, 6, &pixels, &width, &height, &format, &frame);
	test_check("the next present waits for its copy and delivers the same four pixels", got && waited_count == 1 &&
		waited_fences[0] == 9 && frame == 7 && width == 2 && height == 2 && format == target.format &&
		!memcmp(pixels, (uint32_t[]){5, 6, 7, 8}, sizeof(window_pixels)));
	if (got)
		port_vulkan_window_shown();
	memset(port_vk_window_copies, 0, sizeof(port_vk_window_copies));
	port_vulkan_state = 0;
}

/* Check how the backend finds saved shapes that match an open shape.
   A settled shape fixes how the shader selects and filters mip levels.
   An open shape takes those settings from the draw. The magnification and
   minification filters stay fixed.
   The hash of the open form narrows the search. The full records must still match
   after opening a copy. The original hash distinguishes a settled form from one
   that is already open. */
static void test_open_records(void)
{
	struct port_vk_shape_record saved = { 0 }, open;
	uint32_t hash;
	saved.shape.fixed[0] = PORT_FIXED_SET | PORT_FIXED_MIP_LINEAR;
	open = saved;
	port_vk_open_shape(&open.shape);
	hash = port_vk_key_hash(&open, sizeof(open));
	port_vk_shapes[0].record = &saved;
	port_vk_shapes[0].record_hash = hash ^ 1;
	port_vk_shapes[0].open_shape_hash = hash;
	port_vk_shapes[0].level = 1;
	port_vk_shapes_filed = 1;
	test_check("a saved shape matches after opening a copy",
		port_vk_level_known(&open, 0) == 1 && port_vk_level_form_of(0, &open, hash) &&
		(saved.shape.fixed[0] & PORT_FIXED_MIP_LINEAR));
	port_vk_shapes[0].record_hash = hash;
	test_check("an already open shape is known but not a settled form",
		port_vk_level_known(&open, 0) == 1 && !port_vk_level_form_of(0, &open, hash));
	port_vk_shapes[0].record_hash ^= 1;
	saved.pipeline.write = 1;
	test_check("matching hashes cannot hide a different pipeline",
		!port_vk_level_known(&open, 0) && !port_vk_level_form_of(0, &open, hash));
	memset(&port_vk_shapes[0], 0, sizeof(port_vk_shapes[0]));
	port_vk_shapes_filed = 0;
}

#include "vulkan_order_test.h"
#include "cache_order_test.h"
#include "vulkan_failure_test.h"

int main(int argc, char **argv)
{
	if (argc == 2 && !strcmp(argv[1], "compilers"))
		return test_late_compilers();
	if (argc == 2 && !strcmp(argv[1], "failures"))
		return test_failures_on_card();
	if (argc == 3 && !strcmp(argv[1], "readback"))
		return test_readback(atoi(argv[2]));
	if (argc == 2 && !strcmp(argv[1], "cache"))
		return test_cache_orders();
	orders = argc == 2 && !strcmp(argv[1], "orders");
	if (orders)
		return test_orders();
	uint64_t const wrap = (uint64_t)1 << 32;
	struct port_vk_query_span span = port_vk_query_span_of(wrap - 1, wrap + 3);
	test_check("query ranges stop at the last slot", span.first == PORT_VULKAN_QUERIES - 1 && span.count == 1);
	span = port_vk_query_span_of(wrap, wrap + 3);
	test_check("query ranges resume at zero", span.first == 0 && span.count == 3);
	fixed_time = 1;
	struct timespec const until = port_monotonic_deadline(2001);
	fixed_time = 0;
	test_check("a deadline carries the last millisecond", until.tv_sec == 8 && !until.tv_nsec);
	/* vulkan_test.py requests 5 slots and 4099 MB. The minimum is 8 slots and the low twelve bits give 3 MB. */
	test_check("texture megabytes keep twelve bits", port_vk_texture_rooms() == 8 && port_vk_texture_megabytes == 3);
	test_ranges();
	test_disposal();
	test_depth_buffer_room();
	test_depth_rows();
	test_copy_levels();
	test_differences();
	test_allocations();
	test_texture_blocks();
	test_draws();
	test_sampling();
	test_level_depth();
	test_draw_depth();
	test_light_inputs();
	test_light_places();
	test_chip_numbers();
	test_light_z();
	test_equal_w();
	test_carry_bounds();
	test_carry_split();
	test_texture_keys();
	test_signed_channels();
	test_target_reads();
	test_image_usage();
	test_image_views();
	test_image_release();
	test_texel_encoding();
	test_texture_layouts();
	test_record_failure();
	test_worker_pipeline();
	test_shader_slots();
	test_code_of_a_hung_card();
	test_passes();
	test_clears_before_reads();
	test_mapping();
	test_open_records();
	test_shapes();
	test_level_after_a_film();
	test_worker_ends_beside_the_game();
	test_counters();
	test_palette();
	vkEnumeratePhysicalDevices = test_physical_devices;
	vkGetPhysicalDeviceProperties = test_device_properties;
	vkGetPhysicalDeviceQueueFamilyProperties = test_queue_families;
	test_check("the queue family list stops at 16 and the last family can still be chosen",
		port_vulkan_pick() && port_vk_queue_family == TEST_LAST_FAMILY && port_vk_queue_computes);
	test_device_setup();
	test_check("recovery time counts complete milliseconds", port_vk_milliseconds() == 123999);
	test_window_growth();
	test_pending_fences();
	test_image_in_use();
	return test_done();
}
