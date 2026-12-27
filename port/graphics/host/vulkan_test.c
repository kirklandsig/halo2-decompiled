/* Test the Vulkan backend's tables and draw settings without opening a device.
   Start with main for the checks on queue families, queries, deadlines, texture limits,
   image storage, pixel differences, allocation, drawing and shader preparation.
   The Python runner also checks which pixel the stencil report names.

   Run with python3 -B port/graphics/host/vulkan_test.py. Include the backend
   here so the tests can supply driver calls and inspect its private state. */
#include "../graphics_vulkan.c"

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

/* Parked images share addresses with active ones but have no newer pixels to count. */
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
	active.image_newer = 0;
	images[0] = images[1] = active;
	images[0].width = 2;
	images[1].width = 4;
	images[1].parked = 1;
	test_check("reusing a parked target parks the overlapping image first",
		!port_vk_image_of(&target, 0) && !images[0].parked && port_vk_image_of(&target, 1) == &images[1] &&
		images[0].parked && !images[1].parked && images[1].memory_newer);
	port_vulkan_forget(32);
	port_vulkan_state = 0;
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
		port_vk_pixel_count[PORT_VKP_MARK_CLIP_FAR] == 1 && port_vk_pixel_count[PORT_VKP_MARK_TEST] == 1 &&
		port_vk_pixel_count[PORT_VKP_MARK_ALPHA_FOUR] == 1 && !marks[2 * PORT_CLOSE_SIDE + 4]);
	port_close_map = NULL;
	memset(&found, 0, sizeof(found));
	pixel.kept = pixel.drawn + 1;
	found.first = pixel;
	found.pixels = 1;
	port_vk_depth_differs(&found, &pixel);
	test_check("a stencil change alone has zero depth steps", found.far && found.stencils == 1 && !found.steps);
	port_vk_compared_tell(&image, &found);
}

/* A failing first allocation must not stop the ordinary allocator from trying the next eligible type. */
static unsigned attempts;
static VkResult PORT_VKAPI allocate(VkDevice device, VkMemoryAllocateInfo const *info, void const *allocator,
	VkDeviceMemory *memory)
{
	attempts = 10 * attempts + info->memoryTypeIndex;
	if (info->memoryTypeIndex != 3)
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	*memory = 1;
	return VK_SUCCESS;
}

static void test_allocations(void)
{
	VkMemoryRequirements requirements = { .size = 16, .memoryTypeBits = 0x1e };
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
		port_vk_allocate(&requirements, wanted, &memory) && attempts == 3);
	port_vk_memory.memoryTypes[2].propertyFlags = wanted;
	attempts = 0;
	test_check("written memory stops at the first eligible type",
		!port_vk_allocate_written(&requirements, &memory) && attempts == 2);
	attempts = 0;
	test_check("ordinary memory retries after a failure",
		port_vk_allocate(&requirements, wanted, &memory) && attempts == 23);
}

/* Give each stage a distinct first word so a reused row shows up in the uniforms. */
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
	static unsigned const reversed[] = { 0, 4, 2, 6, 1, 5, 3, 7 };
	float uniforms[PORT_VULKAN_UNIFORM_SLOT / sizeof(float)];
	DWORD words[PORT_TEXTURE_STAGES][4];
	int i;
	port_vk_pixel_uniforms(&pixel, NULL, uniforms);
	test_check("no bump stages need no matrix", !pushes);
	pixel.texture_modes[1] = pixel.texture_modes[3] = 6;
	port_vk_pixel_uniforms(&pixel, NULL, uniforms);
	memcpy(words, uniforms + 4 * PORT_U_PUSH, sizeof(words));
	test_check("two bump stages fetch once and keep separate rows",
		pushes == 1 && !words[0][0] && words[1][0] == 2 && !words[2][0] && words[3][0] == 4);
	pixel.depth = 2;
	for (i = 0; i < 8; i++)
	{
		pixel.depth_function = 0x200 + i;
		port_vk_states_of(&pixel, 1, 0, 1, &key);
		if (key.depth_compare != reversed[i])
			break;
	}
	test_check("reciprocal depths reverse the four ordered comparisons", i == 8);
	test_check("a partial byte still selects its channel",
		port_vk_color_writes(0x80010002) == 13 && port_vk_color_writes(0x00008000) == 2);
}

static void test_sampling(void)
{
	struct port_sampler sampler = { .on = 1, .mip_levels = 1, .lod_bias = 1, .address_u = 2 };
	struct port_vk_sampler_state state;
	int mode, mag, min;
	int good = 1;
	port_vk_fixed_state = 1;
	for (mode = 0; mode < 16; mode++)
	{
		DWORD const fixed = port_vk_fixed_of(&sampler, mode, 0, 0, NULL, 0);
		int const cube = mode == 3 || mode == 11 || mode == 12;
		port_vk_sampler_state_of(&sampler, mode, &state);
		good &= ((fixed >> PORT_FIXED_ADDRESS_U) & 15) == (cube ? 0 : 2);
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
}

/* Simulate two successful starts followed by refusal without creating actual workers. */
int __wrap_pthread_create(pthread_t *thread, pthread_attr_t const *attr, void *(*start)(void *), void *argument)
{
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

int main(void)
{
	struct timespec until = { 5, 999000000 };
	uint64_t const wrap = (uint64_t)1 << 32;
	struct port_vk_query_span span = port_vk_query_span_of(wrap - 1, wrap + 3);
	test_check("query ranges stop at the last slot", span.first == PORT_VULKAN_QUERIES - 1 && span.count == 1);
	span = port_vk_query_span_of(wrap, wrap + 3);
	test_check("query ranges resume at zero", span.first == 0 && span.count == 3);
	port_vk_add_milliseconds(&until, 2001);
	test_check("a deadline carries the last millisecond", until.tv_sec == 8 && !until.tv_nsec);
	test_check("texture megabytes keep twelve bits", port_vk_texture_rooms() == 8 && port_vk_texture_megabytes == 3);
	test_ranges();
	test_disposal();
	test_differences();
	test_allocations();
	test_draws();
	test_sampling();
	test_shapes();
	vkEnumeratePhysicalDevices = test_physical_devices;
	vkGetPhysicalDeviceProperties = test_device_properties;
	vkGetPhysicalDeviceQueueFamilyProperties = test_queue_families;
	test_check("the queue family list stops at 16 and the last family can still be chosen",
		port_vulkan_pick() && port_vk_queue_family == TEST_LAST_FAMILY && port_vk_queue_computes);
	return test_done();
}
